#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace win32guest::dsound {

// The host playback device one DirectSound object plays through: SDL3's default playback device,
// or SDL's dummy driver when the process is silent or no host device opens. The dummy driver
// still takes the buffers' data at the device's real-time rate, so a guest paced by its play
// cursors is paced as on Windows. Buffers play as SDL audio streams bound to it, which SDL mixes.
class SoundOutput {
public:
  // Empty when not even the dummy driver opens.
  static std::shared_ptr<SoundOutput> open(bool silent);
  ~SoundOutput();
  SoundOutput(const SoundOutput &) = delete;
  SoundOutput &operator=(const SoundOutput &) = delete;
  SoundOutput(SoundOutput &&) = delete;
  SoundOutput &operator=(SoundOutput &&) = delete;

  [[nodiscard]] std::uint32_t device() const {
    return device_;
  }
  // The SDL driver's name ("pipewire", "dummy", ...).
  [[nodiscard]] const std::string &driver() const {
    return driver_;
  }

private:
  SoundOutput(std::uint32_t device, std::string driver) : device_(device), driver_(std::move(driver)) {}

  std::uint32_t device_;
  std::string driver_;
};

} // namespace win32guest::dsound
