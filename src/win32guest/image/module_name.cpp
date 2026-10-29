#include "win32guest/image/module_name.hpp"

#include <lucent/text.h>

namespace win32guest::image {

std::string module_key(std::string_view dll) {
  std::string key = lucent::text::ascii_lower(dll);
  if (key.find('.') == std::string::npos) {
    key += ".dll";
  }
  return key;
}

} // namespace win32guest::image
