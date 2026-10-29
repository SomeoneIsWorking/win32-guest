#pragma once

#include "win32guest/kernel/dispatcher.hpp"

#include <cstdint>
#include <optional>

namespace win32guest::kernel {

class Event final : public Waitable {
public:
  Event(bool manual_reset, bool signaled) : manual_reset_(manual_reset), signaled_(signaled) {}
  void set(const Held & /*held*/) {
    signaled_ = true;
  }
  void reset(const Held & /*held*/) {
    signaled_ = false;
  }
  [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
    return signaled_;
  }
  void acquire(const Held & /*held*/, std::uint32_t /*thread*/) override {
    signaled_ = signaled_ && manual_reset_;
  }

private:
  bool manual_reset_;
  bool signaled_;
};

// Recursive: the owning thread may acquire it again, and must release it as many times.
class Mutex final : public Waitable {
public:
  explicit Mutex(std::optional<std::uint32_t> owner) : owner_(owner), count_(owner ? 1 : 0) {}
  // False when `thread` does not own it.
  bool release(const Held &held, std::uint32_t thread);
  [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t thread) const override {
    return !owner_ || *owner_ == thread;
  }
  void acquire(const Held & /*held*/, std::uint32_t thread) override {
    owner_ = thread;
    ++count_;
  }

private:
  std::optional<std::uint32_t> owner_;
  std::uint32_t count_;
};

class Semaphore final : public Waitable {
public:
  struct Counts {
    std::int32_t initial;
    std::int32_t maximum;
  };
  explicit Semaphore(Counts counts) : count_(counts.initial), maximum_(counts.maximum) {}
  // The count before the release; empty, with nothing changed, when it would pass the maximum.
  std::optional<std::int32_t> release(const Held &held, std::int32_t count);
  [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
    return count_ > 0;
  }
  void acquire(const Held & /*held*/, std::uint32_t /*thread*/) override {
    --count_;
  }

private:
  std::int32_t count_;
  std::int32_t maximum_;
};

} // namespace win32guest::kernel
