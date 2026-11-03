#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace win32guest::user {

// Anything a USER handle (HWND, HICON, HCURSOR) names.
class UserObject {
public:
  UserObject() = default;
  UserObject(const UserObject &) = delete;
  UserObject &operator=(const UserObject &) = delete;
  UserObject(UserObject &&) = delete;
  UserObject &operator=(UserObject &&) = delete;
  virtual ~UserObject() = default;
};

// The process's USER handles, a namespace apart from kernel handles. Used under the guest lock.
class UserHandles {
public:
  std::uint32_t insert(std::shared_ptr<UserObject> object);
  // Null for a removed or unknown handle.
  [[nodiscard]] std::shared_ptr<UserObject> object(std::uint32_t handle) const;
  template <class T> [[nodiscard]] std::shared_ptr<T> get(std::uint32_t handle) const {
    return std::dynamic_pointer_cast<T>(object(handle));
  }
  bool remove(std::uint32_t handle);

private:
  static constexpr std::uint32_t kFirstHandle = 0x00010010;
  static constexpr std::uint32_t kHandleStride = 4;

  std::uint32_t next_ = kFirstHandle;
  std::unordered_map<std::uint32_t, std::shared_ptr<UserObject>> objects_;
};

} // namespace win32guest::user
