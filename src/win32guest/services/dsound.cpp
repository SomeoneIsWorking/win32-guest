#include "win32guest/services/dsound.hpp"

#include "win32guest/dsound/results.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

using abi::GuestCall;
using imports::Service;
using process::Process;
using namespace win32guest::dsound;

constexpr com::Guid kIidUnknown = com::guid("00000000-0000-0000-C000-000000000046");
constexpr com::Guid kIidDirectSound = com::guid("279AFA83-4981-11CE-A521-0020AF0BE560");
constexpr com::Guid kIidDirectSound8 = com::guid("C50A7E93-F395-4834-9EF6-7FA99DE50966");
constexpr com::Guid kIidDirectSoundBuffer = com::guid("279AFA85-4981-11CE-A521-0020AF0BE560");
constexpr com::Guid kIidDirectSoundBuffer8 = com::guid("6825A449-7524-4D82-920F-50E36AB3AB1E");
constexpr com::Guid kDefaultPlayback = com::guid("DEF00000-9C6D-47ED-AAF1-4DDA8F2B5C03");
constexpr com::Guid kDefaultVoicePlayback = com::guid("DEF00002-9C6D-47ED-AAF1-4DDA8F2B5C03");

constexpr std::uint32_t kLevelWritePrimary = 4;          // DSSCL_WRITEPRIMARY
constexpr std::uint32_t kBufferDescriptionBytes = 0x24;  // DSBUFFERDESC
constexpr std::uint32_t kBufferDescription1Bytes = 0x14; // DSBUFFERDESC1 (DirectX 7)
constexpr std::uint32_t kBufferCapsBytes = 20;           // DSBCAPS
constexpr std::uint32_t kDeviceCapsBytes = 0x60;         // DSCAPS
// DSCAPS_PRIMARY{MONO,STEREO,8BIT,16BIT}, CONTINUOUSRATE, SECONDARY{MONO,STEREO,8BIT,16BIT}: a
// software mixer that takes every PCM format, as Windows since Vista reports. DSCAPS_EMULDRIVER
// (0x20) stays clear; Bink reads it to pick a waveOut-emulation latency.
constexpr std::uint32_t kDeviceCaps = 0x00000f1fU;
constexpr std::uint32_t kSmallestBuffer = 4;         // DSBSIZE_MIN
constexpr std::uint32_t kLargestBuffer = 0x0fffffff; // DSBSIZE_MAX
constexpr std::uint32_t kPlayLooping = 0x1;          // DSBPLAY_LOOPING
constexpr std::uint32_t kStatusPlaying = 0x1;        // DSBSTATUS_PLAYING
constexpr std::uint32_t kStatusLooping = 0x4;        // DSBSTATUS_LOOPING
constexpr std::uint32_t kLockFromWriteCursor = 0x1;  // DSBLOCK_FROMWRITECURSOR
constexpr std::uint32_t kLockEntireBuffer = 0x2;     // DSBLOCK_ENTIREBUFFER
constexpr std::int32_t kQuietestVolume = -10000;     // DSBVOLUME_MIN
constexpr std::int32_t kWidestPan = 10000;           // DSBPAN_RIGHT, -DSBPAN_LEFT
constexpr std::uint32_t kLowestFrequency = 100;      // DSBFREQUENCY_MIN
constexpr std::uint32_t kHighestFrequency = 200000;  // DSBFREQUENCY_MAX
// DSSPEAKER_COMBINED(DSSPEAKER_STEREO, DSSPEAKER_GEOMETRY_WIDE): the host mixes to its own layout.
constexpr std::uint32_t kStereoSpeakers = 0x00140004;

std::span<const Service> direct_sound_slots();
std::span<const Service> buffer_slots();

DirectSoundObjects &objects(Process &process) {
  return process.direct_sound();
}

// The opened device of an IDirectSound8; empty before Initialize.
const DirectSound *opened(Process &process, std::uint32_t object) {
  const DirectSound &device = objects(process).direct_sound(object);
  return device.output ? &device : nullptr;
}

// (this, IID, out)
void query_interface(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const std::optional<com::Guid> iid = com::load_guid(call.memory(), call.arg(1));
  const std::uint32_t out = call.arg(2);
  if (out == 0 || !iid) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  bool offered = *iid == kIidUnknown;
  if (objects(process).is_direct_sound(self)) {
    offered = offered || *iid == kIidDirectSound || *iid == kIidDirectSound8;
  } else {
    offered = offered || *iid == kIidDirectSoundBuffer ||
              (*iid == kIidDirectSoundBuffer8 && !objects(process).is_primary(self));
  }
  if (!offered) {
    lucent::warn("audio", "QueryInterface({:#010x}, {}): no such interface", self, com::guid_text(*iid));
    store32(call.memory(), out, 0);
    call.ret(kDsErrNoInterface);
    return;
  }
  objects(process).add_reference(self);
  store32(call.memory(), out, self);
  call.ret(kDsOk);
}

// (this)
void add_ref(GuestCall &call, Process &process) {
  call.ret(objects(process).add_reference(call.arg(0)));
}

// (this)
void release(GuestCall &call, Process &process) {
  call.ret(objects(process).release(process.memory(), call.arg(0)));
}

// An IDirectSound8 guest object and the guest address of the device GUID it opens (0: the default).
struct DeviceRequest {
  std::uint32_t object;
  std::uint32_t guid;
};

// Opens the host device for an uninitialised IDirectSound8: Initialize's work, and
// DirectSoundCreate's.
std::uint32_t open_device(Process &process, DeviceRequest request) {
  const std::uint32_t self = request.object;
  const std::uint32_t guid = request.guid;
  if (guid != 0) {
    const std::optional<com::Guid> device = com::load_guid(process.memory(), guid);
    if (!device) {
      return kDsErrInvalidParam;
    }
    if (*device != kDefaultPlayback && *device != kDefaultVoicePlayback) {
      lucent::warn("audio", "DirectSound device {}: no such device", com::guid_text(*device));
      return kDsErrNoDriver;
    }
  }
  if (!objects(process).open(self)) {
    lucent::warn("audio", "IDirectSound8 {:#010x}: no host playback device opens", self);
    return kDsErrNoDriver;
  }
  lucent::debug("audio",
                "IDirectSound8 {:#010x} plays through SDL's {} driver",
                self,
                objects(process).direct_sound(self).output->driver());
  return kDsOk;
}

// (this, device GUID or null)
void initialize(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (opened(process, self) != nullptr) {
    call.ret(kDsErrAlreadyInitialized);
    return;
  }
  call.ret(open_device(process, {.object = self, .guid = call.arg(1)}));
}

// DirectSoundCreate and DirectSoundCreate8: (device GUID or null, out, outer). An initialised
// IDirectSound8, which also answers for IDirectSound.
void direct_sound_create(GuestCall &call, Process &process) {
  const std::uint32_t out = call.arg(1);
  if (out == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  store32(call.memory(), out, 0);
  if (call.arg(2) != 0) {
    call.ret(kDsErrNoAggregation);
    return;
  }
  if (objects(process).refuses_create()) {
    lucent::debug("audio", "DirectSoundCreate from {:#010x} refused: no driver", call.return_address());
    call.ret(kDsErrNoDriver);
    return;
  }
  const std::uint32_t self =
      objects(process).add_direct_sound(process.memory(), process.thunks(), direct_sound_slots());
  const std::uint32_t result = open_device(process, {.object = self, .guid = call.arg(0)});
  lucent::debug(
      "audio", "DirectSoundCreate from {:#010x}: {:#010x}, object {:#010x}", call.return_address(), result, self);
  if (result != kDsOk) {
    static_cast<void>(objects(process).release(process.memory(), self));
    call.ret(result);
    return;
  }
  store32(call.memory(), out, self);
  call.ret(kDsOk);
}

// (this, window, DSSCL level). The window only names the application for focus, which is not
// modelled; Windows takes any, as Bink's desktop window at start-up.
void set_cooperative_level(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const std::uint32_t level = call.arg(2);
  if (opened(process, self) == nullptr) {
    call.ret(kDsErrUninitialized);
    return;
  }
  if (level < kLevelNormal || level > kLevelWritePrimary) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  if (level == kLevelWritePrimary) {
    throw std::runtime_error("DSSCL_WRITEPRIMARY (the guest mixing into the primary buffer) is not modelled");
  }
  objects(process).direct_sound(self).level = level;
  call.ret(kDsOk);
}

// (this, out)
void get_speaker_config(GuestCall &call, Process &process) {
  if (opened(process, call.arg(0)) == nullptr) {
    call.ret(kDsErrUninitialized);
    return;
  }
  if (call.arg(1) == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  store32(call.memory(), call.arg(1), kStereoSpeakers);
  call.ret(kDsOk);
}

// (this, DSCAPS out): no hardware buffers or memory; the sample-rate range SetFrequency takes.
void get_caps(GuestCall &call, Process &process) {
  const std::uint32_t caps = call.arg(1);
  if (caps == 0 || load32(call.memory(), caps) != kDeviceCapsBytes) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  if (opened(process, call.arg(0)) == nullptr) {
    call.ret(kDsErrUninitialized);
    return;
  }
  for (std::uint32_t offset = 4; offset < kDeviceCapsBytes; offset += 4) {
    store32(call.memory(), caps + offset, 0);
  }
  store32(call.memory(), caps + 4, kDeviceCaps);
  store32(call.memory(), caps + 8, kLowestFrequency);
  store32(call.memory(), caps + 12, kHighestFrequency);
  store32(call.memory(), caps + 16, 1); // dwPrimaryBuffers
  call.ret(kDsOk);
}

// (this, DSBUFFERDESC, out, outer)
void create_sound_buffer(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const std::uint32_t description = call.arg(1);
  const std::uint32_t out = call.arg(2);
  if (description == 0 || out == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  store32(call.memory(), out, 0);
  if (call.arg(3) != 0) {
    call.ret(kDsErrNoAggregation);
    return;
  }
  if (opened(process, self) == nullptr) {
    call.ret(kDsErrUninitialized);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t size = load32(memory, description);
  const std::uint32_t flags = load32(memory, description + 4);
  const std::uint32_t bytes = load32(memory, description + 8);
  const std::uint32_t format_address = load32(memory, description + 16);
  if (size != kBufferDescriptionBytes && size != kBufferDescription1Bytes) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  if ((flags & (kCapsCtrl3d | kCapsCtrlFx)) != 0) {
    throw std::runtime_error(std::format("a sound buffer with flags {:#x} (3D or effects) is not modelled", flags));
  }
  if ((flags & kCapsPrimaryBuffer) != 0) {
    if (bytes != 0 || format_address != 0) {
      call.ret(kDsErrInvalidParam);
      return;
    }
    store32(
        memory, out, objects(process).primary_buffer(process.memory(), process.thunks(), buffer_slots(), self, flags));
    call.ret(kDsOk);
    return;
  }
  if (bytes < kSmallestBuffer || bytes > kLargestBuffer || format_address == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  std::optional<WaveFormat> format = load_wave_format(memory, format_address);
  if (!format) {
    call.ret(kDsErrBadFormat);
    return;
  }
  const std::optional<std::uint32_t> buffer =
      objects(process).add_secondary_buffer(process.memory(),
                                            process.thunks(),
                                            buffer_slots(),
                                            self,
                                            {.flags = flags, .bytes = bytes, .format = std::move(*format)});
  if (!buffer) {
    call.ret(kDsErrOutOfMemory);
    return;
  }
  store32(memory, out, *buffer);
  call.ret(kDsOk);
}

// (this, DSBCAPS)
void get_buffer_caps(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const std::uint32_t caps = call.arg(1);
  if (caps == 0 || load32(call.memory(), caps) != kBufferCapsBytes) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  const bool primary = objects(process).is_primary(self);
  const std::uint32_t flags = primary ? objects(process).primary(self).flags : objects(process).secondary(self).flags();
  const std::uint32_t bytes = primary ? 0 : objects(process).secondary(self).memory().bytes;
  store32(call.memory(), caps + 4, flags | kCapsLocSoftware);
  store32(call.memory(), caps + 8, bytes);
  store32(call.memory(), caps + 12, 0);
  store32(call.memory(), caps + 16, 0);
  call.ret(kDsOk);
}

// (this, play cursor out, write cursor out); either may be null.
void get_current_position(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const std::uint32_t position = objects(process).is_primary(self) ? 0 : objects(process).secondary(self).position();
  if (call.arg(1) != 0) {
    store32(call.memory(), call.arg(1), position);
  }
  if (call.arg(2) != 0) {
    store32(call.memory(), call.arg(2), position);
  }
  call.ret(kDsOk);
}

// (this, WAVEFORMATEX out or null, its size, written out or null)
void get_format(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const WaveFormat &format = objects(process).is_primary(self) ? objects(process).primary(self).format
                                                               : objects(process).secondary(self).format();
  const auto bytes = static_cast<std::uint32_t>(format.bytes.size());
  if (call.arg(1) == 0 && call.arg(3) == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  if (call.arg(1) != 0) {
    if (call.arg(2) < bytes) {
      call.ret(kDsErrInvalidParam);
      return;
    }
    if (!call.memory().write(call.arg(1), format.bytes)) {
      call.ret(kDsErrInvalidParam);
      return;
    }
  }
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), bytes);
  }
  call.ret(kDsOk);
}

// (this, out)
void get_volume(GuestCall &call, Process &process) {
  const SoundBuffer &buffer = objects(process).secondary(call.arg(0));
  if ((buffer.flags() & kCapsCtrlVolume) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  store32(call.memory(), call.arg(1), static_cast<std::uint32_t>(buffer.volume()));
  call.ret(kDsOk);
}

// (this, out)
void get_pan(GuestCall &call, Process &process) {
  const SoundBuffer &buffer = objects(process).secondary(call.arg(0));
  if ((buffer.flags() & kCapsCtrlPan) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  store32(call.memory(), call.arg(1), static_cast<std::uint32_t>(buffer.pan()));
  call.ret(kDsOk);
}

// (this, out)
void get_frequency(GuestCall &call, Process &process) {
  const SoundBuffer &buffer = objects(process).secondary(call.arg(0));
  if ((buffer.flags() & kCapsCtrlFrequency) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  store32(call.memory(), call.arg(1), buffer.frequency());
  call.ret(kDsOk);
}

// (this, out)
void get_status(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (call.arg(1) == 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  std::uint32_t status = 0;
  if (objects(process).is_primary(self)) {
    status = objects(process).primary(self).playing ? kStatusPlaying | kStatusLooping : 0;
  } else {
    const SoundBuffer &buffer = objects(process).secondary(self);
    if (buffer.playing()) {
      status = kStatusPlaying | (buffer.looping() ? kStatusLooping : 0);
    }
  }
  store32(call.memory(), call.arg(1), status);
  call.ret(kDsOk);
}

// (this, IDirectSound, DSBUFFERDESC): every buffer here was made initialised.
void initialize_buffer(GuestCall &call, Process & /*process*/) {
  call.ret(kDsErrAlreadyInitialized);
}

// (this, offset, bytes, first pointer out, its bytes out, second pointer out, its bytes out, flags).
// The pointers are into the buffer itself, which lives in guest memory, so Unlock copies nothing.
void lock(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (objects(process).is_primary(self)) {
    throw std::runtime_error("locking the primary sound buffer (DSSCL_WRITEPRIMARY) is not modelled");
  }
  const SoundBuffer &buffer = objects(process).secondary(self);
  const std::uint32_t size = buffer.memory().bytes;
  const std::uint32_t flags = call.arg(7);
  const std::uint32_t offset = (flags & kLockFromWriteCursor) != 0 ? buffer.position() : call.arg(1);
  const std::uint32_t bytes = (flags & kLockEntireBuffer) != 0 ? size : call.arg(2);
  const std::uint32_t first = call.arg(3);
  const std::uint32_t first_bytes = call.arg(4);
  if (first == 0 || first_bytes == 0 || bytes == 0 || bytes > size || offset >= size) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  const std::uint32_t head = std::min(bytes, size - offset);
  store32(call.memory(), first, buffer.memory().guest + offset);
  store32(call.memory(), first_bytes, head);
  if (call.arg(5) != 0) {
    store32(call.memory(), call.arg(5), head < bytes ? buffer.memory().guest : 0);
  }
  if (call.arg(6) != 0) {
    store32(call.memory(), call.arg(6), bytes - head);
  }
  call.ret(kDsOk);
}

// (this, first pointer, its bytes, second pointer, its bytes)
void unlock(GuestCall &call, Process &process) {
  static_cast<void>(objects(process).secondary(call.arg(0)));
  call.ret(kDsOk);
}

// (this, reserved, priority, DSBPLAY flags)
void play(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  const bool looping = (call.arg(3) & kPlayLooping) != 0;
  if (objects(process).is_primary(self)) {
    objects(process).primary(self).playing = true;
  } else {
    objects(process).secondary(self).play(looping);
  }
  lucent::debug("audio", "sound buffer {:#010x} plays{}", self, looping ? ", looping" : "");
  call.ret(kDsOk);
}

// (this)
void stop(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (objects(process).is_primary(self)) {
    objects(process).primary(self).playing = false;
  } else {
    objects(process).secondary(self).stop();
  }
  lucent::debug("audio", "sound buffer {:#010x} stops", self);
  call.ret(kDsOk);
}

// (this, position)
void set_current_position(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (objects(process).is_primary(self)) {
    call.ret(kDsErrInvalidCall);
    return;
  }
  SoundBuffer &buffer = objects(process).secondary(self);
  if (call.arg(1) >= buffer.memory().bytes) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  buffer.set_position(call.arg(1));
  call.ret(kDsOk);
}

// (this, WAVEFORMATEX): the primary buffer's format, which needs DSSCL_PRIORITY.
void set_format(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (!objects(process).is_primary(self)) {
    call.ret(kDsErrInvalidCall);
    return;
  }
  PrimaryBuffer &primary = objects(process).primary(self);
  if (objects(process).direct_sound(primary.owner).level < kLevelPriority) {
    call.ret(kDsErrPriorityLevelNeeded);
    return;
  }
  std::optional<WaveFormat> format = load_wave_format(call.memory(), call.arg(1));
  if (!format) {
    call.ret(kDsErrBadFormat);
    return;
  }
  lucent::debug("audio",
                "primary buffer {:#010x}: {} Hz, {} channels, {} bytes a frame",
                self,
                format->rate,
                format->channels,
                format->block_align);
  primary.format = std::move(*format);
  call.ret(kDsOk);
}

// (this, hundredths of a decibel)
void set_volume(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (objects(process).is_primary(self)) {
    throw std::runtime_error("the primary sound buffer's volume (the device's) is not modelled");
  }
  SoundBuffer &buffer = objects(process).secondary(self);
  const auto volume = static_cast<std::int32_t>(call.arg(1));
  if ((buffer.flags() & kCapsCtrlVolume) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  if (volume < kQuietestVolume || volume > 0) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  buffer.set_volume(volume);
  call.ret(kDsOk);
}

// (this, hundredths of a decibel, DSBPAN_LEFT to DSBPAN_RIGHT)
void set_pan(GuestCall &call, Process &process) {
  const std::uint32_t self = call.arg(0);
  if (objects(process).is_primary(self)) {
    throw std::runtime_error("the primary sound buffer's pan (the device's) is not modelled");
  }
  SoundBuffer &buffer = objects(process).secondary(self);
  const auto pan = static_cast<std::int32_t>(call.arg(1));
  if ((buffer.flags() & kCapsCtrlPan) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  if (pan < -kWidestPan || pan > kWidestPan) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  buffer.set_pan(pan);
  call.ret(kDsOk);
}

// (this, frames a second, 0 for the format's own)
void set_frequency(GuestCall &call, Process &process) {
  SoundBuffer &buffer = objects(process).secondary(call.arg(0));
  const std::uint32_t frequency = call.arg(1);
  if ((buffer.flags() & kCapsCtrlFrequency) == 0) {
    call.ret(kDsErrControlUnavailable);
    return;
  }
  if (frequency != 0 && (frequency < kLowestFrequency || frequency > kHighestFrequency)) {
    call.ret(kDsErrInvalidParam);
    return;
  }
  buffer.set_frequency(frequency);
  call.ret(kDsOk);
}

// (this): a buffer here is never lost.
void restore(GuestCall &call, Process & /*process*/) {
  call.ret(kDsOk);
}

#define WIN32GUEST_DSOUND_SLOT(I, M, handler, arguments)                                                               \
  Service {                                                                                                            \
    {"dsound.dll", #I "::" #M}, handler, arguments                                                                     \
  }
#define WIN32GUEST_DSOUND_PENDING(I, M) WIN32GUEST_DSOUND_SLOT(I, M, nullptr, 0)

constexpr std::array kExports{
    Service{{"dsound.dll", "DirectSoundCreate"}, direct_sound_create, 3},
    Service{{"dsound.dll", "DirectSoundCreate8"}, direct_sound_create, 3},
};

constexpr std::array kDirectSound8{
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, QueryInterface, query_interface, 3),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, AddRef, add_ref, 1),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, Release, release, 1),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, CreateSoundBuffer, create_sound_buffer, 4),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, GetCaps, get_caps, 2),
    WIN32GUEST_DSOUND_PENDING(IDirectSound8, DuplicateSoundBuffer),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, SetCooperativeLevel, set_cooperative_level, 3),
    WIN32GUEST_DSOUND_PENDING(IDirectSound8, Compact),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, GetSpeakerConfig, get_speaker_config, 2),
    WIN32GUEST_DSOUND_PENDING(IDirectSound8, SetSpeakerConfig),
    WIN32GUEST_DSOUND_SLOT(IDirectSound8, Initialize, initialize, 2),
    WIN32GUEST_DSOUND_PENDING(IDirectSound8, VerifyCertification),
};

// IDirectSoundBuffer8; the primary buffer, an IDirectSoundBuffer, uses its first 21 slots.
constexpr std::array kDirectSoundBuffer8{
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, QueryInterface, query_interface, 3),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, AddRef, add_ref, 1),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Release, release, 1),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetCaps, get_buffer_caps, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetCurrentPosition, get_current_position, 3),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetFormat, get_format, 4),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetVolume, get_volume, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetPan, get_pan, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetFrequency, get_frequency, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, GetStatus, get_status, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Initialize, initialize_buffer, 3),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Lock, lock, 8),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Play, play, 4),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, SetCurrentPosition, set_current_position, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, SetFormat, set_format, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, SetVolume, set_volume, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, SetPan, set_pan, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, SetFrequency, set_frequency, 2),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Stop, stop, 1),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Unlock, unlock, 5),
    WIN32GUEST_DSOUND_SLOT(IDirectSoundBuffer8, Restore, restore, 1),
    WIN32GUEST_DSOUND_PENDING(IDirectSoundBuffer8, SetFX),
    WIN32GUEST_DSOUND_PENDING(IDirectSoundBuffer8, AcquireResources),
    WIN32GUEST_DSOUND_PENDING(IDirectSoundBuffer8, GetObjectInPath),
};

std::span<const Service> direct_sound_slots() {
  return kDirectSound8;
}

std::span<const Service> buffer_slots() {
  return kDirectSoundBuffer8;
}

} // namespace

std::uint32_t create_direct_sound(Process &process, const com::Guid &iid, std::uint32_t &object) {
  if (iid != kIidDirectSound8 && iid != kIidDirectSound && iid != kIidUnknown) {
    return kDsErrNoInterface;
  }
  object = objects(process).add_direct_sound(process.memory(), process.thunks(), direct_sound_slots());
  lucent::debug("audio", "IDirectSound8 {:#010x} created", object);
  return kDsOk;
}

void add_dsound_services(imports::Catalog &catalog) {
  catalog.add(kExports);
  catalog.add_slots(kDirectSound8);
  catalog.add_slots(kDirectSoundBuffer8);
}

} // namespace win32guest::services
