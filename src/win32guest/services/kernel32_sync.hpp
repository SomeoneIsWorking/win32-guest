#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 critical sections, interlocked operations and thread-local storage.
std::span<const imports::Service> kernel32_sync();

} // namespace win32guest::services
