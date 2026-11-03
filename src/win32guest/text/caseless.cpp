#include "win32guest/text/caseless.hpp"

#include <lucent/text.h>

namespace win32guest::text {

bool CaselessLess::operator()(std::string_view left, std::string_view right) const {
  return lucent::text::ascii_lower(left) < lucent::text::ascii_lower(right);
}

} // namespace win32guest::text
