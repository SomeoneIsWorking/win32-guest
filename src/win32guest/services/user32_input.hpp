#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// USER32 cursor and screen metrics over the guest desktop.
std::span<const imports::Service> user32_input();

} // namespace win32guest::services
