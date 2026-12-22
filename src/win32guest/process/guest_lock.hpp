#pragma once

#include "win32guest/process/turn_log.hpp"

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace win32guest::process {

// The one lock a guest thread holds while it runs a host service, and under the JIT while it runs
// guest code too, so process state needs no other guarding.
class GuestLock {
public:
  enum class Order : std::uint8_t {
    // Taken in arrival order, so a thread that yields lets every waiting thread run before it
    // continues: for holders that run guest code.
    kArrival,
    // Whoever is running when it is free takes it, with no wait for a sleeping thread to wake: for
    // holders that run one short service at a time.
    kFirstCome,
  };
  explicit GuestLock(Order order) : order_(order) {}

  void lock();
  void unlock();
  // Lets every thread already waiting run first; returns at once, false, when none waits. At
  // kFirstCome it gives up the host processor instead.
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
  void take_free();

  const Order order_;
  std::mutex mutex_; // guards the tickets; at kFirstCome it is the lock itself
  std::condition_variable turn_;
  std::uint64_t next_ticket_ = 0;
  std::uint64_t serving_ = 0;
  TurnLog turns_;
};

} // namespace win32guest::process
