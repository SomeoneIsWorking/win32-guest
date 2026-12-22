#include "win32guest/services/user32_messages.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/keyboard_input.hpp"
#include "win32guest/services/mouse_input.hpp"
#include "win32guest/services/window_messages.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kPmRemove = 0x0001;
constexpr std::uint32_t kHwndBroadcast = 0xffff;
constexpr std::uint8_t kVkShift = 0x10;
constexpr std::uint8_t kVkControl = 0x11;
constexpr std::uint8_t kVkCapital = 0x14;
constexpr std::uint8_t kVkRightMenu = 0xa5;
constexpr std::uint32_t kMaActivate = 1;

void store_message(const memory::AddressSpace &memory, std::uint32_t address, const user::Message &message) {
  const std::array<std::uint32_t, 5> fields{
      message.window, message.message, message.wparam, message.lparam, message.time};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    store32(memory, address + static_cast<std::uint32_t>(i) * 4, fields.at(i));
  }
  store_point(memory, address + 20, message.point);
}

user::Message load_message(const memory::AddressSpace &memory, std::uint32_t address) {
  return {
      .window = load32(memory, address),
      .message = load32(memory, address + 4),
      .wparam = load32(memory, address + 8),
      .lparam = load32(memory, address + 12),
      .time = load32(memory, address + 16),
      .point = load_point(memory, address + 20),
  };
}

bool is_key_message(std::uint32_t message) {
  return message == kWmKeyDown || message == kWmKeyUp || message == kWmSysKeyDown || message == kWmSysKeyUp;
}

// The calling thread's next message the filter passes, after the host events are delivered and
// its keyboard hooks have run. A key or mouse button message taken off the queue moves the message-synchronized key
// state.
std::optional<user::Message>
next_message(Process &process, std::uint32_t thread, const user::MessageFilter &filter, bool remove) {
  if (thread == process.threads().main().id()) {
    deliver_host_events(process, thread);
  }
  run_keyboard_hooks(process, thread);
  std::optional<user::Message> message = process.message_queues().of(thread).take(filter, remove);
  if (message && remove && is_key_message(message->message)) {
    const user::ScanCode scan = scan_code_of(message->lparam);
    const bool down = message->message == kWmKeyDown || message->message == kWmSysKeyDown;
    process.keyboard().synchronized.press(user::side_key(static_cast<std::uint8_t>(message->wparam), scan), down);
  }
  if (message && remove) {
    synchronize_mouse_button(process, *message);
  }
  return message;
}

// Until a message may have arrived for `thread`, with the guest lock released.
void wait_for_message(Process &process, std::uint32_t thread) {
  if (thread == process.threads().main().id() && process.host_windows().started()) {
    const process::GuestLock::Released released(process.guest_lock());
    process.host_windows().wait();
    return;
  }
  process.message_queues().wait(process.guest_lock());
}

user::MessageFilter filter_args(const abi::GuestCall &call) {
  return {.window = call.arg(1), .first = call.arg(2), .last = call.arg(3)};
}

// (msg, window, first, last, remove)
void peek_message_w(abi::GuestCall &call, Process &process) {
  const std::optional<user::Message> message =
      next_message(process, call.thread_id(), filter_args(call), (call.arg(4) & kPmRemove) != 0);
  if (!message) {
    call.ret(0);
    return;
  }
  store_message(call.memory(), call.arg(0), *message);
  call.ret(1);
}

// (msg, window, first, last): 0 for WM_QUIT.
void get_message_w(abi::GuestCall &call, Process &process) {
  const std::uint32_t thread = call.thread_id();
  for (;;) {
    if (const auto message = next_message(process, thread, filter_args(call), true)) {
      store_message(call.memory(), call.arg(0), *message);
      call.ret(message->message == user::kWmQuit ? 0 : 1);
      return;
    }
    if (process.exit_requested()) {
      call.ret(0);
      return;
    }
    wait_for_message(process, thread);
  }
}

// (msg): a key-down's character, as the host keyboard layout types it under the synchronized
// modifier state, posted as WM_CHAR or WM_SYSCHAR. Nonzero for every key message.
void translate_message(abi::GuestCall &call, Process &process) {
  const user::Message message = load_message(call.memory(), call.arg(0));
  if (!is_key_message(message.message)) {
    call.ret(0);
    return;
  }
  const std::shared_ptr<user::Window> window = process.windows().get(message.window);
  if (window && (message.message == kWmKeyDown || message.message == kWmSysKeyDown)) {
    const user::KeyStates &keys = process.keyboard().synchronized;
    const user::ScanCode scan = scan_code_of(message.lparam);
    const std::optional<char16_t> character = user::key_character(scan,
                                                                  {.shift = keys.down(kVkShift),
                                                                   .caps_lock = keys.toggled(kVkCapital),
                                                                   .control = keys.down(kVkControl),
                                                                   .alt_graph = keys.down(kVkRightMenu)});
    if (character) {
      post_message(process,
                   window->thread(),
                   {.window = message.window,
                    .message = message.message == kWmKeyDown ? kWmChar : kWmSysChar,
                    .wparam = *character,
                    .lparam = message.lparam});
    }
  }
  call.ret(1);
}

// (msg): the window procedure's result.
void dispatch_message_w(abi::GuestCall &call, Process &process) {
  const user::Message message = load_message(call.memory(), call.arg(0));
  call.ret(message.window == 0 ? 0 : send_message(process, call.thread_id(), message));
}

// (window, message, wparam, lparam): window 0 posts to the calling thread.
void post_message_w(abi::GuestCall &call, Process &process) {
  const user::Message message{
      .window = call.arg(0), .message = call.arg(1), .wparam = call.arg(2), .lparam = call.arg(3)};
  if (message.window == kHwndBroadcast) {
    throw std::runtime_error(std::format("PostMessage({:#x}) to every window is not modelled", message.message));
  }
  if (message.window == 0) {
    post_message(process, call.thread_id(), message);
    call.ret(1);
    return;
  }
  const std::shared_ptr<user::Window> window = process.windows().get(message.window);
  if (!window) {
    call.set_last_error(kErrorInvalidWindowHandle);
    call.ret(0);
    return;
  }
  post_message(process, window->thread(), message);
  call.ret(1);
}

// (thread, message, wparam, lparam)
void post_thread_message_w(abi::GuestCall &call, Process &process) {
  if (!process.threads().object(call.arg(0))) {
    call.set_last_error(kErrorInvalidThreadId);
    call.ret(0);
    return;
  }
  post_message(process, call.arg(0), {.message = call.arg(1), .wparam = call.arg(2), .lparam = call.arg(3)});
  call.ret(1);
}

// (exit code)
void post_quit_message(abi::GuestCall &call, Process &process) {
  process.message_queues().post_quit(call.thread_id(), call.arg(0));
  process.host_windows().wake();
  call.ret(0);
}

// (window, message, wparam, lparam): what Windows does for a message the procedure passes on.
void def_window_proc_w(abi::GuestCall &call, Process &process) {
  const std::uint32_t handle = call.arg(0);
  const std::uint32_t thread = call.thread_id();
  const std::shared_ptr<user::Window> window = process.windows().get(handle);
  if (!window) {
    call.ret(0);
    return;
  }
  switch (call.arg(1)) {
  case kWmNcCreate:
  case kWmNcActivate:
  case kWmEraseBackground:
    call.ret(1);
    return;
  case kWmClose:
    static_cast<void>(destroy_window(process, thread, handle));
    break;
  case kWmSysCommand:
    if ((call.arg(2) & 0xfff0U) == kScClose) {
      static_cast<void>(send_message(process, thread, {.window = handle, .message = kWmClose}));
    }
    break;
  case kWmActivate:
    if ((call.arg(2) & 0xffffU) != kWaInactive) {
      set_focus(process, thread, handle);
    }
    break;
  case kWmMouseActivate:
    call.ret(kMaActivate);
    return;
  case kWmSetText:
    window->set_text(call.arg(3) == 0 ? std::string{} : utf8_from_wide(call.wide_string_arg(3)));
    if (window->host() != nullptr) {
      user::HostWindows::retitle(window->host(), window->text());
    }
    call.ret(1);
    return;
  case kWmGetTextLength:
    call.ret(static_cast<std::uint32_t>(wide(window->text()).size()));
    return;
  case kWmGetText:
    call.ret(copy_wide(call.memory(), {call.arg(3), call.arg(2)}, wide(window->text())).length);
    return;
  default:
    break;
  }
  call.ret(0);
}

// (procedure, window, message, wparam, lparam)
void call_window_proc_w(abi::GuestCall &call, Process &process) {
  const std::array args{call.arg(1), call.arg(2), call.arg(3), call.arg(4)};
  const std::uint32_t procedure = call.arg(0);
  call.ret(process.threads().running(call.thread_id()).call(procedure, args));
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "PeekMessageW"}, peek_message_w, 5},
    imports::Service{{"user32.dll", "GetMessageW"}, get_message_w, 4},
    imports::Service{{"user32.dll", "TranslateMessage"}, translate_message, 1},
    imports::Service{{"user32.dll", "DispatchMessageW"}, dispatch_message_w, 1},
    imports::Service{{"user32.dll", "PostMessageW"}, post_message_w, 4},
    imports::Service{{"user32.dll", "PostThreadMessageW"}, post_thread_message_w, 4},
    imports::Service{{"user32.dll", "PostQuitMessage"}, post_quit_message, 1},
    imports::Service{{"user32.dll", "DefWindowProcW"}, def_window_proc_w, 4},
    imports::Service{{"user32.dll", "CallWindowProcW"}, call_window_proc_w, 5},
};

} // namespace

std::span<const imports::Service> user32_messages() {
  return kServices;
}

} // namespace win32guest::services
