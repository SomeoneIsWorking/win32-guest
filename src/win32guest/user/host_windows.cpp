#include "win32guest/user/host_windows.hpp"

#include <SDL3/SDL.h>

#include <lucent/log.h>

#include <cmath>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace win32guest::user {
namespace {

// WHEEL_DELTA: one notch of a wheel.
constexpr std::int32_t kWheelDelta = 120;

// The raw-input number of an SDL mouse button; empty for buttons Windows has no number for.
std::optional<std::uint32_t> mouse_button(std::uint8_t button) {
  switch (button) {
  case SDL_BUTTON_LEFT:
    return 0;
  case SDL_BUTTON_RIGHT:
    return 1;
  case SDL_BUTTON_MIDDLE:
    return 2;
  case SDL_BUTTON_X1:
    return 3;
  case SDL_BUTTON_X2:
    return 4;
  default:
    return std::nullopt;
  }
}

} // namespace

// A hidden run is a tool's: it takes no gamepad, which someone may be playing another game with.
static SDL_InitFlags subsystems(bool hidden) {
  return hidden ? SDL_INIT_VIDEO : SDL_INIT_VIDEO | SDL_INIT_GAMEPAD;
}

void HostWindowDeleter::operator()(SDL_Window *window) const {
  SDL_DestroyWindow(window);
}

// Before any SDL start: DXVK starts SDL video at Direct3DCreate9, ahead of the first window.
static void keep_signal_handlers() {
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
}

// The pixels to one unit of SDL's window sizes on the primary display: over 1 on a scaled desktop.
static float primary_pixel_density() {
  const SDL_DisplayMode *const mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
  return mode != nullptr && mode->pixel_density > 0 ? mode->pixel_density : 1.0F;
}

std::optional<Point> primary_display_pixels() {
  keep_signal_handlers();
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    lucent::warn("windows", "no display to measure: {}", SDL_GetError());
    return std::nullopt;
  }
  std::optional<Point> pixels;
  if (const SDL_DisplayMode *const mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()); mode != nullptr) {
    const float density = primary_pixel_density();
    pixels = Point{static_cast<std::int32_t>(std::lround(static_cast<float>(mode->w) * density)),
                   static_cast<std::int32_t>(std::lround(static_cast<float>(mode->h) * density))};
  } else {
    lucent::warn("windows", "the primary display has no mode: {}", SDL_GetError());
  }
  SDL_QuitSubSystem(SDL_INIT_VIDEO);
  return pixels;
}

HostWindows::HostWindows(bool hidden, bool display_pixels) : hidden_(hidden), display_pixels_(display_pixels) {
  keep_signal_handlers();
}

Point HostWindows::host_size(Point size) const {
  if (!display_pixels_) {
    return size;
  }
  const float density = primary_pixel_density();
  return {static_cast<std::int32_t>(std::lround(static_cast<float>(size.x) / density)),
          static_cast<std::int32_t>(std::lround(static_cast<float>(size.y) / density))};
}

HostWindows::~HostWindows() {
  if (started_) {
    SDL_RemoveEventWatch(app_leaves, this);
    SDL_QuitSubSystem(subsystems(hidden_));
  }
}

void HostWindows::start() {
  if (started_) {
    return;
  }
  // XInput answers whether or not a window has focus.
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  if (!SDL_InitSubSystem(subsystems(hidden_))) {
    throw std::runtime_error(std::string("start the host window system: ") + SDL_GetError());
  }
  wake_event_ = SDL_RegisterEvents(1);
  if (wake_event_ == 0) {
    throw std::runtime_error("the host window system has no event number left for wakes");
  }
  // SDL holds this thread while a phone's app is off the screen, so what tells of that is in its queue only afterwards.
  if (!SDL_AddEventWatch(app_leaves, this)) {
    throw std::runtime_error(std::string("watch the host's events: ") + SDL_GetError());
  }
  started_ = true;
}

HostWindow HostWindows::create(const std::string &title, Rect client) {
  start();
  const SDL_WindowFlags flags =
      SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN | (display_pixels_ ? SDL_WINDOW_HIGH_PIXEL_DENSITY : 0);
  const Point size = host_size({client.width(), client.height()});
  HostWindow window(SDL_CreateWindow(title.c_str(), size.x, size.y, flags));
  if (!window) {
    throw std::runtime_error(std::string("create a host window: ") + SDL_GetError());
  }
  lucent::debug("windows", "host window {} \"{}\" {}x{}", id(window.get()), title, client.width(), client.height());
  return window;
}

std::uint32_t HostWindows::id(SDL_Window *window) {
  return SDL_GetWindowID(window);
}

void HostWindows::show(SDL_Window *window, bool shown) const {
  if (hidden_) {
    return;
  }
  if (!(shown ? SDL_ShowWindow(window) : SDL_HideWindow(window))) {
    lucent::warn("windows", "{} host window {}: {}", shown ? "show" : "hide", id(window), SDL_GetError());
  }
}

void HostWindows::resize(SDL_Window *window, Point size) const {
  const Point host = host_size(size);
  if (!SDL_SetWindowSize(window, host.x, host.y)) {
    lucent::warn("windows", "resize host window {}: {}", id(window), SDL_GetError());
  }
}

void HostWindows::fill_display(SDL_Window *window, bool fill) const {
  // What was last asked for: the window's own state follows it later.
  constexpr const char *kFills = "win32guest.fills_display";
  const SDL_PropertiesID properties = SDL_GetWindowProperties(window);
  if (hidden_ || SDL_GetBooleanProperty(properties, kFills, false) == fill) {
    return;
  }
  SDL_SetBooleanProperty(properties, kFills, fill);
  lucent::info("windows", "host window {} {}", id(window), fill ? "fills the display" : "stands on the desktop");
  // No mode: full screen at the desktop's own.
  if (!SDL_SetWindowFullscreenMode(window, nullptr) || !SDL_SetWindowFullscreen(window, fill)) {
    lucent::warn("windows", "full screen for host window {}: {}", id(window), SDL_GetError());
  }
}

void HostWindows::retitle(SDL_Window *window, const std::string &title) {
  if (!SDL_SetWindowTitle(window, title.c_str())) {
    lucent::warn("windows", "retitle host window {}: {}", id(window), SDL_GetError());
  }
}

bool HostWindows::app_leaves(void *windows, SDL_Event *event) {
  auto &self = *static_cast<HostWindows *>(windows);
  if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND && self.taken_ != nullptr &&
      std::this_thread::get_id() == self.taker_) {
    static_cast<void>((*self.taken_)(*event));
    self.told_leaving_ = true;
  }
  return true;
}

HostInput HostWindows::take_events(const std::function<bool(const SDL_Event &)> &taken) {
  HostInput input;
  if (!started_) {
    return input;
  }
  SDL_Event event;
  const auto next = [&] {
    taker_ = std::this_thread::get_id();
    taken_ = &taken;
    const bool there = SDL_PollEvent(&event);
    taken_ = nullptr;
    return there;
  };
  while (next()) {
    if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND && std::exchange(told_leaving_, false)) {
      continue; // app_leaves() was there for it
    }
    if (taken(event)) {
      continue;
    }
    const SDL_WindowEvent &window = event.window;
    const Point value{window.data1, window.data2};
    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      input.windows.push_back({HostEvent::Kind::CloseRequested, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
      input.windows.push_back({HostEvent::Kind::FocusGained, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      input.windows.push_back({HostEvent::Kind::FocusLost, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_MOVED:
      input.windows.push_back({HostEvent::Kind::Moved, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_RESIZED:
      if (display_pixels_) {
        break; // the frame is scaled to the window, so its size is the guest's alone
      }
      input.windows.push_back({HostEvent::Kind::Resized, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_MINIMIZED:
      input.windows.push_back({HostEvent::Kind::Minimized, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_RESTORED:
      input.windows.push_back({HostEvent::Kind::Restored, window.windowID, value});
      break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      if (const std::optional<WindowsKey> key = windows_key(event.key.scancode)) {
        input.keys.push_back({.key = *key, .pressed = event.key.down, .repeat = event.key.repeat});
      }
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      input.pads.push_back({.kind = PadChange::Kind::Added, .device = event.gdevice.which, .control = 0, .value = 0});
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      input.pads.push_back({.kind = PadChange::Kind::Removed, .device = event.gdevice.which, .control = 0, .value = 0});
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      input.pads.push_back({.kind = PadChange::Kind::Button,
                            .device = event.gbutton.which,
                            .control = event.gbutton.button,
                            .value = event.gbutton.down ? std::int16_t{1} : std::int16_t{0}});
      break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      input.pads.push_back({.kind = PadChange::Kind::Axis,
                            .device = event.gaxis.which,
                            .control = event.gaxis.axis,
                            .value = event.gaxis.value});
      break;
    case SDL_EVENT_MOUSE_MOTION:
      take_motion(event.motion, input);
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      take_wheel(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y, input);
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (const std::optional<std::uint32_t> button = mouse_button(event.button.button)) {
        input.mouse.push_back({.kind = MouseChange::Kind::Button,
                               .button = *button,
                               .pressed = event.button.down,
                               .window = event.button.windowID});
      }
      break;
    default:
      break;
    }
  }
  return input;
}

void HostWindows::take_motion(const SDL_MouseMotionEvent &motion, HostInput &input) {
  motion_x_ += motion.xrel;
  motion_y_ += motion.yrel;
  const auto whole_x = static_cast<std::int32_t>(std::trunc(motion_x_));
  const auto whole_y = static_cast<std::int32_t>(std::trunc(motion_y_));
  if (whole_x == 0 && whole_y == 0) {
    return;
  }
  motion_x_ -= static_cast<float>(whole_x);
  motion_y_ -= static_cast<float>(whole_y);
  input.mouse.push_back({.kind = MouseChange::Kind::Motion, .x = whole_x, .y = whole_y, .window = motion.windowID});
}

void HostWindows::take_wheel(float travel, HostInput &input) {
  wheel_ += travel * static_cast<float>(kWheelDelta);
  const auto whole = static_cast<std::int32_t>(std::trunc(wheel_));
  if (whole == 0) {
    return;
  }
  wheel_ -= static_cast<float>(whole);
  input.mouse.push_back({.kind = MouseChange::Kind::Wheel, .y = whole});
}

void HostWindows::wait() const {
  if (!started_) {
    throw std::logic_error("a wait for host events before any host window");
  }
  if (!SDL_WaitEvent(nullptr)) {
    throw std::runtime_error(std::string("wait for host events: ") + SDL_GetError());
  }
}

std::uint32_t HostWindows::ask(const std::string &title,
                               const std::string &text,
                               std::span<const MessageButton> buttons,
                               std::size_t preferred) const {
  const std::uint32_t otherwise = buttons[preferred].answer;
  if (hidden_) {
    return otherwise;
  }
  std::vector<SDL_MessageBoxButtonData> shown;
  for (const MessageButton &button : buttons) {
    const SDL_MessageBoxButtonFlags keys =
        button.answer == otherwise ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : SDL_MessageBoxButtonFlags{0};
    shown.push_back({.flags = keys, .buttonID = static_cast<int>(button.answer), .text = button.label});
  }
  SDL_MessageBoxData box{};
  box.flags = SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
  box.title = title.c_str();
  box.message = text.c_str();
  box.numbuttons = static_cast<int>(shown.size());
  box.buttons = shown.data();
  int answer = -1;
  if (!SDL_ShowMessageBox(&box, &answer)) {
    lucent::warn("windows", "show a message box: {}", SDL_GetError());
  }
  return answer < 0 ? otherwise : static_cast<std::uint32_t>(answer);
}

void HostWindows::wake() const {
  if (!started_) {
    return;
  }
  SDL_Event event{};
  event.type = wake_event_;
  if (!SDL_PushEvent(&event)) {
    lucent::warn("windows", "wake the host event wait: {}", SDL_GetError());
  }
}

} // namespace win32guest::user
