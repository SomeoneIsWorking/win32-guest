#include "win32guest/services/kernel32_heap.hpp"

#include "win32guest/process/process.hpp"

#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kHeapZeroMemory = 0x08;
constexpr std::uint32_t kHeapReallocInPlaceOnly = 0x10;
constexpr std::uint32_t kLocalZeroInit = 0x40;
constexpr std::uint32_t kErrorNotEnoughMemory = 8;
constexpr std::uint32_t kErrorInvalidHandle = 6;

void heap_create(abi::GuestCall &call, process::Process &process) {
  call.ret(process.heaps().create());
}

void heap_destroy(abi::GuestCall &call, process::Process &process) {
  call.ret(process.heaps().destroy(call.arg(0)) ? 1 : 0);
}

void get_process_heap(abi::GuestCall &call, process::Process &process) {
  call.ret(process.heaps().process_heap());
}

void heap_alloc(abi::GuestCall &call, process::Process &process) {
  const auto block = process.heaps().allocate(call.arg(0), call.arg(2), (call.arg(1) & kHeapZeroMemory) != 0);
  if (!block) {
    call.set_last_error(kErrorNotEnoughMemory);
  }
  call.ret(block.value_or(0));
}

void heap_free(abi::GuestCall &call, process::Process &process) {
  const bool freed = call.arg(2) == 0 || process.heaps().free(call.arg(0), call.arg(2));
  if (!freed) {
    call.set_last_error(kErrorInvalidHandle);
  }
  call.ret(freed ? 1 : 0);
}

void heap_re_alloc(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t flags = call.arg(1);
  memory::GuestHeaps &heaps = process.heaps();
  std::optional<std::uint32_t> block;
  if ((flags & kHeapReallocInPlaceOnly) != 0) {
    const auto size = heaps.size(call.arg(0), call.arg(2));
    block = size && call.arg(3) <= *size
                ? heaps.reallocate(call.arg(0), call.arg(2), call.arg(3), (flags & kHeapZeroMemory) != 0)
                : std::nullopt;
  } else {
    block = heaps.reallocate(call.arg(0), call.arg(2), call.arg(3), (flags & kHeapZeroMemory) != 0);
  }
  if (!block) {
    call.set_last_error(kErrorNotEnoughMemory);
  }
  call.ret(block.value_or(0));
}

void heap_size(abi::GuestCall &call, process::Process &process) {
  call.ret(process.heaps().size(call.arg(0), call.arg(2)).value_or(0xffffffff));
}

void heap_validate(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(1);
}

void heap_set_information(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(1);
}

// LocalAlloc and GlobalAlloc: every block is fixed, so a moveable handle is its own pointer.
void local_alloc(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  const auto block = heaps.allocate(heaps.process_heap(), call.arg(1), (call.arg(0) & kLocalZeroInit) != 0);
  if (!block) {
    call.set_last_error(kErrorNotEnoughMemory);
  }
  call.ret(block.value_or(0));
}

void local_free(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  const bool freed = call.arg(0) == 0 || heaps.free(heaps.process_heap(), call.arg(0));
  if (!freed) {
    call.set_last_error(kErrorInvalidHandle);
  }
  call.ret(freed ? 0 : call.arg(0));
}

void local_lock(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0));
}

void local_unlock(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "HeapCreate"}, heap_create, 3},
    imports::Service{{"kernel32.dll", "HeapDestroy"}, heap_destroy, 1},
    imports::Service{{"kernel32.dll", "GetProcessHeap"}, get_process_heap, 0},
    imports::Service{{"kernel32.dll", "HeapAlloc"}, heap_alloc, 3},
    imports::Service{{"kernel32.dll", "HeapFree"}, heap_free, 3},
    imports::Service{{"kernel32.dll", "HeapReAlloc"}, heap_re_alloc, 4},
    imports::Service{{"kernel32.dll", "HeapSize"}, heap_size, 3},
    imports::Service{{"kernel32.dll", "HeapValidate"}, heap_validate, 3},
    imports::Service{{"kernel32.dll", "HeapSetInformation"}, heap_set_information, 4},
    imports::Service{{"kernel32.dll", "LocalAlloc"}, local_alloc, 2},
    imports::Service{{"kernel32.dll", "LocalFree"}, local_free, 1},
    imports::Service{{"kernel32.dll", "LocalLock"}, local_lock, 1},
    imports::Service{{"kernel32.dll", "LocalUnlock"}, local_unlock, 1},
    imports::Service{{"kernel32.dll", "GlobalAlloc"}, local_alloc, 2},
    imports::Service{{"kernel32.dll", "GlobalFree"}, local_free, 1},
    imports::Service{{"kernel32.dll", "GlobalLock"}, local_lock, 1},
    imports::Service{{"kernel32.dll", "GlobalUnlock"}, local_unlock, 1},
};

} // namespace

std::span<const imports::Service> kernel32_heap() {
  return kServices;
}

} // namespace win32guest::services
