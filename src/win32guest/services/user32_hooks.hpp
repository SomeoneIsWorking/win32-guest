#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// SetWindowsHookExW, UnhookWindowsHookEx and CallNextHookEx for low-level keyboard hooks.
std::span<const imports::Service> user32_hooks();

} // namespace win32guest::services
