#pragma once

#include "win32guest/user/user_handles.hpp"
#include "win32guest/user/window.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace win32guest::user {

// Which window holds each of the input states USER tracks.
enum class WindowRole : std::uint8_t { Active, Focus, Foreground, Capture };

// The guest's windows: their HWNDs, the host window behind each top-level one, and which window
// is active, focused, foreground and capturing. Used under the guest lock.
class Windows {
public:
  explicit Windows(UserHandles &handles) : handles_(handles) {}

  // A new window goes on top of the Z order.
  std::uint32_t add(const std::shared_ptr<Window> &window);
  // Null for a destroyed or unknown HWND.
  [[nodiscard]] std::shared_ptr<Window> get(std::uint32_t handle) const {
    return handles_.get<Window>(handle);
  }
  // The HWND standing on a host window; 0 when none does.
  [[nodiscard]] std::uint32_t by_host(std::uint32_t host_id) const;
  // Records the host window `window`'s HWND stands on.
  void bind_host(std::uint32_t handle, std::uint32_t host_id) {
    by_host_[host_id] = handle;
  }
  // Drops the HWND, clearing every role it held; false when it names no window.
  bool remove(std::uint32_t handle);

  // The top-level windows in Z order, topmost first: creation order, newest on top, since nothing
  // restacks them yet.
  [[nodiscard]] const std::vector<std::uint32_t> &z_order() const {
    return z_order_;
  }

  [[nodiscard]] std::uint32_t role(WindowRole role) const {
    return roles_.at(static_cast<std::size_t>(role));
  }
  // The previous holder.
  std::uint32_t assign(WindowRole role, std::uint32_t handle) {
    return std::exchange(roles_.at(static_cast<std::size_t>(role)), handle);
  }

private:
  UserHandles &handles_;
  std::map<std::uint32_t, std::uint32_t> by_host_;
  std::array<std::uint32_t, 4> roles_{};
  std::vector<std::uint32_t> z_order_;
};

} // namespace win32guest::user
