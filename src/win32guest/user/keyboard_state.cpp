#include "win32guest/user/keyboard_state.hpp"

namespace win32guest::user {
namespace {

constexpr std::uint8_t kVkShift = 0x10;
constexpr std::uint8_t kVkControl = 0x11;
constexpr std::uint8_t kVkMenu = 0x12;
constexpr std::uint8_t kVkLeftShift = 0xa0;
constexpr std::uint8_t kVkRightShift = 0xa1;
constexpr std::uint8_t kVkLeftControl = 0xa2;
constexpr std::uint8_t kVkRightControl = 0xa3;
constexpr std::uint8_t kVkLeftMenu = 0xa4;
constexpr std::uint8_t kVkRightMenu = 0xa5;

} // namespace

std::uint8_t message_key(std::uint8_t virtual_key) {
  switch (virtual_key) {
  case kVkLeftShift:
  case kVkRightShift:
    return kVkShift;
  case kVkLeftControl:
  case kVkRightControl:
    return kVkControl;
  case kVkLeftMenu:
  case kVkRightMenu:
    return kVkMenu;
  default:
    return virtual_key;
  }
}

std::uint8_t side_key(std::uint8_t message_key, ScanCode scan) {
  constexpr std::uint8_t kRightShiftScan = 0x36;
  switch (message_key) {
  case kVkShift:
    return scan.code == kRightShiftScan ? kVkRightShift : kVkLeftShift;
  case kVkControl:
    return scan.extended ? kVkRightControl : kVkLeftControl;
  case kVkMenu:
    return scan.extended ? kVkRightMenu : kVkLeftMenu;
  default:
    return message_key;
  }
}

void KeyStates::press(std::uint8_t virtual_key, bool down) {
  set(virtual_key, down);
  const std::uint8_t both = message_key(virtual_key);
  if (both == virtual_key) {
    return;
  }
  const std::uint8_t other = virtual_key ^ 1U; // the left and right keys differ in bit 0
  set(both, down || this->down(other));
}

void KeyStates::set(std::uint8_t virtual_key, bool down) {
  std::uint8_t &state = states_.at(virtual_key);
  if (down && (state & kDown) == 0) {
    state ^= kToggled;
  }
  state = static_cast<std::uint8_t>(down ? state | kDown : state & ~kDown);
}

} // namespace win32guest::user
