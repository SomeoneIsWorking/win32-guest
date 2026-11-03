#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>

namespace win32guest::kernel {

class Dispatcher;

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
};

// The one lock every waitable object's state changes under, so a wait on several objects sees and
// takes them together, as WaitForMultipleObjects does.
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

  // Runs `change` under the lock, then wakes every waiter to look again.
  template <class Change> decltype(auto) change(Change &&change) {
    const std::lock_guard lock(mutex_);
    const Notify notify{changed_};
    return change(Held{});
  }

private:
  struct Notify {
    std::condition_variable &changed;
    ~Notify() {
      changed.notify_all();
    }
  };

  std::optional<std::size_t> satisfied(const Wait &wait, const Held &held) const;

  std::mutex mutex_;
  std::condition_variable changed_;
  bool stopped_ = false;
};

} // namespace win32guest::kernel
