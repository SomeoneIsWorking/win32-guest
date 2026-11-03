#include "win32guest/user/keyboard_hooks.hpp"

#include <algorithm>

namespace win32guest::user {

bool KeyboardHooks::remove(std::uint32_t hook) {
  return std::erase(chain_, hook) != 0;
}

std::optional<std::uint32_t> KeyboardHooks::first() const {
  if (chain_.empty()) {
    return std::nullopt;
  }
  return chain_.front();
}

std::optional<std::uint32_t> KeyboardHooks::after(std::uint32_t hook) const {
  const auto found = std::ranges::find(chain_, hook);
  if (found == chain_.end() || found + 1 == chain_.end()) {
    return std::nullopt;
  }
  return *(found + 1);
}

} // namespace win32guest::user
