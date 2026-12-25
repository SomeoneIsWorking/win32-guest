#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>

struct SDL_Gamepad;

namespace win32guest::user {

// XINPUT_STATE's fields.
struct PadState {
  std::uint32_t packet;
  std::uint16_t buttons;
  std::uint8_t left_trigger;
  std::uint8_t right_trigger;
  std::int16_t left_x;
  std::int16_t left_y;
  std::int16_t right_x;
  std::int16_t right_y;
};

// What the host reported about one gamepad; `control` is its SDL button or axis.
struct PadChange {
  enum class Kind : std::uint8_t { Added, Removed, Button, Axis };
  Kind kind;
  std::uint32_t device;
  std::uint8_t control;
  std::int16_t value; // pressed, or the axis's position
};

// XINPUT_VIBRATION's motor speeds.
struct PadVibration {
  std::uint16_t left;
  std::uint16_t right;
};

struct GamepadDeleter {
  void operator()(SDL_Gamepad *pad) const;
};

// The host's gamepads in XInput's four slots, in the order they arrived. Used from the main thread.
class Gamepads {
public:
  void apply(const PadChange &change);
  // Empty when no gamepad sits in `slot`.
  [[nodiscard]] std::optional<PadState> state(std::uint32_t slot) const;
  // False when no gamepad sits in `slot`.
  bool vibrate(std::uint32_t slot, PadVibration vibration);
  // The host's number of the gamepad in `slot`, PadChange::device; empty when none sits there.
  [[nodiscard]] std::optional<std::uint32_t> device(std::uint32_t slot) const;
  // Gives the gamepad in `from` to another XInput user, what it holds pressed included: the guest sees it leave one
  // slot and arrive in the other. False when `from` has none or `to` is taken.
  bool move(std::uint32_t from, std::uint32_t to);

private:
  struct Slot {
    std::unique_ptr<SDL_Gamepad, GamepadDeleter> pad;
    std::uint32_t device = 0;
    PadState state{};
  };

  void add(std::uint32_t device);
  [[nodiscard]] Slot *holding(std::uint32_t device);

  std::array<Slot, 4> slots_;
};

} // namespace win32guest::user
