#pragma once

#include "win32guest/user/gamepads.hpp"
#include "win32guest/user/geometry.hpp"
#include "win32guest/user/host_keys.hpp"
#include "win32guest/user/raw_mouse.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

struct SDL_Window;
struct SDL_MouseMotionEvent;
union SDL_Event;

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

// What the host reported since the last take: window events, key changes in order, then the
// mouse's and the gamepads' changes. The mouse changes' times are left for the receiver to stamp.
struct HostInput {
  std::vector<HostEvent> windows;
  std::vector<KeyChange> keys;
  std::vector<MouseChange> mouse;
  std::vector<PadChange> pads;
};

// A button of a message box: what it answers and says.
struct MessageButton {
  std::uint32_t answer;
  const char *label;
};

// The primary display's size in its own pixels, whatever the desktop's scale; empty without a display.
std::optional<Point> primary_display_pixels();

// The host's window system, SDL3 video, started with the first window and used only from the
// process's main thread, the host's main thread. In hidden mode every
// window stays unmapped and the guest still sees it shown. It keeps SDL from taking SIGINT and
// SIGTERM, which no guest could answer.
class HostWindows {
public:
  // With `display_pixels`, windows are sized in the display's own pixels, the frame is scaled to the
  // window and only the guest changes its window's size; else in the desktop's scaled units.
  HostWindows(bool hidden, bool display_pixels);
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
  void resize(SDL_Window *window, Point size) const;
  // Full screen at the desktop's own mode, or back to a window of the size last set. A hidden window stays as it is.
  void fill_display(SDL_Window *window, bool fill) const;
  static void retitle(SDL_Window *window, const std::string &title);
  // Shows a message and waits for the player's answer. Hidden, or on a host that cannot show it, the answer is
  // `preferred`'s.
  [[nodiscard]] std::uint32_t ask(const std::string &title,
                                  const std::string &text,
                                  std::span<const MessageButton> buttons,
                                  std::size_t preferred) const;

  [[nodiscard]] bool display_pixels() const {
    return display_pixels_;
  }
  [[nodiscard]] bool started() const {
    return started_;
  }
  // Every host event that arrived since the last take, except those `taken` claims for the host. It hears of the app
  // leaving a phone's screen (SDL_EVENT_WILL_ENTER_BACKGROUND) before the host stops this thread for it.
  HostInput take_events(const std::function<bool(const SDL_Event &)> &taken);
  // Until a host event arrives or wake() is called; on the main thread once started, without the
  // guest lock.
  void wait() const;
  // Ends a wait() from any thread.
  void wake() const;

private:
  void start();
  static bool app_leaves(void *windows, SDL_Event *event);
  // `size` in the units SDL sizes windows in.
  [[nodiscard]] Point host_size(Point size) const;

  void take_motion(const SDL_MouseMotionEvent &motion, HostInput &input);
  void take_wheel(float travel, HostInput &input);

  bool hidden_;
  bool display_pixels_;
  bool started_ = false;
  // While take_events() asks SDL: whom it tells, and its thread.
  const std::function<bool(const SDL_Event &)> *taken_ = nullptr;
  std::thread::id taker_;
  bool told_leaving_ = false;
  std::uint32_t wake_event_ = 0;
  // The fractions of a mickey and of a wheel unit the host reported and no change carried yet.
  float motion_x_ = 0;
  float motion_y_ = 0;
  float wheel_ = 0;
};

} // namespace win32guest::user
