#pragma once

#include "win32guest/kernel/dispatcher.hpp"

#include <atomic>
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
  explicit Mutex(std::optional<std::uint32_t> owner = std::nullopt) : owner_(owner), count_(owner ? 1 : 0) {}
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

// A slim reader/writer lock: one exclusive owner or any number of shared ones.
class SrwLock final : public KernelObject {
public:
  class Exclusive final : public Waitable {
  public:
    explicit Exclusive(SrwLock &lock) : lock_(lock) {}
    [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
      return !lock_.writer_ && lock_.readers_ == 0;
    }
    void acquire(const Held & /*held*/, std::uint32_t thread) override {
      lock_.writer_ = thread;
    }

  private:
    SrwLock &lock_;
  };
  class Shared final : public Waitable {
  public:
    explicit Shared(SrwLock &lock) : lock_(lock) {}
    [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
      return !lock_.writer_;
    }
    void acquire(const Held & /*held*/, std::uint32_t /*thread*/) override {
      ++lock_.readers_;
    }

  private:
    SrwLock &lock_;
  };

  [[nodiscard]] Exclusive &exclusive() {
    return exclusive_;
  }
  [[nodiscard]] Shared &shared() {
    return shared_;
  }
  // False, changing nothing, when `thread` does not hold it exclusively.
  bool release_exclusive(const Held &held, std::uint32_t thread);
  // False, changing nothing, when no thread holds it shared.
  bool release_shared(const Held &held);

private:
  std::optional<std::uint32_t> writer_;
  std::uint32_t readers_ = 0;
  Exclusive exclusive_{*this};
  Shared shared_{*this};
};

// A guest thread as a waitable object: signaled once it has exited. It also counts SuspendThread
// calls; the thread runs guest code only while the count is 0. The count changes under the
// dispatcher lock and may be read without it.
class Thread final : public Waitable {
public:
  // The count's waitable view: signaled while the thread may run.
  class Runnable final : public Waitable {
  public:
    explicit Runnable(const Thread &thread) : thread_(thread) {}
    [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
      return !thread_.suspended();
    }
    void acquire(const Held & /*held*/, std::uint32_t /*thread*/) override {}

  private:
    const Thread &thread_;
  };

  Thread(std::uint32_t id, bool suspended) : id_(id), suspend_count_(suspended ? 1 : 0) {}

  [[nodiscard]] std::uint32_t id() const {
    return id_;
  }
  void exit(const Held & /*held*/, std::uint32_t code) {
    exit_code_ = code;
  }
  [[nodiscard]] std::optional<std::uint32_t> exit_code(const Held & /*held*/) const {
    return exit_code_;
  }
  // SuspendThread and ResumeThread: the count before the change.
  std::uint32_t suspend(const Held & /*held*/) {
    return suspend_count_.fetch_add(1);
  }
  std::uint32_t resume(const Held &held);
  [[nodiscard]] bool suspended() const {
    return suspend_count_.load() != 0;
  }
  [[nodiscard]] Runnable &runnable() {
    return runnable_;
  }
  [[nodiscard]] bool signaled(const Held & /*held*/, std::uint32_t /*thread*/) const override {
    return exit_code_.has_value();
  }
  void acquire(const Held & /*held*/, std::uint32_t /*thread*/) override {}

private:
  std::uint32_t id_;
  std::atomic<std::uint32_t> suspend_count_;
  std::optional<std::uint32_t> exit_code_;
  Runnable runnable_{*this};
};

} // namespace win32guest::kernel
