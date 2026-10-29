#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 clocks and waits that read the guest clock.
std::span<const imports::Service> kernel32_time();

} // namespace win32guest::services
