#include "win32guest/user/user_handles.hpp"

#include <stdexcept>

namespace win32guest::user {

std::uint32_t UserHandles::insert(std::shared_ptr<UserObject> object) {
  if (next_ >= 0xfffffff0) {
    throw std::runtime_error("the guest USER handle space is exhausted");
  }
  const std::uint32_t handle = next_;
  next_ += kHandleStride;
  objects_.emplace(handle, std::move(object));
  return handle;
}

std::shared_ptr<UserObject> UserHandles::object(std::uint32_t handle) const {
  const auto found = objects_.find(handle);
  return found == objects_.end() ? nullptr : found->second;
}

bool UserHandles::remove(std::uint32_t handle) {
  return objects_.erase(handle) != 0;
}

} // namespace win32guest::user
