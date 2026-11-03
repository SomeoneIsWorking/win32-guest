#include "win32guest/services/user32_monitors.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/window_messages.hpp"

#include <array>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kDefaultToNull = 0; // MONITOR_DEFAULTTONULL
constexpr std::uint32_t kMonitorInfoBytes = 40;
constexpr std::uint32_t kMonitorInfoExBytes = 104;
constexpr std::uint32_t kPrimary = 1; // MONITORINFOF_PRIMARY
constexpr std::uint32_t kDeviceNameUnits = 32;
constexpr std::u16string_view kDeviceName = u"\\\\.\\DISPLAY1";

bool overlaps(user::Rect a, user::Rect b) {
  return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

// (window, flags): the monitor the window overlaps, else what the flags fall back to.
void monitor_from_window(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = process.windows().get(call.arg(0));
  if (!window) {
    call.set_last_error(kErrorInvalidWindowHandle);
    call.ret(0);
    return;
  }
  const bool on_screen = overlaps(window->rect(), process.desktop().screen());
  call.ret(on_screen || call.arg(1) != kDefaultToNull ? user::Desktop::kMonitor : 0);
}

// (monitor, MONITORINFO or MONITORINFOEXW)
void get_monitor_info_w(abi::GuestCall &call, Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t info = call.arg(1);
  const std::uint32_t size = info == 0 ? 0 : load32(memory, info);
  if (call.arg(0) != user::Desktop::kMonitor || (size != kMonitorInfoBytes && size != kMonitorInfoExBytes)) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const user::Rect screen = process.desktop().screen();
  store_rect(memory, info + 4, screen);
  store_rect(memory, info + 20, screen);
  store32(memory, info + 36, kPrimary);
  if (size == kMonitorInfoExBytes) {
    static_cast<void>(copy_wide(memory, {info + kMonitorInfoBytes, kDeviceNameUnits}, kDeviceName));
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "MonitorFromWindow"}, monitor_from_window, 2},
    imports::Service{{"user32.dll", "GetMonitorInfoW"}, get_monitor_info_w, 2},
};

} // namespace

std::span<const imports::Service> user32_monitors() {
  return kServices;
}

} // namespace win32guest::services
