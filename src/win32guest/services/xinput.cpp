#include "win32guest/services/xinput.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <optional>

namespace win32guest::services {
namespace {

using process::Process;

std::uint32_t pair16(std::int16_t low, std::int16_t high) {
  return static_cast<std::uint16_t>(low) | (std::uint32_t{static_cast<std::uint16_t>(high)} << 16);
}

// (user, XINPUT_STATE)
void xinput_get_state(abi::GuestCall &call, Process &process) {
  const std::optional<user::PadState> state = process.gamepads().state(call.arg(0));
  if (!state) {
    call.ret(kErrorDeviceNotConnected);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t out = call.arg(1);
  store32(memory, out, state->packet);
  store32(memory,
          out + 4,
          state->buttons | (std::uint32_t{state->left_trigger} << 16) | (std::uint32_t{state->right_trigger} << 24));
  store32(memory, out + 8, pair16(state->left_x, state->left_y));
  store32(memory, out + 12, pair16(state->right_x, state->right_y));
  call.ret(kErrorSuccess);
}

// (user, XINPUT_VIBRATION)
void xinput_set_state(abi::GuestCall &call, Process &process) {
  const std::uint32_t speeds = load32(call.memory(), call.arg(1));
  const user::PadVibration vibration{.left = static_cast<std::uint16_t>(speeds),
                                     .right = static_cast<std::uint16_t>(speeds >> 16)};
  call.ret(process.gamepads().vibrate(call.arg(0), vibration) ? kErrorSuccess : kErrorDeviceNotConnected);
}

constexpr std::array kServices{
    imports::Service{{"xinput1_3.dll", "#2"}, xinput_get_state, 2},
    imports::Service{{"xinput1_3.dll", "#3"}, xinput_set_state, 2},
};

} // namespace

std::span<const imports::Service> xinput() {
  return kServices;
}

} // namespace win32guest::services
