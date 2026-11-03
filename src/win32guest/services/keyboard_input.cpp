#include "win32guest/services/keyboard_input.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/window_messages.hpp"

#include <array>
#include <cstring>

namespace win32guest::services {
namespace {

constexpr std::uint8_t kVkControl = 0x11;
constexpr std::uint8_t kVkMenu = 0x12;
constexpr std::uint8_t kVkF10 = 0x79;
constexpr std::uint32_t kHcAction = 0;
constexpr std::uint32_t kLlkhfExtended = 0x01;
constexpr std::uint32_t kLlkhfAltDown = 0x20;
constexpr std::uint32_t kLlkhfUp = 0x80;

// What Windows makes of one key change: the key message for the focus window (the active window
// when none has focus), WM_SYSKEY* while Alt is held without Ctrl, for Alt and F10 themselves and
// when no window has the focus; and the key state after it.
struct KeyEvent {
  user::KeyStates after;
  std::uint32_t target;
  user::Message message;
  bool alt;
};

KeyEvent key_event(process::Process &process, const user::KeyChange &change) {
  KeyEvent event{.after = process.keyboard().async, .target = 0, .message = {}, .alt = false};
  const std::uint8_t virtual_key = change.key.virtual_key;
  const bool was_down = event.after.down(virtual_key);
  event.after.press(virtual_key, change.pressed);
  const user::Windows &windows = process.windows();
  const std::uint32_t focus = windows.role(user::WindowRole::Focus);
  event.target = focus != 0 ? focus : windows.role(user::WindowRole::Active);
  const std::uint8_t named = user::message_key(virtual_key);
  event.alt = event.after.down(kVkMenu) && !event.after.down(kVkControl);
  const bool system = event.alt || named == kVkMenu || named == kVkF10 || focus == 0;
  const std::uint32_t message =
      change.pressed ? (system ? kWmSysKeyDown : kWmKeyDown) : (system ? kWmSysKeyUp : kWmKeyUp);
  const std::uint32_t lparam = 1U | (std::uint32_t{change.key.scan.code} << 16) |
                               (change.key.scan.extended ? 1U << 24 : 0U) | (event.alt ? 1U << 29 : 0U) |
                               (was_down ? 1U << 30 : 0U) | (change.pressed ? 0U : 1U << 31);
  event.message = {.window = event.target, .message = message, .wparam = named, .lparam = lparam};
  return event;
}

void deliver(process::Process &process, const KeyEvent &event) {
  process.keyboard().async = event.after;
  if (const std::shared_ptr<user::Window> window = process.windows().get(event.target)) {
    post_message(process, window->thread(), event.message);
  }
}

// KBDLLHOOKSTRUCT: vkCode, scanCode, flags, time, dwExtraInfo.
std::array<std::uint8_t, 20> hook_struct(process::Process &process, const user::KeyChange &change, bool alt) {
  const std::array<std::uint32_t, 5> fields{
      change.key.virtual_key,
      change.key.scan.code,
      (change.key.scan.extended ? kLlkhfExtended : 0U) | (alt ? kLlkhfAltDown : 0U) | (change.pressed ? 0U : kLlkhfUp),
      static_cast<std::uint32_t>(process.clock().tick_count()),
      0,
  };
  std::array<std::uint8_t, 20> bytes{};
  std::memcpy(bytes.data(), fields.data(), bytes.size());
  return bytes;
}

} // namespace

void route_key(process::Process &process, const user::KeyChange &change) {
  if (const std::optional<std::uint32_t> first = process.keyboard_hooks().first()) {
    const auto hook = process.user_handles().get<user::KeyboardHook>(*first);
    process.message_queues().queue_hooked_key(hook->thread(), change);
    process.host_windows().wake();
    return;
  }
  deliver(process, key_event(process, change));
}

void run_keyboard_hooks(process::Process &process, std::uint32_t thread) {
  for (const user::KeyChange &change : process.message_queues().of(thread).take_hooked_keys()) {
    const std::optional<std::uint32_t> first = process.keyboard_hooks().first();
    const auto hook = first ? process.user_handles().get<user::KeyboardHook>(*first) : nullptr;
    if (!hook || hook->thread() != thread) {
      route_key(process, change);
      continue;
    }
    const KeyEvent event = key_event(process, change);
    process::GuestThread &guest = process.threads().running(thread);
    std::uint32_t eaten = 0;
    {
      const process::GuestThread::StackBlock block(guest, hook_struct(process, change, event.alt));
      eaten = guest.call(hook->procedure(), std::array{kHcAction, event.message.message, block.address()});
    }
    if (eaten == 0) {
      deliver(process, event);
    }
  }
}

} // namespace win32guest::services
