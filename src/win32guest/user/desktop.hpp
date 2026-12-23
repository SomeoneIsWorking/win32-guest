#pragma once

#include "win32guest/user/geometry.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace win32guest::user {

// The accessibility shortcut features SystemParametersInfo reads and sets.
enum class AccessKeys : std::uint8_t { Sticky, Toggle, Filter };

// One feature's settings after cbSize: its flags, and for FilterKeys its four timings.
using AccessSettings = std::array<std::uint32_t, 5>;

// The guest's one monitor and its cursor. The host window and input layer move the cursor; the
// guest reads and sets it through USER32.
class Desktop {
public:
  // The one monitor's HMONITOR, apart from the USER handles windows and icons take.
  static constexpr std::uint32_t kMonitor = 0x00010001;
  // GetDesktopWindow's HWND, below the USER handles windows take. No window object stands on it,
  // so window services refuse it as an invalid handle.
  static constexpr std::uint32_t kDesktopWindow = 0x00010004;

  Desktop(std::int32_t width, std::int32_t height, std::vector<Point> modes)
      : width_(width), height_(height), modes_(std::move(modes)), cursor_{width / 2, height / 2},
        clip_{0, 0, width, height} {}

  [[nodiscard]] std::int32_t width() const {
    return width_;
  }
  [[nodiscard]] std::int32_t height() const {
    return height_;
  }
  // The sizes offered as the monitor's modes; empty for the host display's own.
  [[nodiscard]] std::span<const Point> modes() const {
    return modes_;
  }
  // The monitor in screen coordinates; with no taskbar it is also the work area.
  [[nodiscard]] Rect screen() const {
    return {0, 0, width_, height_};
  }
  [[nodiscard]] Point cursor() const {
    return cursor_;
  }
  // All zero until the guest sets them: no feature is available, as Wine reports.
  [[nodiscard]] const AccessSettings &access_keys(AccessKeys keys) const {
    return access_keys_.at(static_cast<std::size_t>(keys));
  }
  void set_access_keys(AccessKeys keys, const AccessSettings &settings) {
    access_keys_.at(static_cast<std::size_t>(keys)) = settings;
  }
  // Clamped to the clip rectangle, as SetCursorPos is.
  void move_cursor(Point to) {
    cursor_ = {std::clamp(to.x, clip_.left, clip_.right - 1), std::clamp(to.y, clip_.top, clip_.bottom - 1)};
  }
  [[nodiscard]] Rect cursor_clip() const {
    return clip_;
  }
  // ClipCursor: the part of `rect` on the screen; the cursor moves into it.
  void clip_cursor(Rect rect) {
    const Rect limit = screen();
    const std::int32_t left = std::clamp(rect.left, limit.left, limit.right - 1);
    const std::int32_t top = std::clamp(rect.top, limit.top, limit.bottom - 1);
    clip_ = {left, top, std::clamp(rect.right, left + 1, limit.right), std::clamp(rect.bottom, top + 1, limit.bottom)};
    move_cursor(cursor_);
  }
  // ShowCursor's display count after the change; the cursor shows at 0 and above.
  std::int32_t show_cursor(bool show) {
    show_count_ += show ? 1 : -1;
    return show_count_;
  }
  [[nodiscard]] bool cursor_shown() const {
    return show_count_ >= 0;
  }
  [[nodiscard]] std::uint32_t cursor_shape() const {
    return cursor_shape_;
  }
  // SetCursor: the shape replaced.
  std::uint32_t set_cursor_shape(std::uint32_t shape) {
    return std::exchange(cursor_shape_, shape);
  }

private:
  std::int32_t width_;
  std::int32_t height_;
  std::vector<Point> modes_;
  Point cursor_;
  Rect clip_;
  std::int32_t show_count_ = 0;
  std::uint32_t cursor_shape_ = 0;
  std::array<AccessSettings, 3> access_keys_{};
};

} // namespace win32guest::user
