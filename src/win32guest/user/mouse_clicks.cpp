#include "win32guest/user/mouse_clicks.hpp"

#include <cstdlib>
#include <utility>

namespace win32guest::user {
namespace {

constexpr std::uint32_t kDoubleClickTime = 500; // GetDoubleClickTime's default, in milliseconds
constexpr std::int32_t kDoubleClickReach = 2;   // half of SM_CXDOUBLECLK and SM_CYDOUBLECLK

} // namespace

bool MouseClicks::doubles(const MousePress &press) {
  const std::optional<MousePress> first = std::exchange(first_, press);
  if (!first || first->window != press.window || first->button != press.button ||
      press.time - first->time > kDoubleClickTime || std::abs(press.at.x - first->at.x) > kDoubleClickReach ||
      std::abs(press.at.y - first->at.y) > kDoubleClickReach) {
    return false;
  }
  first_.reset();
  return true;
}

} // namespace win32guest::user
