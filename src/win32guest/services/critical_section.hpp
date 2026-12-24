#pragma once

#include "win32guest/memory/address_space.hpp"

#include <atomic>
#include <cstdint>
#include <optional>

namespace win32guest::services {

// A guest CRITICAL_SECTION, whose own LockCount is the lock, in the form Windows has kept it in since Vista: bit 0 set
// while it is free, bit 1 always set here, and the bits above counting down once for each waiting thread. A thread
// that can take it does so without a host object; the one it waits on belongs to the caller.
class CriticalSection {
public:
  static constexpr std::uint32_t kBytes = 0x18;

  // The section at `address`; empty when it is not all committed, or is misaligned.
  static std::optional<CriticalSection> at(const memory::AddressSpace &memory, std::uint32_t address);

  // InitializeCriticalSection.
  void initialize(std::uint32_t spin_count) const;
  // Takes it for `thread`, which may own it already; false while another thread does.
  [[nodiscard]] bool try_enter(std::uint32_t thread) const;
  // A thread that will wait counts itself first, then waits until enter_waiting() holds, which also uncounts it.
  void add_waiter() const;
  [[nodiscard]] bool enter_waiting(std::uint32_t thread) const;
  void remove_waiter() const;

  [[nodiscard]] bool owned_by(std::uint32_t thread) const;
  // One leave of the owner's: whether the section came free with threads waiting, one of which must be woken.
  [[nodiscard]] bool leave() const;
  // The same when no thread is to be woken; false, with nothing changed, when one is.
  [[nodiscard]] bool leave_quietly() const;

  // SetCriticalSectionSpinCount: the count before. Waits do not spin.
  [[nodiscard]] std::uint32_t exchange_spin_count(std::uint32_t count) const;

private:
  explicit CriticalSection(std::uint32_t *words) : words_(words) {}
  [[nodiscard]] std::atomic_ref<std::uint32_t> word(unsigned index) const {
    return std::atomic_ref(words_[index]);
  }
  void own(std::uint32_t thread) const;
  void disown() const;

  std::uint32_t *words_;
};

} // namespace win32guest::services
