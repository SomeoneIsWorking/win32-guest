#pragma once

#include "win32guest/user/geometry.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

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

  Desktop(std::int32_t width, std::int32_t height) : width_(width), height_(height), cursor_{width / 2, height / 2} {}

  [[nodiscard]] std::int32_t width() const {
    return width_;
  }
  [[nodiscard]] std::int32_t height() const {
    return height_;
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
  // Clamped to the screen, as SetCursorPos is.
  void move_cursor(Point to) {
    cursor_ = {std::clamp(to.x, 0, width_ - 1), std::clamp(to.y, 0, height_ - 1)};
  }

private:
  std::int32_t width_;
  std::int32_t height_;
  Point cursor_;
  std::array<AccessSettings, 3> access_keys_{};
};

} // namespace win32guest::user
