#include "win32guest/gdi/bitmap_file.hpp"

#include <cstdlib>
#include <format>
#include <stdexcept>

namespace win32guest::gdi {
namespace {

constexpr std::size_t kFileHeaderBytes = 14;
constexpr std::size_t kInfoHeaderBytes = 40; // BITMAPINFOHEADER; later headers extend it
constexpr std::uint16_t kSignature = 0x4d42; // "BM"
constexpr std::uint32_t kBiRgb = 0;
constexpr std::int32_t kMaxSide = 1 << 15;

std::uint32_t load32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return bytes[at] | (bytes[at + 1] << 8U) | (bytes[at + 2] << 16U) |
         (static_cast<std::uint32_t>(bytes[at + 3]) << 24U);
}

std::uint16_t load16(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8U));
}

} // namespace

std::optional<BitmapPixels> decode_bitmap_file(std::span<const std::uint8_t> file) {
  if (file.size() < kFileHeaderBytes + kInfoHeaderBytes || load16(file, 0) != kSignature) {
    return std::nullopt;
  }
  const std::uint32_t bits_offset = load32(file, 10);
  const std::span<const std::uint8_t> info = file.subspan(kFileHeaderBytes);
  if (load32(info, 0) < kInfoHeaderBytes) {
    throw std::runtime_error("a bitmap file with a core header is not modelled");
  }
  const auto width = static_cast<std::int32_t>(load32(info, 4));
  const auto stored_height = static_cast<std::int32_t>(load32(info, 8));
  const std::uint16_t bits = load16(info, 14);
  const std::uint32_t compression = load32(info, 16);
  if (compression != kBiRgb || (bits != 24 && bits != 32)) {
    throw std::runtime_error(
        std::format("a {}-bit bitmap file with compression {} is not modelled", bits, compression));
  }
  const std::int32_t height = std::abs(stored_height);
  if (width <= 0 || height == 0 || width > kMaxSide || height > kMaxSide) {
    return std::nullopt;
  }
  const std::size_t stride = (static_cast<std::size_t>(width) * bits + 31) / 32 * 4;
  if (bits_offset > file.size() || file.size() - bits_offset < stride * static_cast<std::size_t>(height)) {
    return std::nullopt;
  }
  const std::size_t source_bytes = bits / 8U;
  BitmapPixels pixels{.width = width, .height = height, .bgrx = {}};
  pixels.bgrx.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
  for (std::int32_t row = 0; row < height; ++row) {
    const std::int32_t stored_row = stored_height < 0 ? row : height - 1 - row;
    const std::span<const std::uint8_t> source =
        file.subspan(bits_offset + static_cast<std::size_t>(stored_row) * stride, stride);
    std::uint8_t *target = pixels.bgrx.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(width) * 4;
    for (std::int32_t x = 0; x < width; ++x) {
      const std::size_t from = static_cast<std::size_t>(x) * source_bytes;
      target[x * 4] = source[from];
      target[x * 4 + 1] = source[from + 1];
      target[x * 4 + 2] = source[from + 2];
      target[x * 4 + 3] = 0;
    }
  }
  return pixels;
}

} // namespace win32guest::gdi
