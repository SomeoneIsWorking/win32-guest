#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// RegisterClass(Ex)W and UnregisterClassW.
std::span<const imports::Service> user32_classes();

} // namespace win32guest::services
