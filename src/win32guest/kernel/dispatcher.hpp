#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace win32guest::kernel {

class Dispatcher;
struct Waiter;

// Proof that the caller holds the dispatcher lock; only the dispatcher makes one.
class Held {
  friend class Dispatcher;
  Held() = default;
};

// A kernel object a guest thread can wait on.
class Waitable : public KernelObject {
public:
  [[nodiscard]] virtual bool signaled(const Held &held, std::uint32_t thread) const = 0;
  // A satisfied wait's effect: an auto-reset event resets, a mutex is owned, a semaphore counts down.
  virtual void acquire(const Held &held, std::uint32_t thread) = 0;

private:
  friend class Dispatcher;
  // The waits in progress that include this object, under the dispatcher lock: a change to it tests
  // only these.
  std::vector<Waiter *> waiters_;
};

// The one lock every waitable object's state changes under, so a wait on several objects sees and
// takes them together, as WaitForMultipleObjects does. A change wakes only the waits it satisfies.
class Dispatcher {
public:
  struct Wait {
    std::span<Waitable *const> objects;
    bool all = false;
    std::optional<std::chrono::milliseconds> timeout; // empty: INFINITE
    std::uint32_t thread = 0;
    // Whether any other guest thread exists that could signal an object.
    bool others_can_signal = false;
  };

  // The index of the object that satisfied the wait (0 when `all`), or empty on timeout or once the
  // dispatcher is stopped. Throws std::runtime_error for an infinite wait nothing else can ever
  // satisfy.
  std::optional<std::size_t> wait(const Wait &wait);
  // Process exit: every wait, current and later, ends unsatisfied.
  void stop();

  // Runs `change` under the lock, then wakes each waiter the change satisfied.
  template <class Change> decltype(auto) change(Change &&change) {
    const std::lock_guard lock(mutex_);
    const Held held;
    const WakeSatisfied wake{*this, held, nullptr};
    return change(held);
  }
  // The same for a change to `object` alone: only the waits that include it are checked, so a
  // change to one critical section does not test every idle thread's wait.
  template <class Change> decltype(auto) change(const Waitable &object, Change &&change) {
    const std::lock_guard lock(mutex_);
    const Held held;
    const WakeSatisfied wake{*this, held, &object};
    return change(held);
  }

private:
  struct WakeSatisfied {
    Dispatcher &dispatcher;
    const Held &held;
    const Waitable *changed; // null: any object may have changed
    ~WakeSatisfied() {
      dispatcher.wake_satisfied(held, changed);
    }
  };

  std::optional<std::size_t> satisfied(const Wait &wait, const Held &held) const;
  void wake_satisfied(const Held &held, const Waitable *changed);

  std::mutex mutex_;
  std::vector<Waiter *> waiters_;
  bool stopped_ = false;
};

// One thread's wait in progress, woken on its own so a change wakes no thread it cannot release.
struct Waiter {
  const Dispatcher::Wait &wait;
  std::condition_variable woken;
};

} // namespace win32guest::kernel
