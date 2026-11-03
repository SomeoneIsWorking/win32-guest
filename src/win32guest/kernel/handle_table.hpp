#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace win32guest::kernel {

// GetCurrentProcess and GetCurrentThread.
inline constexpr std::uint32_t kCurrentProcessHandle = 0xffffffff;
inline constexpr std::uint32_t kCurrentThreadHandle = 0xfffffffe;

// What OpenProcess of this process's own ID opens.
class CurrentProcess final : public KernelObject {};

// The process's handles. A handle is a multiple of four, never 0 and never a pseudo-handle, and
// keeps its object alive until it is closed.
class HandleTable {
public:
  std::uint32_t insert(std::shared_ptr<KernelObject> object);
  // The object a handle names; null for a closed or unknown handle.
  [[nodiscard]] std::shared_ptr<KernelObject> object(std::uint32_t handle) const;
  template <class T> [[nodiscard]] std::shared_ptr<T> get(std::uint32_t handle) const {
    return std::dynamic_pointer_cast<T>(object(handle));
  }
  // False when the handle is not open; closing a pseudo-handle does nothing and succeeds.
  bool close(std::uint32_t handle);
  // The pseudo-handle or an opened handle to this process.
  [[nodiscard]] bool names_current_process(std::uint32_t handle) const;

private:
  static constexpr std::uint32_t kFirstHandle = 0x40;
  static constexpr std::uint32_t kHandleStride = 4;

  mutable std::mutex mutex_;
  std::uint32_t next_ = kFirstHandle;
  std::unordered_map<std::uint32_t, std::shared_ptr<KernelObject>> objects_;
};

} // namespace win32guest::kernel
