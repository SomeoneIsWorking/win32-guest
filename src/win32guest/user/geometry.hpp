#pragma once

#include <cstdint>

namespace win32guest::user {

struct Point {
  std::int32_t x;
  std::int32_t y;
};

// A Win32 RECT: right and bottom are exclusive.
struct Rect {
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] std::int32_t width() const {
    return right - left;
  }
  [[nodiscard]] std::int32_t height() const {
    return bottom - top;
  }
};

} // namespace win32guest::user
