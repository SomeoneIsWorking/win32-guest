#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace win32guest::gdi {

// A decoded .bmp: rows top first, each pixel B, G, R, 0.
struct BitmapPixels {
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::vector<std::uint8_t> bgrx;
};

// An uncompressed 24- or 32-bit Windows bitmap file; empty when `file` is no bitmap file. Throws
// std::runtime_error for a bitmap file of any other format.
std::optional<BitmapPixels> decode_bitmap_file(std::span<const std::uint8_t> file);

} // namespace win32guest::gdi
