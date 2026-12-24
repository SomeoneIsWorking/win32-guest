#pragma once

#include "win32guest/process/turn_log.hpp"

#include <mutex>

namespace win32guest::process {

// The one lock a guest thread holds while it runs a host service or an override, so process state needs
// no other guarding. Guest code runs without it. Whoever is running when it is free takes it, with no
// wait for a sleeping thread to wake: a service is short.
class GuestLock {
public:
  void lock();
  void unlock();
  // Lets another thread take the lock and the host processor first.
  void yield();

  // LUCENT_DEBUG=sched: the lock's turns, and the notes that name each thread and its releases.
  [[nodiscard]] TurnLog &turns() {
    return turns_;
  }

  // The lock released for a blocking host wait, and taken again when it ends.
  class Released {
  public:
    explicit Released(GuestLock &lock) : lock_(lock) {
      lock_.unlock();
    }
    ~Released() {
      lock_.lock();
    }
    Released(const Released &) = delete;
    Released &operator=(const Released &) = delete;
    Released(Released &&) = delete;
    Released &operator=(Released &&) = delete;

  private:
    GuestLock &lock_;
  };

private:
  std::mutex mutex_;
  TurnLog turns_;
};

} // namespace win32guest::process
