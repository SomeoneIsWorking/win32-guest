#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Moving and copying files by path.
std::span<const imports::Service> kernel32_file_moves();

} // namespace win32guest::services
