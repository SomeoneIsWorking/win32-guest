#include "win32guest/services/kernel32_sync.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>

namespace win32guest::services {
namespace {

// CRITICAL_SECTION fields.
constexpr std::uint32_t kLockCount = 0x04;
constexpr std::uint32_t kRecursionCount = 0x08;
constexpr std::uint32_t kOwningThread = 0x0c;
constexpr std::uint32_t kSpinCount = 0x14;
constexpr std::uint32_t kCriticalSectionBytes = 0x18;
constexpr std::uint32_t kTlsOutOfIndexes = 0xffffffff;
constexpr std::uint32_t kErrorInvalidParameter = 87;

void init_critical_section(abi::GuestCall &call, std::uint32_t section, std::uint32_t spin_count) {
  const std::vector<std::uint8_t> zeros(kCriticalSectionBytes, 0);
  if (!call.memory().write(section, zeros)) {
    throw std::runtime_error("CRITICAL_SECTION is unmapped");
  }
  store32(call.memory(), section + kLockCount, 0xffffffff);
  store32(call.memory(), section + kSpinCount, spin_count);
}

void initialize_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  init_critical_section(call, call.arg(0), 0);
  call.ret(0);
}

void initialize_critical_section_and_spin_count(abi::GuestCall &call, process::Process & /*process*/) {
  init_critical_section(call, call.arg(0), call.arg(1));
  call.ret(1);
}

void initialize_critical_section_ex(abi::GuestCall &call, process::Process & /*process*/) {
  init_critical_section(call, call.arg(0), call.arg(1));
  call.ret(1);
}

// One guest thread runs at a time and none blocks yet, so a section held by another thread is a
// state this layer cannot reach; it refuses rather than pretend to wait.
bool try_enter(abi::GuestCall &call, std::uint32_t section) {
  const std::uint32_t self = call.thread_id();
  const std::uint32_t owner = load32(call.memory(), section + kOwningThread);
  const std::uint32_t recursion = load32(call.memory(), section + kRecursionCount);
  if (recursion != 0 && owner != self) {
    return false;
  }
  store32(call.memory(), section + kOwningThread, self);
  store32(call.memory(), section + kRecursionCount, recursion + 1);
  store32(call.memory(), section + kLockCount, load32(call.memory(), section + kLockCount) + 1);
  return true;
}

void enter_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  if (!try_enter(call, call.arg(0))) {
    throw std::runtime_error(std::format("critical section {:#010x} is held by thread {:#x}",
                                         call.arg(0),
                                         load32(call.memory(), call.arg(0) + kOwningThread)));
  }
  call.ret(0);
}

void try_enter_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(try_enter(call, call.arg(0)) ? 1 : 0);
}

void leave_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t section = call.arg(0);
  const std::uint32_t recursion = load32(call.memory(), section + kRecursionCount);
  if (recursion == 0 || load32(call.memory(), section + kOwningThread) != call.thread_id()) {
    throw std::runtime_error(std::format("LeaveCriticalSection({:#010x}) by a thread that does not own it", section));
  }
  store32(call.memory(), section + kRecursionCount, recursion - 1);
  store32(call.memory(), section + kLockCount, load32(call.memory(), section + kLockCount) - 1);
  if (recursion == 1) {
    store32(call.memory(), section + kOwningThread, 0);
  }
  call.ret(0);
}

void delete_critical_section(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

void set_critical_section_spin_count(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t section = call.arg(0);
  const std::uint32_t old = load32(call.memory(), section + kSpinCount);
  store32(call.memory(), section + kSpinCount, call.arg(1));
  call.ret(old);
}

// An SRWLOCK word: 0 when free, kSrwExclusive when held exclusively, else kSrwShared per reader.
// Like a critical section, a lock another thread holds cannot be reached while one thread runs.
constexpr std::uint32_t kSrwExclusive = 1;
constexpr std::uint32_t kSrwShared = 2;

void initialize_srw_lock(abi::GuestCall &call, process::Process & /*process*/) {
  store32(call.memory(), call.arg(0), 0);
  call.ret(0);
}

void acquire_srw_lock_exclusive(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t lock = call.arg(0);
  if (load32(call.memory(), lock) != 0) {
    throw std::runtime_error(std::format("SRW lock {:#010x} is already held", lock));
  }
  store32(call.memory(), lock, kSrwExclusive);
  call.ret(0);
}

void release_srw_lock_exclusive(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t lock = call.arg(0);
  if (load32(call.memory(), lock) != kSrwExclusive) {
    throw std::runtime_error(std::format("ReleaseSRWLockExclusive({:#010x}) of a lock not held exclusively", lock));
  }
  store32(call.memory(), lock, 0);
  call.ret(0);
}

void acquire_srw_lock_shared(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t lock = call.arg(0);
  const std::uint32_t value = load32(call.memory(), lock);
  if (value == kSrwExclusive) {
    throw std::runtime_error(std::format("SRW lock {:#010x} is held exclusively", lock));
  }
  store32(call.memory(), lock, value + kSrwShared);
  call.ret(0);
}

void release_srw_lock_shared(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t lock = call.arg(0);
  const std::uint32_t value = load32(call.memory(), lock);
  if (value == 0 || value == kSrwExclusive) {
    throw std::runtime_error(std::format("ReleaseSRWLockShared({:#010x}) of a lock not held shared", lock));
  }
  store32(call.memory(), lock, value - kSrwShared);
  call.ret(0);
}

// Each returns the new value; `exchange` (InterlockedExchange*) returns the old one.
void interlocked_increment(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t value = load32(call.memory(), call.arg(0)) + 1;
  store32(call.memory(), call.arg(0), value);
  call.ret(value);
}

void interlocked_decrement(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t value = load32(call.memory(), call.arg(0)) - 1;
  store32(call.memory(), call.arg(0), value);
  call.ret(value);
}

void interlocked_exchange(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t old = load32(call.memory(), call.arg(0));
  store32(call.memory(), call.arg(0), call.arg(1));
  call.ret(old);
}

void interlocked_exchange_add(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t old = load32(call.memory(), call.arg(0));
  store32(call.memory(), call.arg(0), old + call.arg(1));
  call.ret(old);
}

void interlocked_compare_exchange(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t old = load32(call.memory(), call.arg(0));
  if (old == call.arg(2)) {
    store32(call.memory(), call.arg(0), call.arg(1));
  }
  call.ret(old);
}

// SLIST_HEADER on x86: the first entry, then a 16-bit depth and a 16-bit sequence number.
struct SList {
  std::uint32_t first;
  std::uint16_t depth;
  std::uint16_t sequence;
};

SList load_slist(abi::GuestCall &call) {
  const std::uint32_t header = call.arg(0);
  const std::uint32_t counts = load32(call.memory(), header + 4);
  return {load32(call.memory(), header), static_cast<std::uint16_t>(counts), static_cast<std::uint16_t>(counts >> 16)};
}

void store_slist(abi::GuestCall &call, const SList &list) {
  store32(call.memory(), call.arg(0), list.first);
  store32(call.memory(), call.arg(0) + 4, list.depth | (static_cast<std::uint32_t>(list.sequence) << 16));
}

void initialize_slist_head(abi::GuestCall &call, process::Process & /*process*/) {
  store_slist(call, {});
  call.ret(0);
}

// The push and pop functions return the previous first entry.
void interlocked_push_entry_slist(abi::GuestCall &call, process::Process & /*process*/) {
  SList list = load_slist(call);
  const std::uint32_t previous = list.first;
  store32(call.memory(), call.arg(1), previous);
  list.first = call.arg(1);
  ++list.depth;
  ++list.sequence;
  store_slist(call, list);
  call.ret(previous);
}

void interlocked_pop_entry_slist(abi::GuestCall &call, process::Process & /*process*/) {
  SList list = load_slist(call);
  const std::uint32_t entry = list.first;
  if (entry != 0) {
    list.first = load32(call.memory(), entry);
    --list.depth;
    ++list.sequence;
    store_slist(call, list);
  }
  call.ret(entry);
}

void interlocked_flush_slist(abi::GuestCall &call, process::Process & /*process*/) {
  SList list = load_slist(call);
  const std::uint32_t entries = list.first;
  list.first = 0;
  list.depth = 0;
  store_slist(call, list);
  call.ret(entries);
}

void query_depth_slist(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(load_slist(call).depth);
}

std::uint32_t tls_slot(abi::GuestCall &call, std::uint32_t index) {
  return call.cpu().fs_base + process::TlsIndices::kTebSlots + index * 4;
}

void tls_alloc(abi::GuestCall &call, process::Process &process) {
  const auto index = process.tls().allocate();
  if (index) {
    store32(call.memory(), tls_slot(call, *index), 0);
  }
  call.ret(index.value_or(kTlsOutOfIndexes));
}

void tls_free(abi::GuestCall &call, process::Process &process) {
  call.ret(process.tls().free(call.arg(0)) ? 1 : 0);
}

void tls_get_value(abi::GuestCall &call, process::Process &process) {
  if (!process.tls().allocated(call.arg(0))) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  call.set_last_error(0);
  call.ret(load32(call.memory(), tls_slot(call, call.arg(0))));
}

void tls_set_value(abi::GuestCall &call, process::Process &process) {
  if (!process.tls().allocated(call.arg(0))) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  store32(call.memory(), tls_slot(call, call.arg(0)), call.arg(1));
  call.ret(1);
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
    imports::Service{{"kernel32.dll", "InterlockedIncrement"}, interlocked_increment, 1},
    imports::Service{{"kernel32.dll", "InterlockedDecrement"}, interlocked_decrement, 1},
    imports::Service{{"kernel32.dll", "InterlockedExchange"}, interlocked_exchange, 2},
    imports::Service{{"kernel32.dll", "InterlockedExchangeAdd"}, interlocked_exchange_add, 2},
    imports::Service{{"kernel32.dll", "InterlockedCompareExchange"}, interlocked_compare_exchange, 3},
    imports::Service{{"kernel32.dll", "InitializeSListHead"}, initialize_slist_head, 1},
    imports::Service{{"kernel32.dll", "InterlockedPushEntrySList"}, interlocked_push_entry_slist, 2},
    imports::Service{{"kernel32.dll", "InterlockedPopEntrySList"}, interlocked_pop_entry_slist, 1},
    imports::Service{{"kernel32.dll", "InterlockedFlushSList"}, interlocked_flush_slist, 1},
    imports::Service{{"kernel32.dll", "QueryDepthSList"}, query_depth_slist, 1},
    imports::Service{{"kernel32.dll", "TlsAlloc"}, tls_alloc, 0},
    imports::Service{{"kernel32.dll", "TlsFree"}, tls_free, 1},
    imports::Service{{"kernel32.dll", "TlsGetValue"}, tls_get_value, 1},
    imports::Service{{"kernel32.dll", "TlsSetValue"}, tls_set_value, 2},
};

} // namespace

std::span<const imports::Service> kernel32_sync() {
  return kServices;
}

} // namespace win32guest::services
