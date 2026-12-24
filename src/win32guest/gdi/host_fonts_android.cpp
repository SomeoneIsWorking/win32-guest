#include "win32guest/gdi/host_fonts.hpp"

#include <android/font.h>
#include <android/font_matcher.h>

namespace win32guest::gdi {
namespace {

// A letter every Latin font has: the matcher picks a font that can show it.
constexpr std::uint16_t kSample[] = {u'A'};

} // namespace

// Android knows its fonts by generic family; an unknown name gets the default sans-serif face.
std::filesystem::path host_font_file(const HostFont &font) {
  AFontMatcher *const matcher = AFontMatcher_create();
  AFontMatcher_setStyle(matcher, font.bold ? AFONT_WEIGHT_BOLD : AFONT_WEIGHT_NORMAL, font.italic);
  AFont *const match = AFontMatcher_match(matcher, font.family.c_str(), kSample, 1, nullptr);
  AFontMatcher_destroy(matcher);
  std::filesystem::path path = AFont_getFontFilePath(match);
  AFont_close(match);
  return path;
}

} // namespace win32guest::gdi
