#pragma once

#include <string>
#include <string_view>

namespace win32guest::image {

// ASCII lower case; Win32 module and file names compare case-insensitively.
std::string lower(std::string_view text);

// The key a module is known by: lower case, with ".dll" appended when the name has no extension,
// as LoadLibrary does.
std::string module_key(std::string_view dll);

} // namespace win32guest::image
