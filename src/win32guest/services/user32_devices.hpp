#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// RegisterDeviceNotificationW and UnregisterDeviceNotification.
std::span<const imports::Service> user32_devices();

} // namespace win32guest::services
