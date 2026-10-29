#include "win32guest/image/module_name.hpp"

#include <algorithm>
#include <cctype>

namespace win32guest::image {

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return out;
}

std::string module_key(std::string_view dll) {
  std::string key = lower(dll);
  if (key.find('.') == std::string::npos) {
    key += ".dll";
  }
  return key;
}

} // namespace win32guest::image
