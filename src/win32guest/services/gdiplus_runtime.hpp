#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// GDI+ start-up and its allocator.
std::span<const imports::Service> gdiplus_runtime();

} // namespace win32guest::services
