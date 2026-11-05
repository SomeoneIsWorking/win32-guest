#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The Windows version the guest sees, and the checks against it.
std::span<const imports::Service> kernel32_version();

} // namespace win32guest::services
