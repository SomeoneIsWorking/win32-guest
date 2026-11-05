#include "win32guest/gdi/font_library.hpp"

#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <stdexcept>

namespace win32guest::gdi {
namespace {

constexpr std::int32_t kDefaultEmPixels = 12;
constexpr std::int32_t kBoldWeight = 700;
constexpr FT_Pos kHalfPixel = 32; // 26.6 fixed point
constexpr FT_Pos kPixelFraction = 63;
constexpr int kPixelShift = 6;
constexpr FT_ULong kLastBmpCode = 0xffff;

std::string lowered(std::string text) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return text;
}

// Faces a Windows install has and fontconfig's default match does not answer for.
std::string host_family(const std::string &family) {
  return lowered(family) == "lucida console" ? "monospace" : family;
}

class Face {
public:
  Face(FT_Library library, const std::filesystem::path &path, FT_Long index) {
    if (FT_New_Face(library, path.c_str(), index, &face_) != 0) {
      face_ = nullptr;
    }
  }
  ~Face() {
    if (face_ != nullptr) {
      FT_Done_Face(face_);
    }
  }
  Face(const Face &) = delete;
  Face &operator=(const Face &) = delete;
  Face(Face &&) = delete;
  Face &operator=(Face &&) = delete;

  [[nodiscard]] FT_Face get() const {
    return face_;
  }

private:
  FT_Face face_ = nullptr;
};

std::int32_t scaled(double units, double scale) {
  return static_cast<std::int32_t>(std::lround(units * scale));
}

} // namespace

// Outlives every SizedFace: `library_` is the first member.
struct FontLibrary::Library {
  Library() {
    if (FT_Init_FreeType(&freetype) != 0) {
      throw std::runtime_error("FreeType did not start");
    }
  }
  ~Library() {
    FT_Done_FreeType(freetype);
  }
  Library(const Library &) = delete;
  Library &operator=(const Library &) = delete;
  Library(Library &&) = delete;
  Library &operator=(Library &&) = delete;

  FT_Library freetype = nullptr;
};

struct FontLibrary::SizedFace {
  SizedFace(FT_Library library, const std::filesystem::path &path) : face(library, path, 0) {}
  Face face;
  TextMetrics metrics{};
};

FontLibrary::FontLibrary() : library_(std::make_unique<Library>()) {}

FontLibrary::~FontLibrary() = default;

std::uint32_t FontLibrary::add_file(const std::filesystem::path &path) {
  const Face first(library_->freetype, path, 0);
  if (first.get() == nullptr) {
    return 0;
  }
  const auto faces = static_cast<std::uint32_t>(first.get()->num_faces);
  for (std::uint32_t index = 0; index < faces; ++index) {
    const Face face(library_->freetype, path, index);
    if (face.get() == nullptr || face.get()->family_name == nullptr) {
      continue;
    }
    const std::string family = face.get()->family_name;
    registered_.emplace(lowered(family), path);
    if (face.get()->style_name != nullptr) {
      registered_.emplace(lowered(std::format("{} {}", family, face.get()->style_name)), path);
    }
  }
  return faces;
}

std::filesystem::path FontLibrary::file_of(const LogFont &font) const {
  const std::string &family = font.face;
  const auto found = registered_.find(lowered(family));
  if (found != registered_.end()) {
    return found->second;
  }
  const std::string wanted = host_family(family);
  FcPattern *const pattern = FcPatternCreate();
  FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>(wanted.c_str()));
  FcPatternAddInteger(pattern, FC_WEIGHT, font.weight >= kBoldWeight ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
  FcPatternAddInteger(pattern, FC_SLANT, font.italic != 0 ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
  FcConfigSubstitute(nullptr, pattern, FcMatchPattern);
  FcDefaultSubstitute(pattern);
  FcResult result = FcResultNoMatch;
  FcPattern *const match = FcFontMatch(nullptr, pattern, &result);
  FcPatternDestroy(pattern);
  std::filesystem::path path;
  FcChar8 *file = nullptr;
  if (match != nullptr && FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch) {
    path = reinterpret_cast<const char *>(file);
  }
  if (match != nullptr) {
    FcPatternDestroy(match);
  }
  if (path.empty()) {
    throw std::runtime_error(std::format("no font serves \"{}\"", family));
  }
  return path;
}

FontLibrary::SizedFace &FontLibrary::sized(const LogFont &font) {
  const std::string key =
      std::format("{}|{}|{}|{}", lowered(font.face), font.height, font.weight >= kBoldWeight, font.italic != 0);
  const auto found = sized_.find(key);
  if (found != sized_.end()) {
    return *found->second;
  }
  const std::filesystem::path path = file_of(font);
  auto entry = std::make_unique<SizedFace>(library_->freetype, path);
  const FT_Face face = entry->face.get();
  if (face == nullptr) {
    throw std::runtime_error(std::format("FreeType cannot read {}", path.string()));
  }
  const auto *const os2 = static_cast<const TT_OS2 *>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
  const bool has_os2 = os2 != nullptr && os2->version != 0xffff;
  const double ascent = has_os2 ? os2->usWinAscent : face->ascender;
  const double descent = has_os2 ? os2->usWinDescent : -face->descender;
  const double em = face->units_per_EM;
  // Positive lfHeight is the cell, negative the em, zero the default.
  double scale = kDefaultEmPixels / em;
  if (font.height > 0) {
    scale = font.height / (ascent + descent);
  } else if (font.height < 0) {
    scale = -font.height / em;
  }
  TextMetrics &metrics = entry->metrics;
  metrics.ascent = scaled(ascent, scale);
  metrics.descent = scaled(descent, scale);
  metrics.height = metrics.ascent + metrics.descent;
  metrics.internal_leading = std::max(0, metrics.height - scaled(em, scale));
  metrics.external_leading = std::max(0, scaled(face->height - ascent - descent, scale));
  metrics.maximum_width = scaled(static_cast<double>(face->bbox.xMax - face->bbox.xMin), scale);
  metrics.average_width = has_os2 ? scaled(os2->xAvgCharWidth, scale) : metrics.maximum_width / 2;
  metrics.first_char = has_os2 ? os2->usFirstCharIndex : 0x20;
  metrics.last_char = has_os2 ? os2->usLastCharIndex : 0xffff;
  metrics.fixed_pitch = FT_IS_FIXED_WIDTH(face) != 0;
  if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(std::max(1, scaled(em, scale)))) != 0) {
    throw std::runtime_error(std::format("FreeType cannot size {}", path.string()));
  }
  return *sized_.emplace(key, std::move(entry)).first->second;
}

TextMetrics FontLibrary::metrics(const LogFont &font) {
  return sized(font).metrics;
}

std::uint32_t FontLibrary::glyph_index(const LogFont &font, char32_t code_point) {
  return FT_Get_Char_Index(sized(font).face.get(), code_point);
}

std::int32_t FontLibrary::advance(const LogFont &font, std::uint32_t glyph) {
  const FT_Face face = sized(font).face.get();
  if (FT_Load_Glyph(face, glyph, FT_LOAD_DEFAULT) != 0) {
    throw std::runtime_error(std::format("FreeType cannot load glyph {}", glyph));
  }
  return static_cast<std::int32_t>((face->glyph->advance.x + kHalfPixel) >> kPixelShift);
}

GlyphSpacing FontLibrary::spacing(const LogFont &font, std::uint32_t glyph) {
  const std::int32_t pen = advance(font, glyph);
  const FT_Glyph_Metrics &outline = sized(font).face.get()->glyph->metrics;
  const FT_Pos left = outline.horiBearingX & ~kPixelFraction;
  const FT_Pos right = (outline.horiBearingX + outline.width + kPixelFraction) & ~kPixelFraction;
  const auto before = static_cast<std::int32_t>(left >> kPixelShift);
  const auto ink = static_cast<std::int32_t>((right - left) >> kPixelShift);
  return {.before = before, .ink = static_cast<std::uint32_t>(ink), .after = pen - before - ink};
}

std::vector<UnicodeRange> FontLibrary::unicode_ranges(const LogFont &font) {
  const FT_Face face = sized(font).face.get();
  std::vector<UnicodeRange> ranges;
  FT_UInt glyph = 0;
  for (FT_ULong code = FT_Get_First_Char(face, &glyph); glyph != 0 && code <= kLastBmpCode;
       code = FT_Get_Next_Char(face, code, &glyph)) {
    if (!ranges.empty() && ranges.back().first + FT_ULong{ranges.back().count} == code) {
      ++ranges.back().count;
    } else {
      ranges.push_back({.first = static_cast<std::uint16_t>(code), .count = 1});
    }
  }
  return ranges;
}

RenderedGlyph FontLibrary::render(const LogFont &font, std::uint32_t glyph) {
  const FT_Face face = sized(font).face.get();
  if (FT_Load_Glyph(face, glyph, FT_LOAD_RENDER) != 0) {
    throw std::runtime_error(std::format("FreeType cannot render glyph {}", glyph));
  }
  const FT_GlyphSlot slot = face->glyph;
  const FT_Bitmap &bitmap = slot->bitmap;
  RenderedGlyph rendered{.left = slot->bitmap_left,
                         .top = slot->bitmap_top,
                         .width = static_cast<std::int32_t>(bitmap.width),
                         .height = static_cast<std::int32_t>(bitmap.rows),
                         .coverage = {}};
  rendered.coverage.resize(std::size_t{bitmap.width} * bitmap.rows);
  for (unsigned row = 0; row < bitmap.rows; ++row) {
    const unsigned char *const source = bitmap.buffer + static_cast<std::ptrdiff_t>(row) * bitmap.pitch;
    std::copy_n(source, bitmap.width, rendered.coverage.begin() + static_cast<std::ptrdiff_t>(row) * bitmap.width);
  }
  return rendered;
}

} // namespace win32guest::gdi
