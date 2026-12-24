#include "win32guest/process/guest_lock.hpp"

#include <thread>

namespace win32guest::process {
namespace {

// Tries at a busy lock before sleeping: about a short service's length.
constexpr int kTries = 200;

void pause_processor() {
#if defined(__x86_64__)
  __builtin_ia32_pause();
#elif defined(__aarch64__)
  // YIELD does nothing on most cores; ISB waits about as long as PAUSE.
  __asm__ volatile("isb");
#endif
}

} // namespace

void GuestLock::lock() {
  const bool logged = turns_.on();
  if (logged) {
    TurnLog::requested();
  }
  bool taken = false;
  for (int attempt = 0; attempt < kTries && !taken; ++attempt) {
    taken = mutex_.try_lock();
    if (!taken) {
      pause_processor();
    }
  }
  if (!taken) {
    mutex_.lock();
  }
  if (logged) {
    turns_.granted();
  }
}

void GuestLock::unlock() {
  if (turns_.on()) {
    turns_.released(false);
  }
  mutex_.unlock();
}

void GuestLock::yield() {
  unlock();
  std::this_thread::yield();
  lock();
}

} // namespace win32guest::process
