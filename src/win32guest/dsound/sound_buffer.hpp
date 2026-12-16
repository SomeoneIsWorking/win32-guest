#pragma once

#include "win32guest/dsound/sound_output.hpp"
#include "win32guest/dsound/wave_dump.hpp"
#include "win32guest/dsound/wave_format.hpp"

#include <lucent/log.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

struct SDL_AudioStream;

namespace win32guest::dsound {

// The DSBCAPS_* flags a buffer is created with.
inline constexpr std::uint32_t kCapsPrimaryBuffer = 0x1;
inline constexpr std::uint32_t kCapsCtrl3d = 0x10;
inline constexpr std::uint32_t kCapsCtrlFrequency = 0x20;
inline constexpr std::uint32_t kCapsCtrlPan = 0x40;
inline constexpr std::uint32_t kCapsCtrlVolume = 0x80;
inline constexpr std::uint32_t kCapsCtrlFx = 0x200;
inline constexpr std::uint32_t kCapsLocSoftware = 0x8;

// A secondary sound buffer: the guest's ring of sample frames in guest memory, which the host
// device reads from the play cursor as it needs data, on SDL's audio thread, as a sound card reads
// a DirectSound buffer. The guest writes the bytes behind the play cursor between Lock and Unlock;
// only the cursors and play state are shared with the device, under the buffer's own mutex.
class SoundBuffer {
public:
  struct Memory {
    std::uint32_t guest; // the buffer's guest address, the base of its own allocation
    std::uint8_t *host;  // the same bytes in the host's view of guest memory
    std::uint32_t bytes;
  };

  // Throws std::runtime_error when SDL cannot make the stream. With `dump`, every byte played is
  // also written there as a WAV file.
  SoundBuffer(std::shared_ptr<SoundOutput> output,
              Memory memory,
              std::uint32_t flags,
              WaveFormat format,
              const std::optional<std::filesystem::path> &dump);
  ~SoundBuffer();
  SoundBuffer(const SoundBuffer &) = delete;
  SoundBuffer &operator=(const SoundBuffer &) = delete;
  SoundBuffer(SoundBuffer &&) = delete;
  SoundBuffer &operator=(SoundBuffer &&) = delete;

  [[nodiscard]] const Memory &memory() const {
    return memory_;
  }
  [[nodiscard]] std::uint32_t flags() const {
    return flags_;
  }
  [[nodiscard]] const WaveFormat &format() const {
    return format_;
  }

  void play(bool looping);
  void stop();
  // The play cursor, which is also where the guest may write from: the device has its own copy of
  // everything before it.
  [[nodiscard]] std::uint32_t position() const;
  void set_position(std::uint32_t position);
  [[nodiscard]] bool playing() const;
  [[nodiscard]] bool looping() const;
  // Attenuation in hundredths of a decibel, -10000 to 0.
  void set_volume(std::int32_t volume);
  [[nodiscard]] std::int32_t volume() const {
    return volume_;
  }
  // Hundredths of a decibel, -10000 (left only) to 10000 (right only), applied to the first two
  // channels of a buffer with two or more; the device's own mixer cannot pan one stream.
  void set_pan(std::int32_t pan);
  [[nodiscard]] std::int32_t pan() const;
  // Frames a second, 0 for the format's own rate.
  void set_frequency(std::uint32_t frequency);
  [[nodiscard]] std::uint32_t frequency() const {
    return frequency_ == 0 ? format_.rate : frequency_;
  }

  // The device wants `bytes` more of the buffer's frames: on SDL's audio thread.
  void feed(std::uint32_t bytes);

private:
  // What the device took, logged on the `audio` channel every few seconds of audio.
  void account(std::span<const std::uint8_t> frames);

  std::shared_ptr<SoundOutput> output_;
  Memory memory_;
  std::uint32_t flags_;
  WaveFormat format_;
  SDL_AudioStream *stream_ = nullptr;
  std::int32_t volume_ = 0;
  std::uint32_t frequency_ = 0;

  mutable std::mutex state_mutex_;
  std::uint32_t position_ = 0;
  bool playing_ = false;
  bool looping_ = false;
  std::int32_t pan_ = 0;

  // The audio thread's own.
  std::vector<std::uint8_t> scratch_;
  std::unique_ptr<WaveDump> dump_;
  lucent::Channel channel_{"audio"};
  std::uint64_t frames_played_ = 0;
  std::uint64_t frames_reported_ = 0;
  std::uint64_t requests_ = 0;
  double peak_ = 0.0;
};

} // namespace win32guest::dsound
