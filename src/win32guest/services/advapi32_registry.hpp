#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// RegOpenKey(Ex), RegQueryValueEx, RegEnumKeyEx, RegQueryInfoKey and RegCloseKey over the
// process registry.
std::span<const imports::Service> advapi32_registry();

} // namespace win32guest::services
