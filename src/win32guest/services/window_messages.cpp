#include "win32guest/services/window_messages.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/keyboard_input.hpp"
#include "win32guest/services/mouse_input.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

// A class argument below this is an atom.
constexpr std::uint32_t kAtomLimit = 0x10000;

void move_client(process::Process &process, std::uint32_t handle, user::Rect client) {
  const std::shared_ptr<user::Window> window = process.windows().get(handle);
  window->place(user::window_rect_of(client, window->style(), window->ex_style()));
}

} // namespace

user::Rect load_rect(const memory::AddressSpace &memory, std::uint32_t address) {
  const auto field = [&](std::uint32_t offset) {
    return static_cast<std::int32_t>(load32(memory, address + offset));
  };
  return {field(0), field(4), field(8), field(12)};
}

void store_rect(const memory::AddressSpace &memory, std::uint32_t address, user::Rect rect) {
  store32(memory, address, static_cast<std::uint32_t>(rect.left));
  store32(memory, address + 4, static_cast<std::uint32_t>(rect.top));
  store32(memory, address + 8, static_cast<std::uint32_t>(rect.right));
  store32(memory, address + 12, static_cast<std::uint32_t>(rect.bottom));
}

user::Point load_point(const memory::AddressSpace &memory, std::uint32_t address) {
  return {static_cast<std::int32_t>(load32(memory, address)), static_cast<std::int32_t>(load32(memory, address + 4))};
}

void store_point(const memory::AddressSpace &memory, std::uint32_t address, user::Point point) {
  store32(memory, address, static_cast<std::uint32_t>(point.x));
  store32(memory, address + 4, static_cast<std::uint32_t>(point.y));
}

std::uint32_t make_lparam(std::int32_t low, std::int32_t high) {
  return (static_cast<std::uint32_t>(low) & 0xffffU) | (static_cast<std::uint32_t>(high) << 16U);
}

user::ClassKey class_key(const memory::AddressSpace &memory, std::uint32_t address) {
  if (address < kAtomLimit) {
    return static_cast<std::uint16_t>(address);
  }
  const std::optional<std::u16string> name = memory.read_wide_string(address);
  if (!name) {
    throw std::runtime_error(std::format("class name at {:#010x} is unmapped", address));
  }
  return utf8_from_wide(*name);
}

user::Message stamped(process::Process &process, user::Message message) {
  message.time = static_cast<std::uint32_t>(process.clock().tick_count());
  message.point = process.desktop().cursor();
  return message;
}

void post_message(process::Process &process, std::uint32_t thread, const user::Message &message) {
  process.message_queues().post(thread, stamped(process, message));
  process.host_windows().wake();
}

std::uint32_t send_message(process::Process &process, std::uint32_t thread, const user::Message &message) {
  const std::shared_ptr<user::Window> window = process.windows().get(message.window);
  if (!window) {
    return 0;
  }
  if (window->thread() != thread) {
    throw std::runtime_error(std::format("message {:#x} sent to window {:#x} of thread {:#x} from thread {:#x}",
                                         message.message,
                                         message.window,
                                         window->thread(),
                                         thread));
  }
  const std::array args{message.window, message.message, message.wparam, message.lparam};
  return process.threads().running(thread).call(window->procedure(), args);
}

bool destroy_window(process::Process &process, std::uint32_t thread, std::uint32_t window) {
  if (!process.windows().get(window)) {
    return false;
  }
  static_cast<void>(send_message(process, thread, {.window = window, .message = kWmDestroy}));
  static_cast<void>(send_message(process, thread, {.window = window, .message = kWmNcDestroy}));
  return process.windows().remove(window);
}

user::ScanCode scan_code_of(std::uint32_t lparam) {
  return {.code = static_cast<std::uint8_t>((lparam >> 16U) & 0xffU), .extended = (lparam & (1U << 24U)) != 0};
}

void deliver_host_events(process::Process &process, std::uint32_t thread) {
  const user::HostInput input = process.host_windows().take_events([&process](const SDL_Event &event) {
    return process.filter_host_event(event);
  });
  for (const user::HostEvent &event : input.windows) {
    const std::uint32_t handle = process.windows().by_host(event.window);
    const std::shared_ptr<user::Window> window = process.windows().get(handle);
    if (!window || window->thread() != thread) {
      continue;
    }
    const user::Rect client = window->client_rect();
    switch (event.kind) {
    case user::HostEvent::Kind::CloseRequested:
      static_cast<void>(
          send_message(process, thread, {.window = handle, .message = kWmSysCommand, .wparam = kScClose}));
      break;
    case user::HostEvent::Kind::FocusGained:
      activate(process, thread, handle);
      break;
    case user::HostEvent::Kind::FocusLost:
      if (process.windows().role(user::WindowRole::Active) == handle) {
        activate(process, thread, 0);
      }
      break;
    case user::HostEvent::Kind::Moved:
      if (event.value.x == client.left && event.value.y == client.top) {
        break;
      }
      move_client(process,
                  handle,
                  {event.value.x, event.value.y, event.value.x + client.width(), event.value.y + client.height()});
      static_cast<void>(
          send_message(process,
                       thread,
                       {.window = handle, .message = kWmMove, .lparam = make_lparam(event.value.x, event.value.y)}));
      break;
    case user::HostEvent::Kind::Resized:
      if (event.value.x == client.width() && event.value.y == client.height()) {
        break;
      }
      move_client(process, handle, {client.left, client.top, client.left + event.value.x, client.top + event.value.y});
      static_cast<void>(send_message(process,
                                     thread,
                                     {.window = handle,
                                      .message = kWmSize,
                                      .wparam = kSizeRestored,
                                      .lparam = make_lparam(event.value.x, event.value.y)}));
      break;
    case user::HostEvent::Kind::Minimized:
    case user::HostEvent::Kind::Restored:
      break;
    }
  }
  for (const user::KeyChange &change : input.keys) {
    route_key(process, change);
  }
  const auto time = static_cast<std::uint32_t>(process.clock().tick_count());
  for (user::MouseChange change : input.mouse) {
    change.time = time;
    process.raw_mouse().publish(change);
    if (change.kind == user::MouseChange::Kind::Button) {
      route_mouse_button(process, change);
    } else if (change.kind == user::MouseChange::Kind::Motion) {
      route_mouse_motion(process, change);
    }
  }
  for (const user::PadChange &change : input.pads) {
    process.gamepads().apply(change);
  }
}

void activate(process::Process &process, std::uint32_t thread, std::uint32_t handle) {
  user::Windows &windows = process.windows();
  const std::uint32_t previous = windows.role(user::WindowRole::Active);
  if (previous == handle) {
    return;
  }
  if (previous != 0) {
    static_cast<void>(send_message(process, thread, {.window = previous, .message = kWmNcActivate, .wparam = 0}));
    static_cast<void>(send_message(
        process, thread, {.window = previous, .message = kWmActivate, .wparam = kWaInactive, .lparam = handle}));
    if (handle == 0) {
      static_cast<void>(send_message(process, thread, {.window = previous, .message = kWmActivateApp, .wparam = 0}));
    }
    if (windows.role(user::WindowRole::Focus) == previous) {
      windows.assign(user::WindowRole::Focus, 0);
      static_cast<void>(send_message(process, thread, {.window = previous, .message = kWmKillFocus, .wparam = handle}));
    }
  }
  windows.assign(user::WindowRole::Active, handle);
  windows.assign(user::WindowRole::Foreground, handle);
  if (handle == 0) {
    return;
  }
  if (previous == 0) {
    static_cast<void>(send_message(process, thread, {.window = handle, .message = kWmActivateApp, .wparam = 1}));
  }
  static_cast<void>(send_message(process, thread, {.window = handle, .message = kWmNcActivate, .wparam = 1}));
  static_cast<void>(send_message(
      process, thread, {.window = handle, .message = kWmActivate, .wparam = kWaActive, .lparam = previous}));
}

void set_focus(process::Process &process, std::uint32_t thread, std::uint32_t handle) {
  user::Windows &windows = process.windows();
  const std::uint32_t previous = windows.assign(user::WindowRole::Focus, handle);
  if (previous == handle) {
    return;
  }
  if (previous != 0) {
    static_cast<void>(send_message(process, thread, {.window = previous, .message = kWmKillFocus, .wparam = handle}));
  }
  if (handle != 0) {
    static_cast<void>(send_message(process, thread, {.window = handle, .message = kWmSetFocus, .wparam = previous}));
  }
}

} // namespace win32guest::services
