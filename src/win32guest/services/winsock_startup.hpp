#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Winsock start-up, clean-up and its per-thread error, for WSOCK32 and WS2_32 by their shared
// ordinals.
std::span<const imports::Service> winsock_startup();

} // namespace win32guest::services
