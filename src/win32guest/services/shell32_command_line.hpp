#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// SHELL32 command-line services.
std::span<const imports::Service> shell32_command_line();

} // namespace win32guest::services
