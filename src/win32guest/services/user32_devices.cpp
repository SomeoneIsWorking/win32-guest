#include "win32guest/services/user32_devices.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/user/device_notifications.hpp"

#include <lucent/log.h>

#include <array>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kDeviceNotifyServiceHandle = 0x1;

// (recipient, DEV_BROADCAST_HDR filter, flags)
void register_device_notification_w(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t recipient = call.arg(0);
  const std::uint32_t flags = call.arg(2);
  if ((flags & kDeviceNotifyServiceHandle) != 0) {
    throw std::runtime_error("RegisterDeviceNotification for a service is not modelled");
  }
  if (!process.windows().get(recipient) || call.arg(1) == 0) {
    call.set_last_error(recipient == 0 ? kErrorInvalidParameter : kErrorInvalidWindowHandle);
    call.ret(0);
    return;
  }
  const std::uint32_t device_type = load32(call.memory(), call.arg(1) + 4);
  const std::uint32_t handle = process.user_handles().insert(std::make_shared<user::DeviceNotification>(
      user::DeviceFilter{.recipient = recipient, .device_type = device_type, .flags = flags}));
  lucent::debug("windows",
                "device notification {:#x} for window {:#x}: type {} flags {:#x}",
                handle,
                recipient,
                device_type,
                flags);
  call.ret(handle);
}

// (notification)
void unregister_device_notification(abi::GuestCall &call, process::Process &process) {
  if (!process.user_handles().get<user::DeviceNotification>(call.arg(0))) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  process.user_handles().remove(call.arg(0));
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "RegisterDeviceNotificationW"}, register_device_notification_w, 3},
    imports::Service{{"user32.dll", "UnregisterDeviceNotification"}, unregister_device_notification, 1},
};

} // namespace

std::span<const imports::Service> user32_devices() {
  return kServices;
}

} // namespace win32guest::services
