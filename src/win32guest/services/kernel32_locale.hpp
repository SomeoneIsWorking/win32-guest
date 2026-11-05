#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The guest's one locale, English (United States).
std::span<const imports::Service> kernel32_locale();

} // namespace win32guest::services
