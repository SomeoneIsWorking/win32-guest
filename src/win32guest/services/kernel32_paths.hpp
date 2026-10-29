#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 well-known directories, the current directory and full path names.
std::span<const imports::Service> kernel32_paths();

} // namespace win32guest::services
