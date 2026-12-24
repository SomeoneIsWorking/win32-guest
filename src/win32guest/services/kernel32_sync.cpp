#include "win32guest/services/kernel32_sync.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/leaf.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kTlsOutOfIndexes = 0xffffffff;

// Each returns the new value; `exchange` (InterlockedExchange*) returns the old one.
void interlocked_increment(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.memory().atomic32(call.arg(0)).fetch_add(1) + 1);
}

void interlocked_decrement(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.memory().atomic32(call.arg(0)).fetch_sub(1) - 1);
}

void interlocked_exchange(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.memory().atomic32(call.arg(0)).exchange(call.arg(1)));
}

void interlocked_exchange_add(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.memory().atomic32(call.arg(0)).fetch_add(call.arg(1)));
}

void interlocked_compare_exchange(abi::GuestCall &call, process::Process & /*process*/) {
  std::uint32_t value = call.arg(2);
  static_cast<void>(call.memory().atomic32(call.arg(0)).compare_exchange_strong(value, call.arg(1)));
  call.ret(value);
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

// A new index starts at 0 in every thread, though a freed one may have left values behind.
void tls_alloc(abi::GuestCall &call, process::Process &process) {
  const auto index = process.tls().allocate();
  if (index) {
    for (const std::uint32_t teb : process.threads().tebs()) {
      store32(call.memory(), teb + process::TlsIndices::kTebSlots + *index * 4, 0);
    }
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
    process::unlocked_service<interlocked_increment, 1>({"kernel32.dll", "InterlockedIncrement"}),
    process::unlocked_service<interlocked_decrement, 1>({"kernel32.dll", "InterlockedDecrement"}),
    process::unlocked_service<interlocked_exchange, 2>({"kernel32.dll", "InterlockedExchange"}),
    process::unlocked_service<interlocked_exchange_add, 2>({"kernel32.dll", "InterlockedExchangeAdd"}),
    process::unlocked_service<interlocked_compare_exchange, 3>({"kernel32.dll", "InterlockedCompareExchange"}),
    imports::Service{{"kernel32.dll", "InitializeSListHead"}, initialize_slist_head, 1},
    imports::Service{{"kernel32.dll", "InterlockedPushEntrySList"}, interlocked_push_entry_slist, 2},
    imports::Service{{"kernel32.dll", "InterlockedPopEntrySList"}, interlocked_pop_entry_slist, 1},
    imports::Service{{"kernel32.dll", "InterlockedFlushSList"}, interlocked_flush_slist, 1},
    imports::Service{{"kernel32.dll", "QueryDepthSList"}, query_depth_slist, 1},
    imports::Service{{"kernel32.dll", "TlsAlloc"}, tls_alloc, 0},
    imports::Service{{"kernel32.dll", "TlsFree"}, tls_free, 1},
    process::unlocked_service<tls_get_value, 1>({"kernel32.dll", "TlsGetValue"}),
    process::unlocked_service<tls_set_value, 2>({"kernel32.dll", "TlsSetValue"}),
};

} // namespace

std::span<const imports::Service> kernel32_sync() {
  return kServices;
}

} // namespace win32guest::services
