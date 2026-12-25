#include "win32guest/user/gamepads.hpp"

#include <SDL3/SDL.h>

#include <lucent/log.h>

#include <algorithm>
#include <utility>

namespace win32guest::user {
namespace {

constexpr std::uint32_t kRumbleMilliseconds = 0xffff; // SDL's longest; XInput's lasts until changed
constexpr int kTriggerShift = 7;                      // SDL's 0 to 32767 to XInput's 0 to 255

std::uint16_t xinput_button(std::uint8_t button) {
  switch (button) {
  case SDL_GAMEPAD_BUTTON_DPAD_UP:
    return 0x0001;
  case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
    return 0x0002;
  case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
    return 0x0004;
  case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
    return 0x0008;
  case SDL_GAMEPAD_BUTTON_START:
    return 0x0010;
  case SDL_GAMEPAD_BUTTON_BACK:
    return 0x0020;
  case SDL_GAMEPAD_BUTTON_LEFT_STICK:
    return 0x0040;
  case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
    return 0x0080;
  case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
    return 0x0100;
  case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
    return 0x0200;
  case SDL_GAMEPAD_BUTTON_SOUTH:
    return 0x1000;
  case SDL_GAMEPAD_BUTTON_EAST:
    return 0x2000;
  case SDL_GAMEPAD_BUTTON_WEST:
    return 0x4000;
  case SDL_GAMEPAD_BUTTON_NORTH:
    return 0x8000;
  default:
    return 0;
  }
}

// SDL's stick Y grows downward, XInput's upward.
std::int16_t upward(std::int16_t value) {
  return static_cast<std::int16_t>(-1 - value);
}

void set_axis(PadState &state, const PadChange &change) {
  const std::int16_t value = change.value;
  switch (change.control) {
  case SDL_GAMEPAD_AXIS_LEFTX:
    state.left_x = value;
    break;
  case SDL_GAMEPAD_AXIS_LEFTY:
    state.left_y = upward(value);
    break;
  case SDL_GAMEPAD_AXIS_RIGHTX:
    state.right_x = value;
    break;
  case SDL_GAMEPAD_AXIS_RIGHTY:
    state.right_y = upward(value);
    break;
  case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
    state.left_trigger = static_cast<std::uint8_t>(value >> kTriggerShift);
    break;
  case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
    state.right_trigger = static_cast<std::uint8_t>(value >> kTriggerShift);
    break;
  default:
    break;
  }
}

} // namespace

void GamepadDeleter::operator()(SDL_Gamepad *pad) const {
  SDL_CloseGamepad(pad);
}

void Gamepads::add(std::uint32_t device) {
  const auto free = std::ranges::find_if(slots_, [](const Slot &slot) {
    return slot.pad == nullptr;
  });
  if (free == slots_.end()) {
    lucent::warn("user", "no XInput slot is free for gamepad {}", device);
    return;
  }
  SDL_Gamepad *const pad = SDL_OpenGamepad(device);
  if (pad == nullptr) {
    lucent::warn("user", "gamepad {} did not open: {}", device, SDL_GetError());
    return;
  }
  free->pad.reset(pad);
  free->device = device;
  free->state = {};
  lucent::info("user", "gamepad {} is XInput user {}", SDL_GetGamepadName(pad), free - slots_.begin());
}

Gamepads::Slot *Gamepads::holding(std::uint32_t device) {
  const auto found = std::ranges::find_if(slots_, [device](const Slot &slot) {
    return slot.pad != nullptr && slot.device == device;
  });
  return found == slots_.end() ? nullptr : &*found;
}

void Gamepads::apply(const PadChange &change) {
  if (change.kind == PadChange::Kind::Added) {
    add(change.device);
    return;
  }
  Slot *const slot = holding(change.device);
  if (slot == nullptr) {
    return;
  }
  switch (change.kind) {
  case PadChange::Kind::Removed:
    slot->pad.reset();
    return;
  case PadChange::Kind::Button: {
    const std::uint16_t mask = xinput_button(change.control);
    slot->state.buttons = change.value != 0 ? slot->state.buttons | mask : slot->state.buttons & ~mask;
    break;
  }
  default:
    set_axis(slot->state, change);
    break;
  }
  ++slot->state.packet;
}

std::optional<PadState> Gamepads::state(std::uint32_t slot) const {
  if (slot >= slots_.size() || slots_.at(slot).pad == nullptr) {
    return std::nullopt;
  }
  return slots_.at(slot).state;
}

std::optional<std::uint32_t> Gamepads::device(std::uint32_t slot) const {
  if (slot >= slots_.size() || slots_.at(slot).pad == nullptr) {
    return std::nullopt;
  }
  return slots_.at(slot).device;
}

bool Gamepads::move(std::uint32_t from, std::uint32_t to) {
  if (!device(from) || to >= slots_.size() || device(to)) {
    return false;
  }
  slots_.at(to) = std::exchange(slots_.at(from), {});
  ++slots_.at(to).state.packet;
  lucent::info(
      "user", "gamepad {} goes from XInput user {} to {}", SDL_GetGamepadName(slots_.at(to).pad.get()), from, to);
  return true;
}

bool Gamepads::vibrate(std::uint32_t slot, PadVibration vibration) {
  if (slot >= slots_.size() || slots_.at(slot).pad == nullptr) {
    return false;
  }
  SDL_RumbleGamepad(slots_.at(slot).pad.get(), vibration.left, vibration.right, kRumbleMilliseconds);
  return true;
}

} // namespace win32guest::user
