#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// ETW provider registration; no trace session exists, so no provider is ever enabled.
std::span<const imports::Service> advapi32_tracing();

} // namespace win32guest::services
