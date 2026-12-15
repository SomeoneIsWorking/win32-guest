#include "win32guest/dsound/wave_dump.hpp"

#include <array>
#include <limits>

namespace win32guest::dsound {
namespace {

constexpr std::uint32_t kRiffSizeOffset = 4;

void write32(std::ofstream &file, std::uint32_t value) {
  const std::array<char, 4> bytes{static_cast<char>(value),
                                  static_cast<char>(value >> 8U),
                                  static_cast<char>(value >> 16U),
                                  static_cast<char>(value >> 24U)};
  file.write(bytes.data(), bytes.size());
}

} // namespace

WaveDump::WaveDump(const std::filesystem::path &path, const WaveFormat &format)
    : file_(path, std::ios::binary | std::ios::trunc) {
  if (!file_) {
    return;
  }
  const auto format_bytes = static_cast<std::uint32_t>(format.bytes.size());
  file_.write("RIFF", 4);
  write32(file_, 0);
  file_.write("WAVEfmt ", 8);
  write32(file_, format_bytes);
  file_.write(reinterpret_cast<const char *>(format.bytes.data()), format_bytes);
  file_.write("data", 4);
  write32(file_, 0);
  data_offset_ = static_cast<std::uint32_t>(file_.tellp());
}

WaveDump::~WaveDump() {
  if (!file_) {
    return;
  }
  file_.seekp(kRiffSizeOffset);
  write32(file_, data_offset_ - 8 + data_bytes_);
  file_.seekp(data_offset_ - 4);
  write32(file_, data_bytes_);
}

void WaveDump::append(std::span<const std::uint8_t> frames) {
  if (!file_ || frames.size() > std::numeric_limits<std::uint32_t>::max() - data_offset_ - data_bytes_) {
    return;
  }
  file_.write(reinterpret_cast<const char *>(frames.data()), static_cast<std::streamsize>(frames.size()));
  data_bytes_ += static_cast<std::uint32_t>(frames.size());
}

} // namespace win32guest::dsound
