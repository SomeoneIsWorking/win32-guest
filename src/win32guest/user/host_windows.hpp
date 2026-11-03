#pragma once

#include "win32guest/user/geometry.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct SDL_Window;

namespace win32guest::user {

struct HostWindowDeleter {
  void operator()(SDL_Window *window) const;
};
using HostWindow = std::unique_ptr<SDL_Window, HostWindowDeleter>;

// What the host window system reported about one of its windows.
struct HostEvent {
  enum class Kind : std::uint8_t { CloseRequested, FocusGained, FocusLost, Moved, Resized, Minimized, Restored };
  Kind kind;
  std::uint32_t window; // the host window's id
  Point value;          // the new position or client size
};

// The host's window system, SDL3 video, started with the first window and used only from the
// process's main thread, the host's main thread. In hidden mode every
// window stays unmapped and the guest still sees it shown.
class HostWindows {
public:
  explicit HostWindows(bool hidden) : hidden_(hidden) {}
  ~HostWindows();
  HostWindows(const HostWindows &) = delete;
  HostWindows &operator=(const HostWindows &) = delete;
  HostWindows(HostWindows &&) = delete;
  HostWindows &operator=(HostWindows &&) = delete;

  // A host window showing a client area the size of `client`; throws std::runtime_error when the
  // host cannot make one.
  HostWindow create(const std::string &title, Rect client);
  static std::uint32_t id(SDL_Window *window);
  void show(SDL_Window *window, bool shown) const;
  // The host places its windows, so only the client size follows the guest.
  static void resize(SDL_Window *window, Point size);
  static void retitle(SDL_Window *window, const std::string &title);

  [[nodiscard]] bool started() const {
    return started_;
  }
  // Every host event that arrived since the last take.
  std::vector<HostEvent> take_events();
  // Until a host event arrives or wake() is called; on the main thread once started, without the
  // guest lock.
  void wait() const;
  // Ends a wait() from any thread.
  void wake() const;

private:
  void start();

  bool hidden_;
  bool started_ = false;
  std::uint32_t wake_event_ = 0;
};

} // namespace win32guest::user
