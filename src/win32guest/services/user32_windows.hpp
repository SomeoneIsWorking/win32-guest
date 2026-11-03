#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// CreateWindowExW, DestroyWindow and the window's geometry, styles, text and input roles.
std::span<const imports::Service> user32_windows();

} // namespace win32guest::services
