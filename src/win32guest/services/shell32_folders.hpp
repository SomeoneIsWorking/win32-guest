#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// SHELL32 known-folder services.
std::span<const imports::Service> shell32_folders();

} // namespace win32guest::services
