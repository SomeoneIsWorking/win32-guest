#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 resources of the mapped guest modules: FindResource, LoadResource, LockResource,
// SizeofResource, FreeResource.
std::span<const imports::Service> kernel32_resources();

} // namespace win32guest::services
