#include "win32guest/process/guest_lock.hpp"

#include <thread>

namespace win32guest::process {
namespace {

// Tries at a busy kFirstCome lock before sleeping: about a short service's length.
constexpr int kTries = 200;

} // namespace

void GuestLock::take_free() {
  for (int attempt = 0; attempt < kTries; ++attempt) {
    if (mutex_.try_lock()) {
      return;
    }
#if defined(__x86_64__)
    __builtin_ia32_pause();
#endif
  }
  mutex_.lock();
}

void GuestLock::lock() {
  const bool logged = turns_.on();
  if (logged) {
    TurnLog::requested();
  }
  if (order_ == Order::kFirstCome) {
    take_free();
  } else {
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
  if (order_ == Order::kFirstCome) {
    if (turns_.on()) {
      turns_.released(false);
    }
    mutex_.unlock();
    return;
  }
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
  if (order_ == Order::kFirstCome) {
    unlock();
    std::this_thread::yield();
    lock();
    return true;
  }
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
