#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The cursor's position, clip rectangle, display count and shape.
std::span<const imports::Service> user32_cursor();

} // namespace win32guest::services
