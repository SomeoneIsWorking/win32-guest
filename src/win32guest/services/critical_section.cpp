#include "win32guest/services/critical_section.hpp"

#include <algorithm>
#include <span>

namespace win32guest::services {
namespace {

// The structure's words: DebugInfo, then these, then LockSemaphore, which stays 0.
constexpr unsigned kLockCount = 1;
constexpr unsigned kRecursionCount = 2;
constexpr unsigned kOwningThread = 3;
constexpr unsigned kSpinCount = 5;

constexpr std::uint32_t kFree = 1;
constexpr std::uint32_t kWaiter = 4;
constexpr std::uint32_t kUnwaited = 0xffffffff; // free, nobody waiting
constexpr std::uint32_t kOwnedUnwaited = kUnwaited & ~kFree;

} // namespace

std::optional<CriticalSection> CriticalSection::at(const memory::AddressSpace &memory, std::uint32_t address) {
  std::uint32_t *const words = memory.words({address, kBytes});
  return words == nullptr ? std::nullopt : std::optional(CriticalSection(words));
}

void CriticalSection::initialize(std::uint32_t spin_count) const {
  std::ranges::fill(std::span(words_, kBytes / sizeof(std::uint32_t)), 0);
  word(kSpinCount).store(spin_count, std::memory_order_relaxed);
  word(kLockCount).store(kUnwaited, std::memory_order_release);
}

void CriticalSection::own(std::uint32_t thread) const {
  word(kOwningThread).store(thread, std::memory_order_relaxed);
  word(kRecursionCount).store(1, std::memory_order_relaxed);
}

void CriticalSection::disown() const {
  word(kRecursionCount).store(0, std::memory_order_relaxed);
  word(kOwningThread).store(0, std::memory_order_relaxed);
}

bool CriticalSection::owned_by(std::uint32_t thread) const {
  return word(kOwningThread).load(std::memory_order_relaxed) == thread;
}

bool CriticalSection::try_enter(std::uint32_t thread) const {
  if (owned_by(thread)) {
    const std::atomic_ref<std::uint32_t> recursion = word(kRecursionCount);
    recursion.store(recursion.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    return true;
  }
  std::uint32_t count = word(kLockCount).load(std::memory_order_relaxed);
  while ((count & kFree) != 0) {
    if (word(kLockCount)
            .compare_exchange_weak(count, count & ~kFree, std::memory_order_acquire, std::memory_order_relaxed)) {
      own(thread);
      return true;
    }
  }
  return false;
}

void CriticalSection::add_waiter() const {
  word(kLockCount).fetch_sub(kWaiter, std::memory_order_relaxed);
}

void CriticalSection::remove_waiter() const {
  word(kLockCount).fetch_add(kWaiter, std::memory_order_relaxed);
}

bool CriticalSection::enter_waiting(std::uint32_t thread) const {
  std::uint32_t count = word(kLockCount).load(std::memory_order_relaxed);
  while ((count & kFree) != 0) {
    if (word(kLockCount)
            .compare_exchange_weak(
                count, (count & ~kFree) + kWaiter, std::memory_order_acquire, std::memory_order_relaxed)) {
      own(thread);
      return true;
    }
  }
  return false;
}

bool CriticalSection::leave() const {
  const std::uint32_t recursion = word(kRecursionCount).load(std::memory_order_relaxed);
  if (recursion > 1) {
    word(kRecursionCount).store(recursion - 1, std::memory_order_relaxed);
    return false;
  }
  disown();
  return word(kLockCount).fetch_or(kFree, std::memory_order_release) != kOwnedUnwaited;
}

bool CriticalSection::leave_quietly() const {
  const std::uint32_t recursion = word(kRecursionCount).load(std::memory_order_relaxed);
  if (recursion > 1) {
    word(kRecursionCount).store(recursion - 1, std::memory_order_relaxed);
    return true;
  }
  std::uint32_t count = kOwnedUnwaited;
  if (word(kLockCount).load(std::memory_order_relaxed) != count) {
    return false;
  }
  const std::uint32_t thread = word(kOwningThread).load(std::memory_order_relaxed);
  disown();
  if (word(kLockCount)
          .compare_exchange_strong(count, kUnwaited, std::memory_order_release, std::memory_order_relaxed)) {
    return true;
  }
  own(thread); // a thread began to wait meanwhile
  return false;
}

std::uint32_t CriticalSection::exchange_spin_count(std::uint32_t count) const {
  return word(kSpinCount).exchange(count, std::memory_order_relaxed);
}

} // namespace win32guest::services
