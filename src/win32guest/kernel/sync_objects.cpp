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

std::uint32_t Thread::resume(const Held & /*held*/) {
  const std::uint32_t previous = suspend_count_.load();
  if (previous > 0) {
    suspend_count_.store(previous - 1);
  }
  return previous;
}

bool SrwLock::release_exclusive(const Held & /*held*/, std::uint32_t thread) {
  if (writer_ != thread) {
    return false;
  }
  writer_.reset();
  return true;
}

bool SrwLock::release_shared(const Held & /*held*/) {
  if (readers_ == 0) {
    return false;
  }
  --readers_;
  return true;
}

} // namespace win32guest::kernel
