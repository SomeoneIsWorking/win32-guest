#include "win32guest/services/gdi32_text.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/gdi/text_drawing.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/gdi32_fonts.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <memory>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kEtoOpaque = 0x02;
constexpr std::uint32_t kEtoClipped = 0x04;
constexpr std::uint32_t kEtoGlyphIndex = 0x10;
constexpr std::uint32_t kEtoKnown = kEtoOpaque | kEtoClipped | kEtoGlyphIndex;

std::vector<char16_t> load_units(const memory::AddressSpace &memory, std::uint32_t address, std::uint32_t count) {
  std::vector<char16_t> units(count);
  if (count != 0 && !memory.read(address, {reinterpret_cast<std::uint8_t *>(units.data()), std::size_t{count} * 2})) {
    throw std::runtime_error("a GDI text argument is unmapped");
  }
  return units;
}

// One UTF-16 unit or 16-bit glyph at `address`.
void store_unit(const memory::AddressSpace &memory, std::uint32_t address, std::array<std::uint8_t, 2> unit) {
  if (!memory.write(address, unit)) {
    throw std::runtime_error("a GDI text result is unmapped");
  }
}

std::array<std::uint8_t, 2> unit_bytes(std::uint32_t value) {
  return {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8)};
}

// The glyphs and advances of UTF-16 text, a surrogate pair being one code point.
struct Shaped {
  std::vector<std::uint32_t> glyphs;
  std::vector<std::int32_t> advances;
};

Shaped shape(gdi::FontLibrary &fonts, const gdi::LogFont &font, const std::vector<char16_t> &units) {
  Shaped shaped;
  for (std::size_t i = 0; i < units.size(); ++i) {
    char32_t code = units.at(i);
    if (code >= 0xd800 && code < 0xdc00 && i + 1 < units.size()) {
      code = 0x10000 + ((code - 0xd800) << 10) + (units.at(i + 1) - 0xdc00);
      ++i;
    }
    const std::uint32_t glyph = fonts.glyph_index(font, code);
    shaped.glyphs.push_back(glyph);
    shaped.advances.push_back(fonts.advance(font, glyph));
  }
  return shaped;
}

std::int32_t total(const std::vector<std::int32_t> &advances) {
  std::int32_t width = 0;
  for (const std::int32_t advance : advances) {
    width += advance;
  }
  return width;
}

// (dc, text, count, SIZE out)
void get_text_extent_point_32_w(abi::GuestCall &call, Process &process) {
  const auto selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  gdi::FontLibrary &fonts = process.fonts();
  const gdi::LogFont &font = selected->logical();
  const Shaped shaped = shape(fonts, font, load_units(memory, call.arg(1), call.arg(2)));
  store32(memory, call.arg(3), static_cast<std::uint32_t>(total(shaped.advances)));
  store32(memory, call.arg(3) + 4, static_cast<std::uint32_t>(fonts.metrics(font).height));
  call.ret(1);
}

// (dc, text, count, max extent, GCP_RESULTSW, flags): left to right, one glyph per character, so
// the order is the identity. Answers the extent, height in the high word.
void get_character_placement_w(abi::GuestCall &call, Process &process) {
  const auto selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  gdi::FontLibrary &fonts = process.fonts();
  const gdi::LogFont &font = selected->logical();
  const std::vector<char16_t> units = load_units(memory, call.arg(1), call.arg(2));
  const Shaped shaped = shape(fonts, font, units);
  const std::int32_t width = total(shaped.advances);
  const std::uint32_t results = call.arg(4);
  if (results != 0) {
    const std::uint32_t out_string = load32(memory, results + 4);
    const std::uint32_t order = load32(memory, results + 8);
    const std::uint32_t dx = load32(memory, results + 12);
    const std::uint32_t caret = load32(memory, results + 16);
    const std::uint32_t glyphs = load32(memory, results + 24);
    const auto count = static_cast<std::uint32_t>(shaped.glyphs.size());
    std::int32_t position = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
      if (out_string != 0) {
        store_unit(memory, out_string + i * 2, unit_bytes(units.at(i)));
      }
      if (order != 0) {
        store32(memory, order + i * 4, i);
      }
      if (dx != 0) {
        store32(memory, dx + i * 4, static_cast<std::uint32_t>(shaped.advances.at(i)));
      }
      if (caret != 0) {
        store32(memory, caret + i * 4, static_cast<std::uint32_t>(position));
      }
      if (glyphs != 0) {
        store_unit(memory, glyphs + i * 2, unit_bytes(shaped.glyphs.at(i)));
      }
      position += shaped.advances.at(i);
    }
    store32(memory, results + 28, count);
    store32(memory, results + 32, count);
  }
  const auto height = static_cast<std::uint32_t>(fonts.metrics(font).height);
  call.ret((static_cast<std::uint32_t>(width) & 0xffff) | (height << 16));
}

std::optional<gdi::TextRect> load_rect(const memory::AddressSpace &memory, std::uint32_t address) {
  if (address == 0) {
    return std::nullopt;
  }
  return gdi::TextRect{.left = static_cast<std::int32_t>(load32(memory, address)),
                       .top = static_cast<std::int32_t>(load32(memory, address + 4)),
                       .right = static_cast<std::int32_t>(load32(memory, address + 8)),
                       .bottom = static_cast<std::int32_t>(load32(memory, address + 12))};
}

// (dc, x, y, options, rect, text or glyphs, count, advances)
void ext_text_out_w(abi::GuestCall &call, Process &process) {
  const auto selected = selected_font(call, process);
  if (selected == nullptr) {
    call.ret(0);
    return;
  }
  const std::uint32_t options = call.arg(3);
  if ((options & ~kEtoKnown) != 0) {
    throw std::runtime_error("ExtTextOutW with these options is not modelled");
  }
  const auto dc = process.gdi_handles().get<gdi::DeviceContext>(call.arg(0));
  const auto bitmap = process.gdi_handles().get<gdi::Bitmap>(dc->bitmap);
  if (bitmap == nullptr) {
    throw std::runtime_error("text on a DC with no DIB section is not modelled");
  }
  const memory::AddressSpace &memory = call.memory();
  gdi::FontLibrary &fonts = process.fonts();
  const gdi::LogFont &font = selected->logical();
  const std::vector<char16_t> units = load_units(memory, call.arg(5), call.arg(6));
  Shaped shaped;
  if ((options & kEtoGlyphIndex) != 0) {
    for (const char16_t glyph : units) {
      shaped.glyphs.push_back(glyph);
      shaped.advances.push_back(fonts.advance(font, glyph));
    }
  } else {
    shaped = shape(fonts, font, units);
  }
  if (call.arg(7) != 0) {
    for (std::size_t i = 0; i < shaped.advances.size(); ++i) {
      shaped.advances.at(i) =
          static_cast<std::int32_t>(load32(memory, call.arg(7) + static_cast<std::uint32_t>(i) * 4));
    }
  }
  const std::optional<gdi::TextRect> rect = load_rect(memory, call.arg(4));
  gdi::draw_text(memory,
                 bitmap->layout(),
                 *dc,
                 fonts,
                 font,
                 {.origin = {.x = static_cast<std::int32_t>(call.arg(1)), .y = static_cast<std::int32_t>(call.arg(2))},
                  .glyphs = std::move(shaped.glyphs),
                  .advances = std::move(shaped.advances),
                  .opaque = (options & kEtoOpaque) != 0 ? rect : std::nullopt,
                  .clip = (options & kEtoClipped) != 0 ? rect : std::nullopt});
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"gdi32.dll", "GetTextExtentPoint32W"}, get_text_extent_point_32_w, 4},
    imports::Service{{"gdi32.dll", "GetCharacterPlacementW"}, get_character_placement_w, 6},
    imports::Service{{"gdi32.dll", "ExtTextOutW"}, ext_text_out_w, 8},
};

} // namespace

std::span<const imports::Service> gdi32_text() {
  return kServices;
}

} // namespace win32guest::services
