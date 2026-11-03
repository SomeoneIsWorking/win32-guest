#include "win32guest/services/kernel32_locks.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

// CRITICAL_SECTION fields; the host Mutex at the section's address owns the state, and these are
// kept as Windows shows them for guest code that reads them.
constexpr std::uint32_t kLockCount = 0x04;
constexpr std::uint32_t kRecursionCount = 0x08;
constexpr std::uint32_t kOwningThread = 0x0c;
constexpr std::uint32_t kSpinCount = 0x14;
constexpr std::uint32_t kCriticalSectionBytes = 0x18;

// Takes `object` for the calling thread, waiting with the guest lock released only when another
// thread holds it.
void acquire(abi::GuestCall &call, process::Process &process, kernel::Waitable &object) {
  const std::uint32_t self = call.thread_id();
  const bool taken = process.dispatcher().change([&](const kernel::Held &held) {
    if (!object.signaled(held, self)) {
      return false;
    }
    object.acquire(held, self);
    return true;
  });
  if (!taken) {
    const std::array<kernel::Waitable *, 1> objects{&object};
    static_cast<void>(process.wait({.objects = objects, .all = false, .timeout = std::nullopt, .thread = self}));
  }
}

bool try_acquire(abi::GuestCall &call, process::Process &process, kernel::Waitable &object) {
  const std::uint32_t self = call.thread_id();
  return process.dispatcher().change([&](const kernel::Held &held) {
    if (!object.signaled(held, self)) {
      return false;
    }
    object.acquire(held, self);
    return true;
  });
}

void init_critical_section(abi::GuestCall &call, process::Process &process, std::uint32_t spin_count) {
  const std::uint32_t section = call.arg(0);
  const std::vector<std::uint8_t> zeros(kCriticalSectionBytes, 0);
  if (!call.memory().write(section, zeros)) {
    throw std::runtime_error("CRITICAL_SECTION is unmapped");
  }
  store32(call.memory(), section + kLockCount, 0xffffffff);
  store32(call.memory(), section + kSpinCount, spin_count);
  process.critical_sections().reset(section);
}

void initialize_critical_section(abi::GuestCall &call, process::Process &process) {
  init_critical_section(call, process, 0);
  call.ret(0);
}

void initialize_critical_section_and_spin_count(abi::GuestCall &call, process::Process &process) {
  init_critical_section(call, process, call.arg(1));
  call.ret(1);
}

void initialize_critical_section_ex(abi::GuestCall &call, process::Process &process) {
  init_critical_section(call, process, call.arg(1));
  call.ret(1);
}

void show_entered(abi::GuestCall &call, std::uint32_t section) {
  const std::uint32_t self = call.thread_id();
  const bool again = load32(call.memory(), section + kOwningThread) == self;
  const std::uint32_t recursion = again ? load32(call.memory(), section + kRecursionCount) + 1 : 1;
  store32(call.memory(), section + kOwningThread, self);
  store32(call.memory(), section + kRecursionCount, recursion);
  store32(call.memory(), section + kLockCount, recursion - 1);
}

void enter_critical_section(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t section = call.arg(0);
  acquire(call, process, *process.critical_sections().at(section));
  show_entered(call, section);
  call.ret(0);
}

void try_enter_critical_section(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t section = call.arg(0);
  const bool entered = try_acquire(call, process, *process.critical_sections().at(section));
  if (entered) {
    show_entered(call, section);
  }
  call.ret(entered ? 1 : 0);
}

void leave_critical_section(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t section = call.arg(0);
  const auto mutex = process.critical_sections().at(section);
  const std::uint32_t self = call.thread_id();
  if (!process.dispatcher().change([&](const kernel::Held &held) {
        return mutex->release(held, self);
      })) {
    throw std::runtime_error(std::format("LeaveCriticalSection({:#010x}) by a thread that does not own it", section));
  }
  const std::uint32_t recursion = load32(call.memory(), section + kRecursionCount) - 1;
  store32(call.memory(), section + kRecursionCount, recursion);
  store32(call.memory(), section + kLockCount, recursion - 1);
  if (recursion == 0) {
    store32(call.memory(), section + kOwningThread, 0);
  }
  call.ret(0);
}

void delete_critical_section(abi::GuestCall &call, process::Process &process) {
  process.critical_sections().reset(call.arg(0));
  call.ret(0);
}

void set_critical_section_spin_count(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t section = call.arg(0);
  const std::uint32_t old = load32(call.memory(), section + kSpinCount);
  store32(call.memory(), section + kSpinCount, call.arg(1));
  call.ret(old);
}

// An SRWLOCK is all zero when free (SRWLOCK_INIT), so its host lock is made on first use.
void initialize_srw_lock(abi::GuestCall &call, process::Process &process) {
  store32(call.memory(), call.arg(0), 0);
  process.srw_locks().reset(call.arg(0));
  call.ret(0);
}

void acquire_srw_lock_exclusive(abi::GuestCall &call, process::Process &process) {
  acquire(call, process, process.srw_locks().at(call.arg(0))->exclusive());
  call.ret(0);
}

void acquire_srw_lock_shared(abi::GuestCall &call, process::Process &process) {
  acquire(call, process, process.srw_locks().at(call.arg(0))->shared());
  call.ret(0);
}

void release_srw_lock_exclusive(abi::GuestCall &call, process::Process &process) {
  const auto lock = process.srw_locks().at(call.arg(0));
  const std::uint32_t self = call.thread_id();
  if (!process.dispatcher().change([&](const kernel::Held &held) {
        return lock->release_exclusive(held, self);
      })) {
    throw std::runtime_error(
        std::format("ReleaseSRWLockExclusive({:#010x}) of a lock not held exclusively", call.arg(0)));
  }
  call.ret(0);
}

void release_srw_lock_shared(abi::GuestCall &call, process::Process &process) {
  const auto lock = process.srw_locks().at(call.arg(0));
  if (!process.dispatcher().change([&](const kernel::Held &held) {
        return lock->release_shared(held);
      })) {
    throw std::runtime_error(std::format("ReleaseSRWLockShared({:#010x}) of a lock not held shared", call.arg(0)));
  }
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "InitializeCriticalSection"}, initialize_critical_section, 1},
    imports::Service{
        {"kernel32.dll", "InitializeCriticalSectionAndSpinCount"}, initialize_critical_section_and_spin_count, 2},
    imports::Service{{"kernel32.dll", "InitializeCriticalSectionEx"}, initialize_critical_section_ex, 3},
    imports::Service{{"kernel32.dll", "EnterCriticalSection"}, enter_critical_section, 1},
    imports::Service{{"kernel32.dll", "TryEnterCriticalSection"}, try_enter_critical_section, 1},
    imports::Service{{"kernel32.dll", "LeaveCriticalSection"}, leave_critical_section, 1},
    imports::Service{{"kernel32.dll", "DeleteCriticalSection"}, delete_critical_section, 1},
    imports::Service{{"kernel32.dll", "SetCriticalSectionSpinCount"}, set_critical_section_spin_count, 2},
    imports::Service{{"kernel32.dll", "InitializeSRWLock"}, initialize_srw_lock, 1},
    imports::Service{{"kernel32.dll", "AcquireSRWLockExclusive"}, acquire_srw_lock_exclusive, 1},
    imports::Service{{"kernel32.dll", "ReleaseSRWLockExclusive"}, release_srw_lock_exclusive, 1},
    imports::Service{{"kernel32.dll", "AcquireSRWLockShared"}, acquire_srw_lock_shared, 1},
    imports::Service{{"kernel32.dll", "ReleaseSRWLockShared"}, release_srw_lock_shared, 1},
};

} // namespace

std::span<const imports::Service> kernel32_locks() {
  return kServices;
}

} // namespace win32guest::services
