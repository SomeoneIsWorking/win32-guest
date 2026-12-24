#include "win32guest/services/kernel32_locks.hpp"

#include "win32guest/process/leaf.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/critical_section.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>

namespace win32guest::services {
namespace {

// Takes `object` for the calling thread, waiting with the guest lock released only when another
// thread holds it.
void acquire(abi::GuestCall &call, process::Process &process, kernel::Waitable &object) {
  const std::uint32_t self = call.thread_id();
  const bool taken = process.dispatcher().change(object, [&](const kernel::Held &held) {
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

CriticalSection section_at(const abi::GuestCall &call) {
  if (const auto section = CriticalSection::at(call.memory(), call.arg(0))) {
    return *section;
  }
  throw std::runtime_error(std::format("the CRITICAL_SECTION at {:#010x} is unmapped or misaligned", call.arg(0)));
}

void init_critical_section(abi::GuestCall &call, process::Process &process, std::uint32_t spin_count) {
  section_at(call).initialize(spin_count);
  process.critical_sections().reset(call.arg(0));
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

// What the threads waiting for the section of this call wait on: an event one of them resets.
std::shared_ptr<kernel::Event> came_free(const abi::GuestCall &call, process::Process &process) {
  return process.critical_sections().at(call.arg(0), false, false);
}

void enter_critical_section(abi::GuestCall &call, process::Process &process) {
  const CriticalSection section = section_at(call);
  const std::uint32_t self = call.thread_id();
  call.ret(0);
  if (section.try_enter(self)) {
    return;
  }
  const std::shared_ptr<kernel::Event> event = came_free(call, process);
  const std::array<kernel::Waitable *, 1> objects{event.get()};
  section.add_waiter();
  while (!section.enter_waiting(self)) {
    if (!process.wait({.objects = objects, .all = false, .timeout = std::nullopt, .thread = self})) {
      section.remove_waiter(); // the process is ending
      return;
    }
  }
}

void try_enter_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(section_at(call).try_enter(call.thread_id()) ? 1 : 0);
}

void leave_critical_section(abi::GuestCall &call, process::Process &process) {
  const CriticalSection section = section_at(call);
  if (!section.owned_by(call.thread_id())) {
    throw std::runtime_error(
        std::format("LeaveCriticalSection({:#010x}) by a thread that does not own it", call.arg(0)));
  }
  if (section.leave()) {
    const std::shared_ptr<kernel::Event> event = came_free(call, process);
    process.dispatcher().change(*event, [&](const kernel::Held &held) {
      event->set(held);
    });
  }
  call.ret(0);
}

// EnterCriticalSection and LeaveCriticalSection with no thread to wait for or to wake.
template <bool Enter> int critical_section_leaf(X86pCpu *cpu) {
  const memory::AddressSpace &memory = process::GuestThread::running(*cpu).process().memory();
  const std::optional<std::uint32_t> address = memory.read32(cpu->reg[kX86pEsp] + 4);
  const std::optional<std::uint32_t> self = memory.read32(cpu->fs_base + abi::kTebThreadId);
  const auto section = address ? CriticalSection::at(memory, *address) : std::nullopt;
  if (!section || !self) {
    return 0;
  }
  if (!(Enter ? section->try_enter(*self) : section->owned_by(*self) && section->leave_quietly())) {
    return 0;
  }
  cpu->reg[kX86pEax] = 0;
  cpu->reg[kX86pEsp] += 8;
  return 1;
}

// The INIT_ONCE word: its low two bits are the state, the rest the context a completed
// initialisation stored.
constexpr std::uint32_t kInitOnceStateMask = 0x3;
constexpr std::uint32_t kInitOnceDone = 0x2;

// (INIT_ONCE, callback, parameter, context out). The first caller runs callback(INIT_ONCE,
// parameter, context) holding the INIT_ONCE's gate, so later callers wait for it; a callback that
// fails leaves the INIT_ONCE for the next caller to try.
void init_once_execute_once(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t once = call.arg(0);
  const std::uint32_t callback = call.arg(1);
  const std::uint32_t parameter = call.arg(2);
  const std::uint32_t context_out = call.arg(3);
  const std::uint32_t self = call.thread_id();
  const auto gate = process.init_onces().at(once);
  acquire(call, process, *gate);
  std::uint32_t word = load32(call.memory(), once);
  bool done = (word & kInitOnceStateMask) == kInitOnceDone;
  if (!done) {
    process::GuestThread &guest = process.threads().running(self);
    const process::GuestThread::StackBlock context(guest, std::array<std::uint8_t, 4>{});
    done = guest.call(callback, std::array{once, parameter, context.address()}) != 0;
    if (done) {
      word = (load32(call.memory(), context.address()) & ~kInitOnceStateMask) | kInitOnceDone;
      store32(call.memory(), once, word);
    }
  }
  static_cast<void>(process.dispatcher().change([&](const kernel::Held &held) {
    return gate->release(held, self);
  }));
  if (done && context_out != 0) {
    store32(call.memory(), context_out, word & ~kInitOnceStateMask);
  }
  call.ret(done ? 1 : 0);
}

void delete_critical_section(abi::GuestCall &call, process::Process &process) {
  process.critical_sections().reset(call.arg(0));
  call.ret(0);
}

void set_critical_section_spin_count(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(section_at(call).exchange_spin_count(call.arg(1)));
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
    imports::Service{
        {"kernel32.dll", "EnterCriticalSection"}, enter_critical_section, 1, false, critical_section_leaf<true>},
    imports::Service{{"kernel32.dll", "InitOnceExecuteOnce"}, init_once_execute_once, 4},
    process::unlocked_service<try_enter_critical_section, 1>({"kernel32.dll", "TryEnterCriticalSection"}),
    imports::Service{
        {"kernel32.dll", "LeaveCriticalSection"}, leave_critical_section, 1, false, critical_section_leaf<false>},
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
