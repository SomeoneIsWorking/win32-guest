#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Text measured and drawn with the DC's selected font.
std::span<const imports::Service> gdi32_text();

} // namespace win32guest::services
