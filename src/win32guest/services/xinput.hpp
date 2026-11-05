#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// XInput over the host's gamepads.
std::span<const imports::Service> xinput();

} // namespace win32guest::services
