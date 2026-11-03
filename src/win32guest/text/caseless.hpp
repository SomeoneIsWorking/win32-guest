#pragma once

#include <string_view>

namespace win32guest::text {

// Windows name order for environment variables and registry keys and values: ASCII letters compare
// without case.
struct CaselessLess {
  using is_transparent = void;
  bool operator()(std::string_view left, std::string_view right) const;
};

} // namespace win32guest::text
