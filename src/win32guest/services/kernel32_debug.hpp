#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 debugger interface: the guest's debug output goes to the log channel "guest".
std::span<const imports::Service> kernel32_debug();

} // namespace win32guest::services
