#pragma once

#include "win32guest/user/host_windows.hpp"
#include "win32guest/user/user_handles.hpp"
#include "win32guest/user/window_classes.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace win32guest::user {

inline constexpr std::uint32_t kWsMaximizeBox = 0x00010000;
inline constexpr std::uint32_t kWsMinimizeBox = 0x00020000;
inline constexpr std::uint32_t kWsThickFrame = 0x00040000;
inline constexpr std::uint32_t kWsSysMenu = 0x00080000;
inline constexpr std::uint32_t kWsDlgFrame = 0x00400000;
inline constexpr std::uint32_t kWsBorder = 0x00800000;
inline constexpr std::uint32_t kWsCaption = 0x00c00000;
inline constexpr std::uint32_t kWsMaximize = 0x01000000;
inline constexpr std::uint32_t kWsMinimize = 0x20000000;
inline constexpr std::uint32_t kWsVisible = 0x10000000;
inline constexpr std::uint32_t kWsChild = 0x40000000;
inline constexpr std::uint32_t kWsPopup = 0x80000000;
inline constexpr std::uint32_t kWsExDlgModalFrame = 0x00000001;
inline constexpr std::uint32_t kWsExClientEdge = 0x00000200;

// GetWindowLong's negative indices.
inline constexpr std::int32_t kGwlWndProc = -4;
inline constexpr std::int32_t kGwlHInstance = -6;
inline constexpr std::int32_t kGwlHwndParent = -8;
inline constexpr std::int32_t kGwlId = -12;
inline constexpr std::int32_t kGwlStyle = -16;
inline constexpr std::int32_t kGwlExStyle = -20;
inline constexpr std::int32_t kGwlUserData = -21;

// The non-client frame a style draws around the client area (AdjustWindowRectEx's rule), at the
// metrics of Windows 10 at 96 DPI.
Rect frame_insets(std::uint32_t style, std::uint32_t ex_style);
// `client` grown by the frame of `style`.
Rect window_rect_of(Rect client, std::uint32_t style, std::uint32_t ex_style);

// What CreateWindowEx was asked for, the class resolved.
struct WindowCreation {
  std::shared_ptr<const WindowClass> window_class;
  std::string text;
  std::uint32_t style = 0;
  std::uint32_t ex_style = 0;
  Rect rect; // the window rectangle, in screen coordinates for a top-level window
  std::uint32_t parent = 0;
  std::uint32_t menu = 0;
  std::uint32_t instance = 0;
  std::uint32_t thread = 0;
};

// One guest window. A top-level window stands on a host window, which shows its client area; the
// guest-drawn frame exists only in the geometry the guest reads.
class Window final : public UserObject {
public:
  explicit Window(WindowCreation creation);

  [[nodiscard]] const WindowClass &window_class() const {
    return *window_class_;
  }
  [[nodiscard]] std::uint32_t procedure() const {
    return procedure_;
  }
  [[nodiscard]] std::uint32_t style() const {
    return style_;
  }
  [[nodiscard]] std::uint32_t ex_style() const {
    return ex_style_;
  }
  [[nodiscard]] std::uint32_t parent() const {
    return parent_;
  }
  [[nodiscard]] std::uint32_t thread() const {
    return thread_;
  }
  [[nodiscard]] const std::string &text() const {
    return text_;
  }
  void set_text(std::string text) {
    text_ = std::move(text);
  }
  [[nodiscard]] bool visible() const {
    return (style_ & kWsVisible) != 0;
  }
  [[nodiscard]] bool iconic() const {
    return (style_ & kWsMinimize) != 0;
  }
  // The window rectangle, in screen coordinates.
  [[nodiscard]] Rect rect() const {
    return rect_;
  }
  // The client area, in screen coordinates.
  [[nodiscard]] Rect client_rect() const;
  void place(Rect rect) {
    rect_ = rect;
  }

  // GetWindowLong: a negative index or a byte offset into the window's extra bytes; empty for an
  // index outside them.
  [[nodiscard]] std::optional<std::uint32_t> long_at(std::int32_t index) const;
  // SetWindowLong: the previous value; empty for an index outside the window's.
  std::optional<std::uint32_t> set_long(std::int32_t index, std::uint32_t value);
  void set_style(std::uint32_t style) {
    style_ = style;
  }

  [[nodiscard]] SDL_Window *host() const {
    return host_.get();
  }
  void attach_host(HostWindow host) {
    host_ = std::move(host);
  }

private:
  std::shared_ptr<const WindowClass> window_class_;
  std::uint32_t procedure_;
  std::uint32_t style_;
  std::uint32_t ex_style_;
  std::string text_;
  Rect rect_;
  std::uint32_t parent_;
  std::uint32_t id_;
  std::uint32_t instance_;
  std::uint32_t thread_;
  std::uint32_t user_data_ = 0;
  std::vector<std::uint8_t> extra_;
  HostWindow host_;
};

} // namespace win32guest::user
