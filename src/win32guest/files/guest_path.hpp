#pragma once

#include <string>
#include <string_view>

namespace win32guest::files {

// GetFullPathName's rule: `path` made absolute against `current` (an absolute "X:\..." path), with
// '/' read as '\', "." and ".." resolved, and a trailing separator kept.
std::string full_path(std::string_view current, std::string_view path);

} // namespace win32guest::files
