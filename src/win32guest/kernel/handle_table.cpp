#include "win32guest/kernel/handle_table.hpp"

#include <stdexcept>

namespace win32guest::kernel {

std::uint32_t HandleTable::insert(std::shared_ptr<KernelObject> object) {
  const std::lock_guard lock(mutex_);
  if (next_ >= 0xfffffff0) {
    throw std::runtime_error("the guest handle space is exhausted");
  }
  const std::uint32_t handle = next_;
  next_ += kHandleStride;
  objects_.emplace(handle, std::move(object));
  return handle;
}

std::shared_ptr<KernelObject> HandleTable::object(std::uint32_t handle) const {
  const std::lock_guard lock(mutex_);
  const auto found = objects_.find(handle);
  return found == objects_.end() ? nullptr : found->second;
}

bool HandleTable::close(std::uint32_t handle) {
  if (handle == kCurrentProcessHandle || handle == kCurrentThreadHandle) {
    return true;
  }
  const std::lock_guard lock(mutex_);
  return objects_.erase(handle) != 0;
}

bool HandleTable::names_current_process(std::uint32_t handle) const {
  return handle == kCurrentProcessHandle || get<CurrentProcess>(handle) != nullptr;
}

} // namespace win32guest::kernel
