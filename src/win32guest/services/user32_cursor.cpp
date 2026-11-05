#include "win32guest/services/user32_cursor.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/window_messages.hpp"

#include <array>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kCursorInfoBytes = 20;
constexpr std::uint32_t kCursorShowing = 1; // CURSOR_SHOWING

// (POINT out)
void get_cursor_pos(abi::GuestCall &call, Process &process) {
  const user::Point cursor = process.desktop().cursor();
  store32(call.memory(), call.arg(0), static_cast<std::uint32_t>(cursor.x));
  store32(call.memory(), call.arg(0) + 4, static_cast<std::uint32_t>(cursor.y));
  call.ret(1);
}

// (x, y)
void set_cursor_pos(abi::GuestCall &call, Process &process) {
  process.desktop().move_cursor({static_cast<std::int32_t>(call.arg(0)), static_cast<std::int32_t>(call.arg(1))});
  call.ret(1);
}

// (RECT out)
void get_clip_cursor(abi::GuestCall &call, Process &process) {
  store_rect(call.memory(), call.arg(0), process.desktop().cursor_clip());
  call.ret(1);
}

// (RECT or null): null frees the cursor.
void clip_cursor(abi::GuestCall &call, Process &process) {
  user::Desktop &desktop = process.desktop();
  desktop.clip_cursor(call.arg(0) == 0 ? desktop.screen() : load_rect(call.memory(), call.arg(0)));
  call.ret(1);
}

// (show): the display count after the change.
void show_cursor(abi::GuestCall &call, Process &process) {
  call.ret(static_cast<std::uint32_t>(process.desktop().show_cursor(call.arg(0) != 0)));
}

// (cursor): the shape it replaces.
void set_cursor(abi::GuestCall &call, Process &process) {
  call.ret(process.desktop().set_cursor_shape(call.arg(0)));
}

// (CURSORINFO)
void get_cursor_info(abi::GuestCall &call, Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t info = call.arg(0);
  if (load32(memory, info) != kCursorInfoBytes) {
    call.ret(0);
    return;
  }
  const user::Desktop &desktop = process.desktop();
  store32(memory, info + 4, desktop.cursor_shown() ? kCursorShowing : 0);
  store32(memory, info + 8, desktop.cursor_shape());
  store32(memory, info + 12, static_cast<std::uint32_t>(desktop.cursor().x));
  store32(memory, info + 16, static_cast<std::uint32_t>(desktop.cursor().y));
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "GetCursorPos"}, get_cursor_pos, 1},
    imports::Service{{"user32.dll", "SetCursorPos"}, set_cursor_pos, 2},
    imports::Service{{"user32.dll", "GetClipCursor"}, get_clip_cursor, 1},
    imports::Service{{"user32.dll", "ClipCursor"}, clip_cursor, 1},
    imports::Service{{"user32.dll", "ShowCursor"}, show_cursor, 1},
    imports::Service{{"user32.dll", "SetCursor"}, set_cursor, 1},
    imports::Service{{"user32.dll", "GetCursorInfo"}, get_cursor_info, 1},
};

} // namespace

std::span<const imports::Service> user32_cursor() {
  return kServices;
}

} // namespace win32guest::services
