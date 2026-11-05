#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Device contexts, their selections and text state, DIB sections and stock objects.
std::span<const imports::Service> gdi32_objects();

} // namespace win32guest::services
