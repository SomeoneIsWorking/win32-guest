#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 virtual memory: Virtual*, GlobalMemoryStatus(Ex) and Get(Native)SystemInfo, over the
// process AddressSpace.
std::span<const imports::Service> kernel32_virtual_memory();

} // namespace win32guest::services
