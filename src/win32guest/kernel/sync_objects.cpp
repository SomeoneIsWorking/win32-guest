#include "win32guest/kernel/sync_objects.hpp"

namespace win32guest::kernel {

bool Mutex::release(const Held & /*held*/, std::uint32_t thread) {
  if (owner_ != thread) {
    return false;
  }
  if (--count_ == 0) {
    owner_.reset();
  }
  return true;
}

std::optional<std::int32_t> Semaphore::release(const Held & /*held*/, std::int32_t count) {
  if (count <= 0 || count > maximum_ - count_) {
    return std::nullopt;
  }
  const std::int32_t previous = count_;
  count_ += count;
  return previous;
}

} // namespace win32guest::kernel
