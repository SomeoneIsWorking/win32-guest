#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The names of the machine and of the user running the process.
std::span<const imports::Service> host_identity();

} // namespace win32guest::services
