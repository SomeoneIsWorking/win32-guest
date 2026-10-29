#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 handle lifetime: CloseHandle.
std::span<const imports::Service> kernel32_handles();

} // namespace win32guest::services
