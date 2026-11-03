#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 thread creation, exit, suspension and scheduling hints.
std::span<const imports::Service> kernel32_threads();

} // namespace win32guest::services
