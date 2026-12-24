#include "win32guest/gdi/host_fonts.hpp"

#include <fontconfig/fontconfig.h>

namespace win32guest::gdi {

std::filesystem::path host_font_file(const HostFont &font) {
  FcPattern *const pattern = FcPatternCreate();
  FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>(font.family.c_str()));
  FcPatternAddInteger(pattern, FC_WEIGHT, font.bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
  FcPatternAddInteger(pattern, FC_SLANT, font.italic ? FC_SLANT_ITALIC : FC_SLANT_ROMAN);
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
  return path;
}

} // namespace win32guest::gdi
