#include "win32guest/services/user32_windows.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/window_messages.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

using process::GuestThread;
using process::Process;

constexpr std::uint32_t kCwUseDefault = 0x80000000;

// ShowWindow commands.
constexpr std::uint32_t kSwHide = 0;
constexpr std::uint32_t kSwShowMinimized = 2;
constexpr std::uint32_t kSwShowNoActivate = 4;
constexpr std::uint32_t kSwMinimize = 6;
constexpr std::uint32_t kSwShowMinNoActive = 7;
constexpr std::uint32_t kSwShowNa = 8;
constexpr std::uint32_t kSwForceMinimize = 11;
constexpr std::uint32_t kSwShowNormal = 1;
constexpr std::uint32_t kSwRestore = 9;
constexpr std::uint32_t kSwShowDefault = 10;

// SetWindowPos flags.
constexpr std::uint32_t kSwpNoSize = 0x0001;
constexpr std::uint32_t kSwpNoMove = 0x0002;
constexpr std::uint32_t kSwpNoActivate = 0x0010;
constexpr std::uint32_t kSwpShowWindow = 0x0040;
constexpr std::uint32_t kSwpHideWindow = 0x0080;

template <std::size_t N> std::array<std::uint8_t, N * 4> bytes_of(const std::array<std::uint32_t, N> &fields) {
  std::array<std::uint8_t, N * 4> bytes{};
  std::memcpy(bytes.data(), fields.data(), bytes.size());
  return bytes;
}

// The window an HWND argument names; null, with ERROR_INVALID_WINDOW_HANDLE set, when none.
std::shared_ptr<user::Window> window_arg(abi::GuestCall &call, Process &process, unsigned index) {
  std::shared_ptr<user::Window> window = process.windows().get(call.arg(index));
  if (!window) {
    call.set_last_error(kErrorInvalidWindowHandle);
  }
  return window;
}

// The host window follows the guest window: its client size, and shown while visible and not
// minimized.
void sync_host(Process &process, const user::Window &window) {
  if (window.host() == nullptr) {
    return;
  }
  const user::Rect client = window.client_rect();
  process.host_windows().resize(window.host(), {client.width(), client.height()});
  process.host_windows().show(window.host(), window.visible() && !window.iconic());
}

void send_geometry(Process &process, std::uint32_t thread, std::uint32_t handle, const user::Window &window) {
  const user::Rect client = window.client_rect();
  static_cast<void>(send_message(process,
                                 thread,
                                 {.window = handle,
                                  .message = kWmSize,
                                  .wparam = window.iconic() ? kSizeMinimized : kSizeRestored,
                                  .lparam = window.iconic() ? 0 : make_lparam(client.width(), client.height())}));
  static_cast<void>(send_message(
      process, thread, {.window = handle, .message = kWmMove, .lparam = make_lparam(client.left, client.top)}));
}

// The window rectangle CreateWindowEx asks for, CW_USEDEFAULT resolved against the screen.
user::Rect requested_rect(const abi::GuestCall &call, const user::Desktop &desktop) {
  auto x = static_cast<std::int32_t>(call.arg(4));
  auto y = static_cast<std::int32_t>(call.arg(5));
  auto width = static_cast<std::int32_t>(call.arg(6));
  auto height = static_cast<std::int32_t>(call.arg(7));
  if (call.arg(4) == kCwUseDefault) {
    x = 0;
    y = 0;
  }
  if (call.arg(6) == kCwUseDefault) {
    width = desktop.width() * 3 / 4;
    height = desktop.height() * 3 / 4;
  }
  return {x, y, x + width, y + height};
}

// MINMAXINFO for a window on the one monitor: maximized over the whole screen.
std::array<std::uint32_t, 10> min_max_info(const user::Desktop &desktop, const user::Window &window) {
  const user::Rect screen =
      user::window_rect_of({0, 0, desktop.width(), desktop.height()}, window.style(), window.ex_style());
  const auto value = [](std::int32_t number) {
    return static_cast<std::uint32_t>(number);
  };
  return {0,
          0,
          value(screen.width()),
          value(screen.height()),
          value(screen.left),
          value(screen.top),
          0,
          0,
          value(screen.width()),
          value(screen.height())};
}

// (ex style, class, name, style, x, y, width, height, parent, menu, instance, param)
void create_window_ex_w(abi::GuestCall &call, Process &process) {
  const std::uint32_t thread = call.thread_id();
  const std::shared_ptr<const user::WindowClass> window_class =
      process.window_classes().find(class_key(call.memory(), call.arg(1)));
  if (!window_class) {
    call.set_last_error(kErrorCannotFindWndClass);
    call.ret(0);
    return;
  }
  const std::uint32_t style = call.arg(3);
  if (thread != process.threads().main().id()) {
    throw std::runtime_error("a window made off the main thread, which owns the host windows, is not modelled");
  }
  if ((style & user::kWsChild) != 0) {
    throw std::runtime_error(std::format("child window of class \"{}\" is not modelled", window_class->name));
  }
  const std::string text = call.arg(2) == 0 ? std::string{} : utf8_from_wide(call.wide_string_arg(2));
  auto window = std::make_shared<user::Window>(user::WindowCreation{
      .window_class = window_class,
      .text = text,
      .style = style & ~user::kWsVisible,
      .ex_style = call.arg(0),
      .rect = requested_rect(call, process.desktop()),
      .parent = call.arg(8),
      .menu = call.arg(9),
      .instance = call.arg(10),
      .thread = thread,
  });
  const std::uint32_t handle = process.windows().add(window);
  window->attach_host(process.host_windows().create(text, window->client_rect()));
  process.windows().bind_host(handle, user::HostWindows::id(window->host()));
  lucent::info("windows",
               "window {:#x} \"{}\" class \"{}\" style {:#x} at {},{} {}x{}",
               handle,
               text,
               window_class->name,
               style,
               window->rect().left,
               window->rect().top,
               window->rect().width(),
               window->rect().height());

  GuestThread &guest = process.threads().running(thread);
  {
    const auto info = bytes_of(min_max_info(process.desktop(), *window));
    const GuestThread::StackBlock block(guest, info);
    static_cast<void>(
        send_message(process, thread, {.window = handle, .message = kWmGetMinMaxInfo, .lparam = block.address()}));
  }
  const user::Rect rect = window->rect();
  const auto create_struct = bytes_of(std::array<std::uint32_t, 12>{
      call.arg(11),
      call.arg(10),
      call.arg(9),
      call.arg(8),
      static_cast<std::uint32_t>(rect.height()),
      static_cast<std::uint32_t>(rect.width()),
      static_cast<std::uint32_t>(rect.top),
      static_cast<std::uint32_t>(rect.left),
      style,
      call.arg(2),
      call.arg(1),
      call.arg(0),
  });
  const GuestThread::StackBlock block(guest, create_struct);
  if (send_message(process, thread, {.window = handle, .message = kWmNcCreate, .lparam = block.address()}) == 0) {
    process.windows().remove(handle);
    call.ret(0);
    return;
  }
  if (send_message(process, thread, {.window = handle, .message = kWmCreate, .lparam = block.address()}) ==
      0xffffffff) {
    static_cast<void>(destroy_window(process, thread, handle));
    call.ret(0);
    return;
  }
  send_geometry(process, thread, handle, *window);
  if ((style & user::kWsVisible) != 0) {
    window->set_style(window->style() | user::kWsVisible);
    sync_host(process, *window);
    activate(process, thread, handle);
  }
  call.ret(handle);
}

// (window)
void destroy_window_service(abi::GuestCall &call, Process &process) {
  if (!destroy_window(process, call.thread_id(), call.arg(0))) {
    call.set_last_error(kErrorInvalidWindowHandle);
    call.ret(0);
    return;
  }
  call.ret(1);
}

// ShowWindow's rule: the window's visibility, minimized state and activation after `command`.
// Whether the window was visible before.
bool show(Process &process, std::uint32_t thread, std::uint32_t handle, user::Window &window, std::uint32_t command) {
  const bool was_visible = window.visible();
  const bool was_iconic = window.iconic();
  const bool minimize = command == kSwShowMinimized || command == kSwMinimize || command == kSwShowMinNoActive ||
                        command == kSwForceMinimize;
  const bool restore = command == kSwShowNormal || command == kSwRestore || command == kSwShowDefault;
  const bool activates = command != kSwHide && command != kSwShowNoActivate && command != kSwMinimize &&
                         command != kSwShowMinNoActive && command != kSwShowNa && command != kSwForceMinimize;
  std::uint32_t style = command == kSwHide ? window.style() & ~user::kWsVisible : window.style() | user::kWsVisible;
  if (minimize) {
    style |= user::kWsMinimize;
  } else if (restore) {
    style &= ~user::kWsMinimize;
  }
  if (window.visible() != ((style & user::kWsVisible) != 0)) {
    static_cast<void>(send_message(
        process, thread, {.window = handle, .message = kWmShowWindow, .wparam = command == kSwHide ? 0U : 1U}));
  }
  window.set_style(style);
  sync_host(process, window);
  if (window.iconic() != was_iconic) {
    send_geometry(process, thread, handle, window);
  }
  if (activates) {
    activate(process, thread, handle);
  } else if (command == kSwHide && process.windows().role(user::WindowRole::Active) == handle) {
    activate(process, thread, 0);
  }
  return was_visible;
}

// (window, command): whether the window was visible before.
void show_window(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  call.ret(show(process, call.thread_id(), call.arg(0), *window, call.arg(1)) ? 1 : 0);
}

// The window moved to `rect` in screen coordinates; WM_SIZE and WM_MOVE when it changed.
void move(Process &process, std::uint32_t thread, std::uint32_t handle, user::Window &window, user::Rect rect) {
  const user::Rect before = window.rect();
  window.place(rect);
  sync_host(process, window);
  if (before.left != rect.left || before.top != rect.top || before.width() != rect.width() ||
      before.height() != rect.height()) {
    send_geometry(process, thread, handle, window);
  }
}

// (window): nothing is invalid, as no window paints through GDI.
void update_window(abi::GuestCall &call, Process &process) {
  call.ret(window_arg(call, process, 0) ? 1 : 0);
}

// (window, index)
void get_window_long_w(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  const auto value = window ? window->long_at(static_cast<std::int32_t>(call.arg(1))) : std::nullopt;
  if (window && !value) {
    call.set_last_error(kErrorInvalidIndex);
  }
  call.ret(value.value_or(0));
}

// (window, index, value): the previous value.
void set_window_long_w(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  const auto index = static_cast<std::int32_t>(call.arg(1));
  const std::optional<std::uint32_t> previous = window->set_long(index, call.arg(2));
  if (!previous) {
    call.set_last_error(kErrorInvalidIndex);
    call.ret(0);
    return;
  }
  if (index == user::kGwlStyle || index == user::kGwlExStyle) {
    lucent::debug("windows", "window {:#x} long {} {:#x} -> {:#x}", call.arg(0), index, *previous, call.arg(2));
    sync_host(process, *window);
  }
  call.set_last_error(kErrorSuccess);
  call.ret(*previous);
}

// (window, rect)
void get_window_rect(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  store_rect(call.memory(), call.arg(1), window->rect());
  call.ret(1);
}

// (window, rect): client coordinates, so the origin is 0,0.
void get_client_rect(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  const user::Rect client = window->client_rect();
  store_rect(call.memory(), call.arg(1), {0, 0, client.width(), client.height()});
  call.ret(1);
}

// (window, insert after, x, y, width, height, flags)
void set_window_pos(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  const std::uint32_t handle = call.arg(0);
  const std::uint32_t thread = call.thread_id();
  const std::uint32_t flags = call.arg(6);
  user::Rect rect = window->rect();
  if ((flags & kSwpNoMove) == 0) {
    const std::int32_t width = rect.width();
    const std::int32_t height = rect.height();
    rect.left = static_cast<std::int32_t>(call.arg(2));
    rect.top = static_cast<std::int32_t>(call.arg(3));
    rect.right = rect.left + width;
    rect.bottom = rect.top + height;
  }
  if ((flags & kSwpNoSize) == 0) {
    rect.right = rect.left + static_cast<std::int32_t>(call.arg(4));
    rect.bottom = rect.top + static_cast<std::int32_t>(call.arg(5));
  }
  lucent::debug("windows",
                "window {:#x} placed at {},{} {}x{} flags {:#x}",
                handle,
                rect.left,
                rect.top,
                rect.width(),
                rect.height(),
                flags);
  if ((flags & kSwpShowWindow) != 0) {
    window->set_style(window->style() | user::kWsVisible);
  } else if ((flags & kSwpHideWindow) != 0) {
    window->set_style(window->style() & ~user::kWsVisible);
  }
  move(process, thread, handle, *window, rect);
  if ((flags & kSwpShowWindow) != 0 && (flags & kSwpNoActivate) == 0) {
    activate(process, thread, handle);
  }
  call.ret(1);
}

// WINDOWPLACEMENT: length, flags, showCmd, ptMinPosition, ptMaxPosition, rcNormalPosition.
constexpr std::uint32_t kPlacementBytes = 44;
constexpr std::uint32_t kPlacementNormal = 28;

// (window, WINDOWPLACEMENT). With the work area the whole screen, workspace coordinates are screen
// coordinates; no window is maximized and none has kept a minimized or maximized position.
void get_window_placement(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  const std::uint32_t placement = call.arg(1);
  if (!window) {
    call.ret(0);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  if (load32(memory, placement) != kPlacementBytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  store32(memory, placement + 4, 0);
  store32(memory, placement + 8, window->iconic() ? kSwShowMinimized : kSwShowNormal);
  store_point(memory, placement + 12, {-1, -1});
  store_point(memory, placement + 20, {-1, -1});
  store_rect(memory, placement + kPlacementNormal, window->rect());
  call.ret(1);
}

// (window, WINDOWPLACEMENT): the normal rectangle, then showCmd as ShowWindow takes it.
void set_window_placement(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  const std::uint32_t placement = call.arg(1);
  if (!window) {
    call.ret(0);
    return;
  }
  const memory::AddressSpace &memory = call.memory();
  if (load32(memory, placement) != kPlacementBytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t handle = call.arg(0);
  const std::uint32_t thread = call.thread_id();
  move(process, thread, handle, *window, load_rect(memory, placement + kPlacementNormal));
  static_cast<void>(show(process, thread, handle, *window, load32(memory, placement + 8)));
  call.ret(1);
}

// (rect, style, menu)
void adjust_window_rect(abi::GuestCall &call, Process & /*process*/) {
  const user::Rect client = load_rect(call.memory(), call.arg(0));
  store_rect(call.memory(), call.arg(0), user::window_rect_of(client, call.arg(1), 0));
  call.ret(1);
}

// (window, text)
void set_window_text_w(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  window->set_text(call.arg(1) == 0 ? std::string{} : utf8_from_wide(call.wide_string_arg(1)));
  if (window->host() != nullptr) {
    user::HostWindows::retitle(window->host(), window->text());
  }
  call.ret(1);
}

// The screen origin of a window's client area; 0,0 for the desktop (HWND 0).
std::optional<user::Point> client_origin(abi::GuestCall &call, Process &process, std::uint32_t handle) {
  if (handle == 0) {
    return user::Point{0, 0};
  }
  const std::shared_ptr<user::Window> window = process.windows().get(handle);
  if (!window) {
    call.set_last_error(kErrorInvalidWindowHandle);
    return std::nullopt;
  }
  const user::Rect client = window->client_rect();
  return user::Point{client.left, client.top};
}

// Moves the point at `address` by `sign` times a window's client origin.
void shift_point(abi::GuestCall &call, Process &process, std::int32_t sign) {
  const std::optional<user::Point> origin = client_origin(call, process, call.arg(0));
  if (!origin) {
    call.ret(0);
    return;
  }
  const user::Point point = load_point(call.memory(), call.arg(1));
  store_point(call.memory(), call.arg(1), {point.x + sign * origin->x, point.y + sign * origin->y});
  call.ret(1);
}

// (window, point)
void client_to_screen(abi::GuestCall &call, Process &process) {
  shift_point(call, process, 1);
}

void screen_to_client(abi::GuestCall &call, Process &process) {
  shift_point(call, process, -1);
}

// (from, to, points, count): the horizontal and vertical shift, packed as MapWindowPoints returns.
void map_window_points(abi::GuestCall &call, Process &process) {
  const std::optional<user::Point> from = client_origin(call, process, call.arg(0));
  const std::optional<user::Point> to = client_origin(call, process, call.arg(1));
  if (!from || !to) {
    call.ret(0);
    return;
  }
  const std::int32_t dx = from->x - to->x;
  const std::int32_t dy = from->y - to->y;
  for (std::uint32_t i = 0; i < call.arg(3); ++i) {
    const std::uint32_t address = call.arg(2) + i * 8;
    const user::Point point = load_point(call.memory(), address);
    store_point(call.memory(), address, {point.x + dx, point.y + dy});
  }
  call.ret(make_lparam(dx, dy));
}

// (window)
void is_iconic(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = process.windows().get(call.arg(0));
  call.ret(window && window->iconic() ? 1 : 0);
}

// (window, process id out): the owning thread's id.
void get_window_thread_process_id(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  if (call.arg(1) != 0) {
    store32(call.memory(), call.arg(1), Process::kProcessId);
  }
  call.ret(window->thread());
}

void get_active_window(abi::GuestCall &call, Process &process) {
  call.ret(process.windows().role(user::WindowRole::Active));
}

void get_focus(abi::GuestCall &call, Process &process) {
  call.ret(process.windows().role(user::WindowRole::Focus));
}

void get_foreground_window(abi::GuestCall &call, Process &process) {
  call.ret(process.windows().role(user::WindowRole::Foreground));
}

// GetWindow's relations.
constexpr std::uint32_t kGwHwndFirst = 0;
constexpr std::uint32_t kGwHwndLast = 1;
constexpr std::uint32_t kGwHwndNext = 2;
constexpr std::uint32_t kGwHwndPrev = 3;
constexpr std::uint32_t kGwOwner = 4;
constexpr std::uint32_t kGwChild = 5;

// (window or null): the topmost child of `window`, or of the desktop when null. Every guest window
// is top-level, so a window has none.
void get_top_window(abi::GuestCall &call, Process &process) {
  if (call.arg(0) != 0 && call.arg(0) != user::Desktop::kDesktopWindow) {
    static_cast<void>(window_arg(call, process, 0));
    call.ret(0);
    return;
  }
  const std::vector<std::uint32_t> &order = process.windows().z_order();
  call.ret(order.empty() ? 0 : order.front());
}

// (window, relation) among the top-level windows' Z order.
void get_window(abi::GuestCall &call, Process &process) {
  const std::shared_ptr<user::Window> window = window_arg(call, process, 0);
  if (!window) {
    call.ret(0);
    return;
  }
  const std::vector<std::uint32_t> &order = process.windows().z_order();
  const auto at = std::ranges::find(order, call.arg(0));
  switch (call.arg(1)) {
  case kGwHwndFirst:
    call.ret(order.front());
    return;
  case kGwHwndLast:
    call.ret(order.back());
    return;
  case kGwHwndNext:
    call.ret(at == order.end() || std::next(at) == order.end() ? 0 : *std::next(at));
    return;
  case kGwHwndPrev:
    call.ret(at == order.begin() || at == order.end() ? 0 : *std::prev(at));
    return;
  case kGwOwner:
    call.ret(window->parent());
    return;
  case kGwChild:
    call.ret(0);
    return;
  default:
    throw std::runtime_error(std::format("GetWindow relation {} is not modelled", call.arg(1)));
  }
}

void get_desktop_window(abi::GuestCall &call, Process & /*process*/) {
  call.ret(user::Desktop::kDesktopWindow);
}

// GetWindowLongA: GetWindowLongW's values, except the window procedure, whose ANSI form Windows
// hands out as a thunk for a Unicode window.
void get_window_long_a(abi::GuestCall &call, Process &process) {
  if (static_cast<std::int32_t>(call.arg(1)) == user::kGwlWndProc) {
    throw std::runtime_error("GetWindowLongA(GWL_WNDPROC) (an ANSI procedure thunk) is not modelled");
  }
  get_window_long_w(call, process);
}

void get_capture(abi::GuestCall &call, Process &process) {
  call.ret(process.windows().role(user::WindowRole::Capture));
}

// (window): the previously active window.
void set_active_window(abi::GuestCall &call, Process &process) {
  const std::uint32_t previous = process.windows().role(user::WindowRole::Active);
  if (call.arg(0) != 0 && !window_arg(call, process, 0)) {
    call.ret(0);
    return;
  }
  activate(process, call.thread_id(), call.arg(0));
  call.ret(previous);
}

// (window)
void set_foreground_window(abi::GuestCall &call, Process &process) {
  if (!window_arg(call, process, 0)) {
    call.ret(0);
    return;
  }
  activate(process, call.thread_id(), call.arg(0));
  call.ret(1);
}

// (window): the window that had the focus.
void set_focus_service(abi::GuestCall &call, Process &process) {
  const std::uint32_t previous = process.windows().role(user::WindowRole::Focus);
  if (call.arg(0) != 0 && !window_arg(call, process, 0)) {
    call.ret(0);
    return;
  }
  set_focus(process, call.thread_id(), call.arg(0));
  call.ret(previous);
}

// (window): the window that had the capture.
void set_capture(abi::GuestCall &call, Process &process) {
  call.ret(process.windows().assign(user::WindowRole::Capture, call.arg(0)));
}

void release_capture(abi::GuestCall &call, Process &process) {
  process.windows().assign(user::WindowRole::Capture, 0);
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "CreateWindowExW"}, create_window_ex_w, 12},
    imports::Service{{"user32.dll", "DestroyWindow"}, destroy_window_service, 1},
    imports::Service{{"user32.dll", "ShowWindow"}, show_window, 2},
    imports::Service{{"user32.dll", "UpdateWindow"}, update_window, 1},
    imports::Service{{"user32.dll", "GetWindowLongW"}, get_window_long_w, 2},
    imports::Service{{"user32.dll", "SetWindowLongW"}, set_window_long_w, 3},
    imports::Service{{"user32.dll", "GetWindowRect"}, get_window_rect, 2},
    imports::Service{{"user32.dll", "GetClientRect"}, get_client_rect, 2},
    imports::Service{{"user32.dll", "SetWindowPos"}, set_window_pos, 7},
    imports::Service{{"user32.dll", "GetWindowPlacement"}, get_window_placement, 2},
    imports::Service{{"user32.dll", "SetWindowPlacement"}, set_window_placement, 2},
    imports::Service{{"user32.dll", "AdjustWindowRect"}, adjust_window_rect, 3},
    imports::Service{{"user32.dll", "SetWindowTextW"}, set_window_text_w, 2},
    imports::Service{{"user32.dll", "ClientToScreen"}, client_to_screen, 2},
    imports::Service{{"user32.dll", "ScreenToClient"}, screen_to_client, 2},
    imports::Service{{"user32.dll", "MapWindowPoints"}, map_window_points, 4},
    imports::Service{{"user32.dll", "IsIconic"}, is_iconic, 1},
    imports::Service{{"user32.dll", "GetWindowThreadProcessId"}, get_window_thread_process_id, 2},
    imports::Service{{"user32.dll", "GetActiveWindow"}, get_active_window, 0},
    imports::Service{{"user32.dll", "GetFocus"}, get_focus, 0},
    imports::Service{{"user32.dll", "GetForegroundWindow"}, get_foreground_window, 0},
    imports::Service{{"user32.dll", "GetCapture"}, get_capture, 0},
    imports::Service{{"user32.dll", "GetTopWindow"}, get_top_window, 1},
    imports::Service{{"user32.dll", "GetWindow"}, get_window, 2},
    imports::Service{{"user32.dll", "GetDesktopWindow"}, get_desktop_window, 0},
    imports::Service{{"user32.dll", "GetWindowLongA"}, get_window_long_a, 2},
    imports::Service{{"user32.dll", "SetActiveWindow"}, set_active_window, 1},
    imports::Service{{"user32.dll", "SetForegroundWindow"}, set_foreground_window, 1},
    imports::Service{{"user32.dll", "SetFocus"}, set_focus_service, 1},
    imports::Service{{"user32.dll", "SetCapture"}, set_capture, 1},
    imports::Service{{"user32.dll", "ReleaseCapture"}, release_capture, 0},
};

} // namespace

std::span<const imports::Service> user32_windows() {
  return kServices;
}

} // namespace win32guest::services
