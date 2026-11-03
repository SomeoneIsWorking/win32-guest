#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// WINMM multimedia timer services over the process clock.
std::span<const imports::Service> winmm_time();

} // namespace win32guest::services
