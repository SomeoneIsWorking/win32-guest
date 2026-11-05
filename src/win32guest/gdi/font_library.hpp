#pragma once

#include "win32guest/gdi/objects.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace win32guest::gdi {

// TEXTMETRIC's measured fields, in pixels.
struct TextMetrics {
  std::int32_t height;
  std::int32_t ascent;
  std::int32_t descent;
  std::int32_t internal_leading;
  std::int32_t external_leading;
  std::int32_t average_width;
  std::int32_t maximum_width;
  std::uint16_t first_char;
  std::uint16_t last_char;
  bool fixed_pitch;
};

// One glyph's coverage, 0 to 255, placed relative to the pen on the baseline.
struct RenderedGlyph {
  std::int32_t left;
  std::int32_t top;
  std::int32_t width;
  std::int32_t height;
  std::vector<std::uint8_t> coverage; // rows of `width` bytes
};

// ABC spacing of one glyph, in pixels: the gap before its ink, the ink, the gap after.
struct GlyphSpacing {
  std::int32_t before;
  std::uint32_t ink;
  std::int32_t after;
};

// A run of consecutive UTF-16 code units the font has glyphs for.
struct UnicodeRange {
  std::uint16_t first;
  std::uint16_t count;
};

// The fonts a guest can name: the files AddFontResourceEx registered, then the host's through
// fontconfig. Metrics come from the font file by FreeType under GDI's height rule.
class FontLibrary {
public:
  FontLibrary();
  ~FontLibrary();
  FontLibrary(const FontLibrary &) = delete;
  FontLibrary &operator=(const FontLibrary &) = delete;
  FontLibrary(FontLibrary &&) = delete;
  FontLibrary &operator=(FontLibrary &&) = delete;

  // The faces added from `path`; 0 when FreeType cannot read it.
  std::uint32_t add_file(const std::filesystem::path &path);
  // Throws std::runtime_error when no font file serves `font`.
  [[nodiscard]] TextMetrics metrics(const LogFont &font);
  // The glyph of a code point, 0 for the missing glyph.
  [[nodiscard]] std::uint32_t glyph_index(const LogFont &font, char32_t code_point);
  // How far a glyph moves the pen, in pixels.
  [[nodiscard]] std::int32_t advance(const LogFont &font, std::uint32_t glyph);
  [[nodiscard]] GlyphSpacing spacing(const LogFont &font, std::uint32_t glyph);
  // The basic multilingual plane's covered code points, ascending.
  [[nodiscard]] std::vector<UnicodeRange> unicode_ranges(const LogFont &font);
  [[nodiscard]] RenderedGlyph render(const LogFont &font, std::uint32_t glyph);

private:
  struct Library;
  struct SizedFace;

  [[nodiscard]] std::filesystem::path file_of(const LogFont &font) const;
  // The file's face at the font's size, opened once per logical font.
  [[nodiscard]] SizedFace &sized(const LogFont &font);

  std::unique_ptr<Library> library_;
  std::map<std::string, std::filesystem::path> registered_; // lowered family and "family style"
  std::map<std::string, std::unique_ptr<SizedFace>> sized_;
};

} // namespace win32guest::gdi
