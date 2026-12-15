#pragma once

#include "win32guest/dsound/wave_format.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>

namespace win32guest::dsound {

// A RIFF WAVE file of what a sound buffer played, in the buffer's own format: the `audio-dump`
// diagnostic. The header's sizes are written when the file closes.
class WaveDump {
public:
  WaveDump(const std::filesystem::path &path, const WaveFormat &format);
  ~WaveDump();
  WaveDump(const WaveDump &) = delete;
  WaveDump &operator=(const WaveDump &) = delete;
  WaveDump(WaveDump &&) = delete;
  WaveDump &operator=(WaveDump &&) = delete;

  void append(std::span<const std::uint8_t> frames);
  [[nodiscard]] bool is_open() const {
    return file_.is_open();
  }

private:
  std::ofstream file_;
  std::uint32_t data_offset_ = 0;
  std::uint32_t data_bytes_ = 0;
};

} // namespace win32guest::dsound
