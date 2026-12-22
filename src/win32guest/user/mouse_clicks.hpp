#pragma once

#include "win32guest/user/geometry.hpp"

#include <cstdint>
#include <optional>

namespace win32guest::user {

// A mouse button going down over a window, at a screen position and tick count.
struct MousePress {
  std::uint32_t window = 0;
  std::uint32_t button = 0;
  Point at{};
  std::uint32_t time = 0;
};

// Which presses are the second of a double-click, at Windows' default half second and 4x4 pixels.
class MouseClicks {
public:
  // Records `press`; true when it doubles the one before it. A third press starts a new pair.
  bool doubles(const MousePress &press);

private:
  std::optional<MousePress> first_;
};

} // namespace win32guest::user
