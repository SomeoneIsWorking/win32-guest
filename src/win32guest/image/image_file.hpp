#pragma once

#include "pe_image.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace win32guest::image {

// An x86 PE32 file read whole from disk, headers parsed by x86port. Throws std::runtime_error naming
// the path and the parse status.
class ImageFile {
public:
  explicit ImageFile(const std::filesystem::path &path);

  [[nodiscard]] const std::filesystem::path &path() const {
    return path_;
  }
  [[nodiscard]] std::span<const std::uint8_t> bytes() const {
    return bytes_;
  }
  [[nodiscard]] const X86pPeHeaders &headers() const {
    return headers_;
  }

private:
  std::filesystem::path path_;
  std::vector<std::uint8_t> bytes_;
  X86pPeHeaders headers_{};
};

} // namespace win32guest::image
