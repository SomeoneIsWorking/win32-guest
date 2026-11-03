#pragma once

#include "win32guest/user/host_keys.hpp"

#include <array>
#include <cstdint>

namespace win32guest::user {

// VK_SHIFT, VK_CONTROL and VK_MENU: the one key a message names for either side's modifier.
std::uint8_t message_key(std::uint8_t virtual_key);
// The side's key a message's two-sided modifier came from, by its scan code; other keys as they are.
std::uint8_t side_key(std::uint8_t message_key, ScanCode scan);

// One view of the 256 virtual keys' state bytes: 0x80 while down, 0x01 toggled by each press.
// A side's modifier also moves its two-sided key.
class KeyStates {
public:
  void press(std::uint8_t virtual_key, bool down);
  [[nodiscard]] bool down(std::uint8_t virtual_key) const {
    return (states_.at(virtual_key) & kDown) != 0;
  }
  [[nodiscard]] bool toggled(std::uint8_t virtual_key) const {
    return (states_.at(virtual_key) & kToggled) != 0;
  }

private:
  static constexpr std::uint8_t kDown = 0x80;
  static constexpr std::uint8_t kToggled = 0x01;

  void set(std::uint8_t virtual_key, bool down);

  std::array<std::uint8_t, 256> states_{};
};

// The keyboard the guest sees: the asynchronous state of the keys as the host reports them, and
// the state as of the key messages the guest has taken (GetKeyState's). Every guest thread shares
// the one message-synchronized state, as the threads of one process attached to one input queue.
struct Keyboard {
  KeyStates async;
  KeyStates synchronized;
};

} // namespace win32guest::user
