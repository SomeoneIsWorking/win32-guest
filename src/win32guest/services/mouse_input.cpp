#include "win32guest/services/mouse_input.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/window_messages.hpp"

#include <algorithm>
#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kClassDoubleClicks = 0x0008; // CS_DBLCLKS

// One button's virtual key, MK_ flag, button-down message and, for a side button, its XBUTTON
// number. The button-up message follows the down message, and the double-click follows that.
struct Button {
  std::uint8_t virtual_key;
  std::uint32_t held;
  std::uint32_t down;
  std::uint32_t side;
};

// By MouseChange::button.
constexpr std::array kButtons{
    Button{.virtual_key = 0x01, .held = 0x0001, .down = 0x0201, .side = 0},
    Button{.virtual_key = 0x02, .held = 0x0002, .down = 0x0204, .side = 0},
    Button{.virtual_key = 0x04, .held = 0x0010, .down = 0x0207, .side = 0},
    Button{.virtual_key = 0x05, .held = 0x0020, .down = 0x020b, .side = 1},
    Button{.virtual_key = 0x06, .held = 0x0040, .down = 0x020b, .side = 2},
};

constexpr std::uint32_t kWmMouseMove = 0x0200;
constexpr std::uint8_t kVkShift = 0x10;
constexpr std::uint8_t kVkControl = 0x11;
constexpr std::uint32_t kMkShift = 0x0004;
constexpr std::uint32_t kMkControl = 0x0008;

// The MK_ flags of the buttons and modifiers down in `keys`.
std::uint32_t held_flags(const user::KeyStates &keys) {
  std::uint32_t flags = (keys.down(kVkShift) ? kMkShift : 0U) | (keys.down(kVkControl) ? kMkControl : 0U);
  for (const Button &button : kButtons) {
    flags |= keys.down(button.virtual_key) ? button.held : 0U;
  }
  return flags;
}

// The window a mouse message about the host window `host` goes to: the capture's, else its own.
std::shared_ptr<user::Window> mouse_target(process::Process &process, std::uint32_t host, std::uint32_t &handle) {
  const user::Windows &windows = process.windows();
  const std::uint32_t capture = windows.role(user::WindowRole::Capture);
  handle = capture != 0 ? capture : windows.by_host(host);
  return windows.get(handle);
}

std::uint32_t client_point(const user::Window &window, user::Point cursor) {
  const user::Rect client = window.client_rect();
  return make_lparam(cursor.x - client.left, cursor.y - client.top);
}

} // namespace

void route_mouse_motion(process::Process &process, const user::MouseChange &change) {
  user::Desktop &desktop = process.desktop();
  const user::Point before = desktop.cursor();
  desktop.move_cursor({before.x + change.x, before.y + change.y});
  const user::Point cursor = desktop.cursor();
  std::uint32_t target = 0;
  const std::shared_ptr<user::Window> window = mouse_target(process, change.window, target);
  if (!window || (cursor.x == before.x && cursor.y == before.y)) {
    return;
  }
  post_message(process,
               window->thread(),
               {.window = target,
                .message = kWmMouseMove,
                .wparam = held_flags(process.keyboard().async),
                .lparam = client_point(*window, cursor)});
}

void route_mouse_button(process::Process &process, const user::MouseChange &change) {
  const Button &button = kButtons.at(change.button);
  user::KeyStates &keys = process.keyboard().async;
  keys.press(button.virtual_key, change.pressed);
  std::uint32_t target = 0;
  const std::shared_ptr<user::Window> window = mouse_target(process, change.window, target);
  if (!window) {
    return;
  }
  const user::Point cursor = process.desktop().cursor();
  std::uint32_t message = button.down + (change.pressed ? 0U : 1U);
  if (change.pressed && (window->window_class().style & kClassDoubleClicks) != 0 &&
      process.mouse_clicks().doubles({.window = target, .button = change.button, .at = cursor, .time = change.time})) {
    message = button.down + 2;
  }
  post_message(process,
               window->thread(),
               {.window = target,
                .message = message,
                .wparam = held_flags(keys) | (button.side << 16U),
                .lparam = client_point(*window, cursor)});
}

void synchronize_mouse_button(process::Process &process, const user::Message &message) {
  const auto *const button = std::ranges::find_if(kButtons, [&](const Button &candidate) {
    return message.message >= candidate.down && message.message <= candidate.down + 2 &&
           (candidate.side == 0 || candidate.side == message.wparam >> 16U);
  });
  if (button != kButtons.end()) {
    process.keyboard().synchronized.press(button->virtual_key, message.message != button->down + 1);
  }
}

} // namespace win32guest::services
