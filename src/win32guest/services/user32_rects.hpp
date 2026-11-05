#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// RECT helpers.
std::span<const imports::Service> user32_rects();

} // namespace win32guest::services
