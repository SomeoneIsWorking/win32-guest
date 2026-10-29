#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 process and module identity: ids, command line, version, startup info, last error,
// modules and procedure lookup, exit.
std::span<const imports::Service> kernel32_process();

} // namespace win32guest::services
