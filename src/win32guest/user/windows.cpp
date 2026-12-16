#include "win32guest/user/windows.hpp"

#include <algorithm>

namespace win32guest::user {

std::uint32_t Windows::add(const std::shared_ptr<Window> &window) {
  const std::uint32_t handle = handles_.insert(window);
  z_order_.insert(z_order_.begin(), handle);
  return handle;
}

std::uint32_t Windows::by_host(std::uint32_t host_id) const {
  const auto found = by_host_.find(host_id);
  return found == by_host_.end() ? 0 : found->second;
}

bool Windows::remove(std::uint32_t handle) {
  if (!get(handle)) {
    return false;
  }
  std::erase(z_order_, handle);
  std::erase_if(by_host_, [&](const auto &entry) {
    return entry.second == handle;
  });
  for (std::uint32_t &holder : roles_) {
    if (holder == handle) {
      holder = 0;
    }
  }
  return handles_.remove(handle);
}

} // namespace win32guest::user
