#include "win32guest/services/user32_input.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kSmCxScreen = 0;
constexpr std::uint32_t kSmCyScreen = 1;
constexpr std::uint32_t kSmCMouseButtons = 43;
constexpr std::uint32_t kSmMousePresent = 19;
constexpr std::uint32_t kSmCMonitors = 80;
constexpr std::uint32_t kSmXVirtualScreen = 76;
constexpr std::uint32_t kSmYVirtualScreen = 77;
constexpr std::uint32_t kSmCxVirtualScreen = 78;
constexpr std::uint32_t kSmCyVirtualScreen = 79;
constexpr std::uint32_t kSmRemoteSession = 0x1000;

void get_cursor_pos(abi::GuestCall &call, process::Process &process) {
  const user::Point cursor = process.desktop().cursor();
  store32(call.memory(), call.arg(0), static_cast<std::uint32_t>(cursor.x));
  store32(call.memory(), call.arg(0) + 4, static_cast<std::uint32_t>(cursor.y));
  call.ret(1);
}

void set_cursor_pos(abi::GuestCall &call, process::Process &process) {
  process.desktop().move_cursor({static_cast<std::int32_t>(call.arg(0)), static_cast<std::int32_t>(call.arg(1))});
  call.ret(1);
}

void get_system_metrics(abi::GuestCall &call, process::Process &process) {
  const user::Desktop &desktop = process.desktop();
  std::int32_t value = 0;
  switch (call.arg(0)) {
  case kSmCxScreen:
  case kSmCxVirtualScreen:
    value = desktop.width();
    break;
  case kSmCyScreen:
  case kSmCyVirtualScreen:
    value = desktop.height();
    break;
  case kSmXVirtualScreen:
  case kSmYVirtualScreen:
  case kSmRemoteSession: // a local console session
    value = 0;           // the one monitor is the primary, at the origin
    break;
  case kSmMousePresent:
  case kSmCMonitors:
    value = 1;
    break;
  case kSmCMouseButtons:
    value = 3;
    break;
  default:
    throw std::runtime_error(std::format("GetSystemMetrics({}) is not modelled", call.arg(0)));
  }
  call.ret(static_cast<std::uint32_t>(value));
}

constexpr std::uint32_t kSpiGetWorkArea = 0x30;

// (action, uiParam, pvParam, fWinIni)
void system_parameters_info(abi::GuestCall &call, process::Process &process) {
  if (call.arg(0) != kSpiGetWorkArea) {
    throw std::runtime_error(std::format("SystemParametersInfo({:#x}) is not modelled", call.arg(0)));
  }
  // The guest desktop has no taskbar, so the work area is the whole screen.
  const user::Desktop &desktop = process.desktop();
  const std::uint32_t rect = call.arg(2);
  store32(call.memory(), rect, 0);
  store32(call.memory(), rect + 4, 0);
  store32(call.memory(), rect + 8, static_cast<std::uint32_t>(desktop.width()));
  store32(call.memory(), rect + 12, static_cast<std::uint32_t>(desktop.height()));
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "GetCursorPos"}, get_cursor_pos, 1},
    imports::Service{{"user32.dll", "SetCursorPos"}, set_cursor_pos, 2},
    imports::Service{{"user32.dll", "GetSystemMetrics"}, get_system_metrics, 1},
    imports::Service{{"user32.dll", "SystemParametersInfoA"}, system_parameters_info, 4},
    imports::Service{{"user32.dll", "SystemParametersInfoW"}, system_parameters_info, 4},
};

} // namespace

std::span<const imports::Service> user32_input() {
  return kServices;
}

} // namespace win32guest::services
