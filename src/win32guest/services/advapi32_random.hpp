#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// RtlGenRandom over the host's entropy.
std::span<const imports::Service> advapi32_random();

} // namespace win32guest::services
