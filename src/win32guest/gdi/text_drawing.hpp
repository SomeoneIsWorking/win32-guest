#pragma once

#include "win32guest/gdi/font_library.hpp"
#include "win32guest/gdi/objects.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace win32guest::gdi {

struct Point {
  std::int32_t x;
  std::int32_t y;
};

struct TextRect {
  std::int32_t left;
  std::int32_t top;
  std::int32_t right;
  std::int32_t bottom;
};

// One ExtTextOut: glyphs at their pen advances from `origin`, which the DC's alignment places.
struct TextRun {
  Point origin;
  std::vector<std::uint32_t> glyphs;
  std::vector<std::int32_t> advances;
  std::optional<TextRect> opaque; // filled with the background colour first
  std::optional<TextRect> clip;
};

// Draws into the 32-bit DIB section selected in `dc`. Throws std::runtime_error for any other
// target or an alignment other than left.
void draw_text(const memory::AddressSpace &memory,
               const Bitmap::Layout &target,
               const DeviceContext &dc,
               FontLibrary &fonts,
               const LogFont &font,
               const TextRun &run);

} // namespace win32guest::gdi
