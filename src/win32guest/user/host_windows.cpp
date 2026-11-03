#include "win32guest/user/host_windows.hpp"

#include <SDL3/SDL.h>

#include <lucent/log.h>

#include <stdexcept>
#include <string>

namespace win32guest::user {

void HostWindowDeleter::operator()(SDL_Window *window) const {
  SDL_DestroyWindow(window);
}

HostWindows::~HostWindows() {
  if (started_) {
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }
}

void HostWindows::start() {
  if (started_) {
    return;
  }
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
    throw std::runtime_error(std::string("start the host window system: ") + SDL_GetError());
  }
  wake_event_ = SDL_RegisterEvents(1);
  if (wake_event_ == 0) {
    throw std::runtime_error("the host window system has no event number left for wakes");
  }
  started_ = true;
}

HostWindow HostWindows::create(const std::string &title, Rect client) {
  start();
  const SDL_WindowFlags flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_VULKAN;
  HostWindow window(SDL_CreateWindow(title.c_str(), client.width(), client.height(), flags));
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

void HostWindows::resize(SDL_Window *window, Point size) {
  if (!SDL_SetWindowSize(window, size.x, size.y)) {
    lucent::warn("windows", "resize host window {}: {}", id(window), SDL_GetError());
  }
}

void HostWindows::retitle(SDL_Window *window, const std::string &title) {
  if (!SDL_SetWindowTitle(window, title.c_str())) {
    lucent::warn("windows", "retitle host window {}: {}", id(window), SDL_GetError());
  }
}

std::vector<HostEvent> HostWindows::take_events() {
  std::vector<HostEvent> events;
  if (!started_) {
    return events;
  }
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    const SDL_WindowEvent &window = event.window;
    const Point value{window.data1, window.data2};
    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      events.push_back({HostEvent::Kind::CloseRequested, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
      events.push_back({HostEvent::Kind::FocusGained, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      events.push_back({HostEvent::Kind::FocusLost, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_MOVED:
      events.push_back({HostEvent::Kind::Moved, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_RESIZED:
      events.push_back({HostEvent::Kind::Resized, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_MINIMIZED:
      events.push_back({HostEvent::Kind::Minimized, window.windowID, value});
      break;
    case SDL_EVENT_WINDOW_RESTORED:
      events.push_back({HostEvent::Kind::Restored, window.windowID, value});
      break;
    default:
      break;
    }
  }
  return events;
}

void HostWindows::wait() const {
  if (!started_) {
    throw std::logic_error("a wait for host events before any host window");
  }
  if (!SDL_WaitEvent(nullptr)) {
    throw std::runtime_error(std::string("wait for host events: ") + SDL_GetError());
  }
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
