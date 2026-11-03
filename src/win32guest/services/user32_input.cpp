#include "win32guest/services/user32_input.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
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

// GetKeyState and GetAsyncKeyState's SHORT: the high bit while down, bit 0 while toggled.
std::uint32_t key_state(const user::KeyStates &keys, std::uint32_t virtual_key, bool toggle) {
  if (virtual_key > 0xff) {
    return 0;
  }
  const auto key = static_cast<std::uint8_t>(virtual_key);
  const std::uint32_t down = keys.down(key) ? 0xffff8000U : 0U;
  return down | (toggle && keys.toggled(key) ? 1U : 0U);
}

// (virtual key): the state as of the key messages the guest has taken.
void get_key_state(abi::GuestCall &call, process::Process &process) {
  call.ret(key_state(process.keyboard().synchronized, call.arg(0), true));
}

// (virtual key): the state the host reports now.
void get_async_key_state(abi::GuestCall &call, process::Process &process) {
  call.ret(key_state(process.keyboard().async, call.arg(0), false));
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

// An accessibility feature's SPI_GET and SPI_SET actions and its structure's size.
struct AccessAction {
  std::uint32_t get;
  user::AccessKeys keys;
  std::uint32_t bytes;
};
constexpr std::array kAccessActions{
    AccessAction{0x32, user::AccessKeys::Filter, 24},
    AccessAction{0x34, user::AccessKeys::Toggle, 8},
    AccessAction{0x3a, user::AccessKeys::Sticky, 8},
};

// STICKYKEYS, TOGGLEKEYS or FILTERKEYS at pvParam, read or written; false for another action.
bool access_keys(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t action = call.arg(0);
  const auto found = std::ranges::find_if(kAccessActions, [&](const AccessAction &entry) {
    return action == entry.get || action == entry.get + 1;
  });
  if (found == kAccessActions.end()) {
    return false;
  }
  const std::uint32_t structure = call.arg(2);
  if (structure == 0 || load32(call.memory(), structure) != found->bytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return true;
  }
  const std::uint32_t words = found->bytes / 4 - 1;
  if (action == found->get) {
    const user::AccessSettings &settings = process.desktop().access_keys(found->keys);
    for (std::uint32_t i = 0; i < words; ++i) {
      store32(call.memory(), structure + 4 + i * 4, settings.at(i));
    }
  } else {
    user::AccessSettings settings{};
    for (std::uint32_t i = 0; i < words; ++i) {
      settings.at(i) = load32(call.memory(), structure + 4 + i * 4);
    }
    process.desktop().set_access_keys(found->keys, settings);
  }
  call.ret(1);
  return true;
}

// (action, uiParam, pvParam, fWinIni)
void system_parameters_info(abi::GuestCall &call, process::Process &process) {
  if (access_keys(call, process)) {
    return;
  }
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
    imports::Service{{"user32.dll", "GetKeyState"}, get_key_state, 1},
    imports::Service{{"user32.dll", "GetAsyncKeyState"}, get_async_key_state, 1},
    imports::Service{{"user32.dll", "GetSystemMetrics"}, get_system_metrics, 1},
    imports::Service{{"user32.dll", "SystemParametersInfoA"}, system_parameters_info, 4},
    imports::Service{{"user32.dll", "SystemParametersInfoW"}, system_parameters_info, 4},
};

} // namespace

std::span<const imports::Service> user32_input() {
  return kServices;
}

} // namespace win32guest::services
