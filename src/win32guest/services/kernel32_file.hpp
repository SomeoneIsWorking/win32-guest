#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 file handles: the standard handles of a process without a console, and file types.
std::span<const imports::Service> kernel32_file();

} // namespace win32guest::services
