#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 directory enumeration: FindFirstFile, FindFirstFileEx, FindNextFile, FindClose.
std::span<const imports::Service> kernel32_find_files();

} // namespace win32guest::services
