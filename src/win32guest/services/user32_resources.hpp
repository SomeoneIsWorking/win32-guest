#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// LoadIcon, LoadCursor and LoadImage of icon and cursor resources, and the system's stock set.
std::span<const imports::Service> user32_resources();

} // namespace win32guest::services
