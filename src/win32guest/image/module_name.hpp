#pragma once

#include <string>
#include <string_view>

namespace win32guest::image {

// The key a module is known by: lower case, with ".dll" appended when the name has no extension,
// as LoadLibrary does.
std::string module_key(std::string_view dll);

} // namespace win32guest::image
