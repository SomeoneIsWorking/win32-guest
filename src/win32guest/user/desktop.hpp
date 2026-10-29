#pragma once

#include <algorithm>
#include <cstdint>

namespace win32guest::user {

struct Point {
  std::int32_t x;
  std::int32_t y;
};

// The guest's one monitor and its cursor. The host window and input layer move the cursor; the
// guest reads and sets it through USER32.
class Desktop {
public:
  Desktop(std::int32_t width, std::int32_t height) : width_(width), height_(height), cursor_{width / 2, height / 2} {}

  [[nodiscard]] std::int32_t width() const {
    return width_;
  }
  [[nodiscard]] std::int32_t height() const {
    return height_;
  }
  [[nodiscard]] Point cursor() const {
    return cursor_;
  }
  // Clamped to the screen, as SetCursorPos is.
  void move_cursor(Point to) {
    cursor_ = {std::clamp(to.x, 0, width_ - 1), std::clamp(to.y, 0, height_ - 1)};
  }

private:
  std::int32_t width_;
  std::int32_t height_;
  Point cursor_;
};

} // namespace win32guest::user
