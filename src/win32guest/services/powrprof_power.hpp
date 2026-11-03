#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// POWRPROF power information.
std::span<const imports::Service> powrprof_power();

} // namespace win32guest::services
