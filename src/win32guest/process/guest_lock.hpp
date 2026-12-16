#pragma once

#include "win32guest/process/turn_log.hpp"

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace win32guest::process {

// The one lock a guest thread holds while it runs guest code or a host service, so exactly one guest
// thread executes at a time and process state needs no other guarding. Taken in arrival order, so
// a thread that yields lets every waiting thread run before it continues.
class GuestLock {
public:
  void lock();
  void unlock();
  // Lets every thread already waiting run first; returns at once, false, when none waits.
  bool yield();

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
  std::condition_variable turn_;
  std::uint64_t next_ticket_ = 0;
  std::uint64_t serving_ = 0;
  TurnLog turns_;
};

} // namespace win32guest::process
