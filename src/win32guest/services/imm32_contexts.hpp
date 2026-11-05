#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Input method contexts: the host offers no IME, so a guest gets none.
std::span<const imports::Service> imm32_contexts();

} // namespace win32guest::services
