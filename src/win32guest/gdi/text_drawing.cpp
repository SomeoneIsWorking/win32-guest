#include "win32guest/gdi/text_drawing.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>

namespace win32guest::gdi {
namespace {

constexpr std::uint32_t kAlignHorizontalMask = 0x06; // TA_CENTER | TA_RIGHT
constexpr std::uint32_t kAlignVerticalMask = 0x18;   // TA_BASELINE | TA_BOTTOM
constexpr std::uint32_t kAlignBottom = 0x08;
constexpr std::uint32_t kAlignBaseline = 0x18;
constexpr std::uint32_t kBackgroundOpaque = 2;
constexpr std::uint32_t kBytesPerPixel = 4;
constexpr std::uint32_t kFullCoverage = 255;

// A COLORREF and how much of it covers a pixel.
struct Ink {
  std::uint32_t color;
  std::uint32_t coverage;
};

// The rows and columns of a DIB section in guest memory.
class Surface {
public:
  Surface(const memory::AddressSpace &memory, const Bitmap::Layout &layout)
      : memory_(memory), layout_(layout), rows_(std::abs(layout.height)) {
    if (layout.bits_per_pixel != kBytesPerPixel * 8) {
      throw std::runtime_error("text on a DIB section other than 32-bit is not modelled");
    }
  }

  [[nodiscard]] TextRect bounds() const {
    return {.left = 0, .top = 0, .right = layout_.width, .bottom = rows_};
  }

  // Blends `ink` over the pixel; a DIB pixel is B, G, R, unused.
  void blend(Point at, Ink ink) const {
    const std::int32_t row = layout_.height < 0 ? at.y : rows_ - 1 - at.y;
    const std::uint32_t address = layout_.pixels + static_cast<std::uint32_t>(row) * layout_.stride +
                                  static_cast<std::uint32_t>(at.x) * kBytesPerPixel;
    std::array<std::uint8_t, kBytesPerPixel> pixel{};
    if (!memory_.read(address, pixel)) {
      throw std::runtime_error("a DIB section's pixels are unmapped");
    }
    for (std::size_t channel = 0; channel < 3; ++channel) {
      const std::uint32_t source = (ink.color >> ((2 - channel) * 8)) & 0xff;
      pixel.at(channel) = static_cast<std::uint8_t>(
          (source * ink.coverage + pixel.at(channel) * (kFullCoverage - ink.coverage) + kFullCoverage / 2) /
          kFullCoverage);
    }
    if (!memory_.write(address, pixel)) {
      throw std::runtime_error("a DIB section's pixels are unmapped");
    }
  }

private:
  const memory::AddressSpace &memory_;
  Bitmap::Layout layout_;
  std::int32_t rows_;
};

TextRect intersect(TextRect a, TextRect b) {
  return {.left = std::max(a.left, b.left),
          .top = std::max(a.top, b.top),
          .right = std::min(a.right, b.right),
          .bottom = std::min(a.bottom, b.bottom)};
}

void fill(const Surface &surface, TextRect rect, std::uint32_t color) {
  for (std::int32_t y = rect.top; y < rect.bottom; ++y) {
    for (std::int32_t x = rect.left; x < rect.right; ++x) {
      surface.blend({.x = x, .y = y}, {.color = color, .coverage = kFullCoverage});
    }
  }
}

std::int32_t baseline(const DeviceContext &dc, const TextMetrics &metrics, std::int32_t y) {
  const std::uint32_t vertical = dc.text_align & kAlignVerticalMask;
  if (vertical == kAlignBaseline) {
    return y;
  }
  return vertical == kAlignBottom ? y - metrics.descent : y + metrics.ascent;
}

} // namespace

void draw_text(const memory::AddressSpace &memory,
               const Bitmap::Layout &target,
               const DeviceContext &dc,
               FontLibrary &fonts,
               const LogFont &font,
               const TextRun &run) {
  if ((dc.text_align & kAlignHorizontalMask) != 0) {
    throw std::runtime_error("centred or right-aligned text is not modelled");
  }
  const Surface surface(memory, target);
  const TextRect clip = run.clip ? intersect(*run.clip, surface.bounds()) : surface.bounds();
  if (run.opaque) {
    fill(surface, intersect(*run.opaque, clip), dc.background_color);
  }
  const TextMetrics metrics = fonts.metrics(font);
  const std::int32_t pen_y = baseline(dc, metrics, run.origin.y);
  std::int32_t pen_x = run.origin.x;
  if (dc.background_mode == kBackgroundOpaque) {
    std::int32_t width = 0;
    for (const std::int32_t advance : run.advances) {
      width += advance;
    }
    const std::int32_t top = pen_y - metrics.ascent;
    fill(surface,
         intersect({.left = pen_x, .top = top, .right = pen_x + width, .bottom = top + metrics.height}, clip),
         dc.background_color);
  }
  for (std::size_t i = 0; i < run.glyphs.size(); ++i) {
    const RenderedGlyph glyph = fonts.render(font, run.glyphs.at(i));
    const std::int32_t left = pen_x + glyph.left;
    const std::int32_t top = pen_y - glyph.top;
    for (std::int32_t row = 0; row < glyph.height; ++row) {
      for (std::int32_t column = 0; column < glyph.width; ++column) {
        const std::int32_t x = left + column;
        const std::int32_t y = top + row;
        const std::uint32_t coverage = glyph.coverage.at(
            static_cast<std::size_t>(row) * static_cast<std::size_t>(glyph.width) + static_cast<std::size_t>(column));
        if (coverage != 0 && x >= clip.left && x < clip.right && y >= clip.top && y < clip.bottom) {
          surface.blend({.x = x, .y = y}, {.color = dc.text_color, .coverage = coverage});
        }
      }
    }
    pen_x += run.advances.at(i);
  }
}

} // namespace win32guest::gdi
