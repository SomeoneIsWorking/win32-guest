#include "win32guest/process/guest_lock.hpp"

namespace win32guest::process {

void GuestLock::lock() {
  const bool logged = turns_.on();
  if (logged) {
    TurnLog::requested();
  }
  {
    std::unique_lock guard(mutex_);
    const std::uint64_t ticket = next_ticket_++;
    turn_.wait(guard, [&] {
      return serving_ == ticket;
    });
  }
  if (logged) {
    turns_.granted();
  }
}

void GuestLock::unlock() {
  {
    const std::lock_guard guard(mutex_);
    if (turns_.on()) {
      turns_.released(next_ticket_ != serving_ + 1);
    }
    ++serving_;
  }
  turn_.notify_all();
}

bool GuestLock::yield() {
  {
    const std::lock_guard guard(mutex_);
    if (next_ticket_ == serving_ + 1) {
      return false;
    }
  }
  unlock();
  lock();
  return true;
}

} // namespace win32guest::process
