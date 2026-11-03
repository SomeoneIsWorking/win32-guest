#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// KERNEL32 directory creation and removal on the mounted host directories.
std::span<const imports::Service> kernel32_directories();

} // namespace win32guest::services
