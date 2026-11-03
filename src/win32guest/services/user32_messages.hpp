#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// The message loop: Peek/Get/Translate/DispatchMessageW, posting, DefWindowProcW and CallWindowProcW.
std::span<const imports::Service> user32_messages();

} // namespace win32guest::services
