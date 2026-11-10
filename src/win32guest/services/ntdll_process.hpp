#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// ntdll's process queries a guest makes directly, and through them ntdll's module handle.
std::span<const imports::Service> ntdll_process();

} // namespace win32guest::services
