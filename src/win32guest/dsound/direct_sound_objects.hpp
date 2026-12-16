#pragma once

#include "win32guest/com/guest_vtables.hpp"
#include "win32guest/com/host_proxies.hpp"
#include "win32guest/dsound/sound_buffer.hpp"
#include "win32guest/dsound/sound_output.hpp"
#include "win32guest/dsound/wave_format.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include <lucent/log.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace win32guest::dsound {

// The DSSCL_* cooperative levels.
inline constexpr std::uint32_t kLevelNormal = 1;
inline constexpr std::uint32_t kLevelPriority = 2;

// One IDirectSound8: its device once Initialize opened one, and its cooperative level.
struct DirectSound {
  std::shared_ptr<SoundOutput> output;
  std::uint32_t level = 0;
  std::uint32_t primary = 0; // its primary buffer's guest object, made on first request
};

// The primary buffer: the format the guest set on the device. The host device keeps its own
// format; SDL converts each secondary buffer to it.
struct PrimaryBuffer {
  std::uint32_t owner; // the IDirectSound8 guest object
  std::uint32_t flags;
  WaveFormat format;
  bool playing = false;
};

// What CreateSoundBuffer asks of a secondary buffer.
struct SecondaryRequest {
  std::uint32_t flags; // DSBCAPS_*
  std::uint32_t bytes;
  WaveFormat format;
};

// The DirectSound objects the guest holds, each a guest object whose vtable is its interface's slot
// table, counted by the guest's references: IDirectSound8 instances, their primary buffers and
// their secondary buffers, whose bytes live in guest memory allocated here.
class DirectSoundObjects {
public:
  struct Settings {
    // Devices play through SDL's dummy driver.
    bool silent = false;
    // DirectSoundCreate fails with DSERR_NODRIVER, as on a host with no sound device, while
    // CoCreateInstance's objects still play: what a program's own DirectSoundCreate user (a movie
    // codec) costs is measured against this.
    bool refuse_create = false;
    // Every secondary buffer also writes what it plays to a WAV file here while the `audio-dump`
    // channel is on at its creation; empty for nowhere.
    std::filesystem::path dump_directory;
  };

  explicit DirectSoundObjects(Settings settings) : settings_(std::move(settings)) {}

  [[nodiscard]] bool refuses_create() const {
    return settings_.refuse_create;
  }

  // A new, uninitialised IDirectSound8 with one reference.
  std::uint32_t
  add_direct_sound(memory::AddressSpace &memory, imports::ThunkTable &thunks, std::span<const imports::Service> slots);
  // IDirectSound8::Initialize: opens the host device; false when none opens.
  bool open(std::uint32_t direct_sound);
  // The device's primary buffer object, with a reference added for the caller.
  std::uint32_t primary_buffer(memory::AddressSpace &memory,
                               imports::ThunkTable &thunks,
                               std::span<const imports::Service> slots,
                               std::uint32_t direct_sound,
                               std::uint32_t flags);
  // A new secondary buffer of the request's zeroed bytes with one reference; empty when guest memory is
  // exhausted.
  std::optional<std::uint32_t> add_secondary_buffer(memory::AddressSpace &memory,
                                                    imports::ThunkTable &thunks,
                                                    std::span<const imports::Service> slots,
                                                    std::uint32_t direct_sound,
                                                    SecondaryRequest request);

  // The object behind a guest pointer; each throws std::runtime_error for a guest pointer that is
  // no live object of that kind.
  [[nodiscard]] DirectSound &direct_sound(std::uint32_t object) const;
  [[nodiscard]] SoundBuffer &secondary(std::uint32_t object) const;
  [[nodiscard]] PrimaryBuffer &primary(std::uint32_t object) const;
  [[nodiscard]] bool is_primary(std::uint32_t object) const;
  [[nodiscard]] bool is_direct_sound(std::uint32_t object) const;

  // The reference count after the change. The last release of an IDirectSound8 also ends its
  // buffers, as Windows does.
  std::uint32_t add_reference(std::uint32_t object);
  std::uint32_t release(memory::AddressSpace &memory, std::uint32_t object);

private:
  struct Object {
    std::uint32_t references = 1;
    std::unique_ptr<DirectSound> device;
    std::unique_ptr<PrimaryBuffer> primary;
    std::unique_ptr<SoundBuffer> secondary;
    std::uint32_t owner = 0; // the IDirectSound8 a buffer belongs to
  };

  std::uint32_t add(memory::AddressSpace &memory, std::uint32_t vtable, std::unique_ptr<Object> object);
  [[nodiscard]] Object &object(std::uint32_t address) const;
  void destroy(memory::AddressSpace &memory, std::uint32_t address);

  Settings settings_;
  std::uint32_t buffers_made_ = 0;
  lucent::Channel dump_channel_{"audio-dump"};
  com::GuestVtables vtables_;
  com::HostProxies proxies_;
  std::unordered_map<std::uint32_t, std::unique_ptr<Object>> objects_;
};

} // namespace win32guest::dsound
