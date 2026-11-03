#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// MonitorFromWindow and GetMonitorInfoW over the desktop's one monitor.
std::span<const imports::Service> user32_monitors();

} // namespace win32guest::services
