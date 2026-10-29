#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 environment blocks and variables.
std::span<const imports::Service> kernel32_environment();

} // namespace win32guest::services
