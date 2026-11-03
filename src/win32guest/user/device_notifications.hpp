#pragma once

#include "win32guest/user/user_handles.hpp"

#include <cstdint>

namespace win32guest::user {

// What RegisterDeviceNotification asked for: the window WM_DEVICECHANGE would reach, the
// DEV_BROADCAST device type and the DEVICE_NOTIFY flags.
struct DeviceFilter {
  std::uint32_t recipient = 0;
  std::uint32_t device_type = 0;
  std::uint32_t flags = 0;
};

// One registration. No host device-change source posts to it yet.
class DeviceNotification final : public UserObject {
public:
  explicit DeviceNotification(DeviceFilter filter) : filter_(filter) {}

  [[nodiscard]] const DeviceFilter &filter() const {
    return filter_;
  }

private:
  DeviceFilter filter_;
};

} // namespace win32guest::user
