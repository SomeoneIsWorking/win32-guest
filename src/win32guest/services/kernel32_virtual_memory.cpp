#include "win32guest/services/kernel32_virtual_memory.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <thread>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kMemCommit = 0x1000;
constexpr std::uint32_t kMemReserve = 0x2000;
constexpr std::uint32_t kMemDecommit = 0x4000;
constexpr std::uint32_t kMemRelease = 0x8000;
constexpr std::uint32_t kMemFree = 0x10000;
constexpr std::uint32_t kMemPrivate = 0x20000;
constexpr std::uint32_t kMemReset = 0x80000;
constexpr std::uint32_t kMemTopDown = 0x100000;
constexpr std::uint32_t kMemImage = 0x1000000;
constexpr std::uint32_t kPageNoAccess = 0x01;
constexpr std::uint32_t kErrorNotEnoughMemory = 8;
constexpr std::uint32_t kErrorBadLength = 24;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kErrorInvalidAddress = 487;
constexpr std::uint32_t kMemoryBasicInformationBytes = 28;
constexpr std::uint32_t kMemoryStatusExBytes = 64;
constexpr std::uint32_t kMemoryStatusBytes = 32;
constexpr std::uint32_t kProcessMemoryCountersBytes = 40;
constexpr std::uint32_t kLowestUserAddress = memory::kAllocationGranularity;
constexpr std::uint32_t kHighestUserAddress = memory::kUserTop - 1;
constexpr std::uint16_t kProcessorArchitectureIntel = 0;
constexpr std::uint32_t kProcessorIntelPentium = 586;
constexpr std::uint16_t kProcessorLevel = 6;
constexpr std::uint32_t kProcessorMaskBits = 32;

std::uint32_t page_down(std::uint32_t address) {
  return address / memory::kPageSize * memory::kPageSize;
}

// The pages `size` bytes from `address` touch.
memory::GuestRange pages_of(std::uint32_t address, std::uint32_t size) {
  const std::uint32_t base = page_down(address);
  const std::uint64_t end =
      (static_cast<std::uint64_t>(address) + size + memory::kPageSize - 1) / memory::kPageSize * memory::kPageSize;
  return {base, static_cast<std::uint32_t>(end - base)};
}

// Bytes from `address` to the end of its allocation; `run` is the run holding `address`.
std::uint32_t allocation_rest(const memory::AddressSpace &space, const memory::RegionInfo &run, std::uint32_t address) {
  std::uint32_t size = run.base + run.size - address;
  for (auto info = space.query(run.base + run.size);
       info && info->allocation_base == run.allocation_base && info->state != memory::PageState::Free;
       info = space.query(info->base + info->size)) {
    size += info->size;
  }
  return size;
}

void virtual_alloc(abi::GuestCall &call, process::Process &process) {
  memory::AddressSpace &space = process.memory();
  const std::uint32_t address = call.arg(0);
  const std::uint32_t size = call.arg(1);
  const std::uint32_t type = call.arg(2);
  const std::uint32_t protect = call.arg(3);
  if ((type & ~(kMemCommit | kMemReserve | kMemReset | kMemTopDown)) != 0) {
    throw std::runtime_error(std::format("VirtualAlloc allocation type {:#x} is not implemented", type));
  }
  if (size == 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  if ((type & kMemReset) != 0) {
    call.ret(address); // the contents may be discarded; keeping them is allowed
    return;
  }
  const bool reserve = (type & kMemReserve) != 0 || address == 0;
  std::uint32_t base = page_down(address);
  memory::GuestRange range = pages_of(address, size);
  if (reserve) {
    const std::uint32_t start = address / memory::kAllocationGranularity * memory::kAllocationGranularity;
    const auto reserved =
        space.reserve(start, pages_of(start, range.address + range.size - start).size, (type & kMemTopDown) != 0);
    if (!reserved) {
      call.set_last_error(address == 0 ? kErrorNotEnoughMemory : kErrorInvalidAddress);
      call.ret(0);
      return;
    }
    // A reservation returns its 64 KiB-aligned base.
    base = *reserved;
    range = address == 0 ? pages_of(*reserved, size) : range;
  }
  if ((type & kMemCommit) != 0 && !space.commit_pages(range, protect)) {
    call.set_last_error(kErrorInvalidAddress);
    call.ret(0);
    return;
  }
  call.ret(base);
}

void virtual_free(abi::GuestCall &call, process::Process &process) {
  memory::AddressSpace &space = process.memory();
  const std::uint32_t address = call.arg(0);
  const std::uint32_t size = call.arg(1);
  const std::uint32_t type = call.arg(2);
  bool done = false;
  if (type == kMemRelease) {
    done = size == 0 && space.release(address);
  } else if (type == kMemDecommit) {
    const auto info = space.query(address);
    if (info && info->state != memory::PageState::Free) {
      const std::uint32_t bytes = size == 0 ? allocation_rest(space, *info, address) : size;
      done = space.decommit(pages_of(address, bytes));
    }
  } else {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  if (!done) {
    call.set_last_error(kErrorInvalidAddress);
  }
  call.ret(done ? 1 : 0);
}

void virtual_protect(abi::GuestCall &call, process::Process &process) {
  const auto old = process.memory().protect(pages_of(call.arg(0), call.arg(1)), call.arg(2));
  if (!old) {
    call.set_last_error(kErrorInvalidAddress);
    call.ret(0);
    return;
  }
  store32(process.memory(), call.arg(3), *old);
  call.ret(1);
}

std::uint32_t state_code(memory::PageState state) {
  switch (state) {
  case memory::PageState::Committed:
    return kMemCommit;
  case memory::PageState::Reserved:
    return kMemReserve;
  case memory::PageState::Free:
    return kMemFree;
  }
  throw std::logic_error("unknown page state");
}

void virtual_query(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &space = process.memory();
  if (call.arg(2) < kMemoryBasicInformationBytes) {
    call.set_last_error(kErrorBadLength);
    call.ret(0);
    return;
  }
  const auto info = space.query(call.arg(0));
  if (!info) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const bool free = info->state == memory::PageState::Free;
  const std::uint32_t type = free ? 0 : (info->type == memory::RegionType::Image ? kMemImage : kMemPrivate);
  const std::array<std::uint32_t, 7> fields{info->base,
                                            info->allocation_base,
                                            info->allocation_protect,
                                            info->size,
                                            state_code(info->state),
                                            free ? kPageNoAccess : info->protect,
                                            type};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    store32(space, call.arg(1) + static_cast<std::uint32_t>(i * 4), fields[i]);
  }
  call.ret(kMemoryBasicInformationBytes);
}

// What GlobalMemoryStatus(Ex) reports: the host's physical memory and this guest's 2 GiB user range.
struct MemoryStatus {
  std::uint32_t load;
  std::uint64_t total_physical;
  std::uint64_t available_physical;
  std::uint64_t total_virtual;
  std::uint64_t available_virtual;
};

MemoryStatus memory_status(const memory::AddressSpace &space) {
  const auto page = static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
  const std::uint64_t total = static_cast<std::uint64_t>(sysconf(_SC_PHYS_PAGES)) * page;
  const std::uint64_t available = static_cast<std::uint64_t>(sysconf(_SC_AVPHYS_PAGES)) * page;
  const std::uint64_t virtual_total = kHighestUserAddress + 1ULL - kLowestUserAddress;
  const std::uint64_t used = std::min(space.allocated_bytes(), virtual_total);
  const auto load = static_cast<std::uint32_t>(total == 0 ? 0 : (total - available) * 100 / total);
  return {load, total, available, virtual_total, virtual_total - used};
}

void global_memory_status_ex(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &space = process.memory();
  const std::uint32_t status = call.arg(0);
  if (load32(space, status) != kMemoryStatusExBytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const MemoryStatus m = memory_status(space);
  store32(space, status + 4, m.load);
  store64(space, status + 8, m.total_physical);
  store64(space, status + 16, m.available_physical);
  store64(space, status + 24, m.total_physical); // page file: as large as physical memory
  store64(space, status + 32, m.available_physical);
  store64(space, status + 40, m.total_virtual);
  store64(space, status + 48, m.available_virtual);
  store64(space, status + 56, 0);
  call.ret(1);
}

// GlobalMemoryStatus clamps every size to 2 GiB - 1 for a process that is not large-address aware.
std::uint32_t clamp_size(std::uint64_t bytes) {
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(bytes, 0x7fffffffU));
}

void global_memory_status(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &space = process.memory();
  const std::uint32_t status = call.arg(0);
  const MemoryStatus m = memory_status(space);
  const std::array<std::uint32_t, 8> fields{kMemoryStatusBytes,
                                            m.load,
                                            clamp_size(m.total_physical),
                                            clamp_size(m.available_physical),
                                            clamp_size(m.total_physical),
                                            clamp_size(m.available_physical),
                                            clamp_size(m.total_virtual),
                                            clamp_size(m.available_virtual)};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    store32(space, status + static_cast<std::uint32_t>(i * 4), fields[i]);
  }
  call.ret(0);
}

void get_system_info(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &space = process.memory();
  const std::uint32_t info = call.arg(0);
  const std::uint32_t processors =
      std::clamp<std::uint32_t>(std::thread::hardware_concurrency(), 1, kProcessorMaskBits);
  const std::uint32_t mask = processors == kProcessorMaskBits ? 0xffffffffU : (1U << processors) - 1;
  store32(space, info, kProcessorArchitectureIntel);
  store32(space, info + 4, memory::kPageSize);
  store32(space, info + 8, kLowestUserAddress);
  store32(space, info + 12, kHighestUserAddress);
  store32(space, info + 16, mask);
  store32(space, info + 20, processors);
  store32(space, info + 24, kProcessorIntelPentium);
  store32(space, info + 28, memory::kAllocationGranularity);
  store32(space, info + 32, kProcessorLevel); // wProcessorLevel, then wProcessorRevision 0
  call.ret(0);
}

// PROCESS_MEMORY_COUNTERS: the working set and the page file usage are this process's committed bytes.
void get_process_memory_info(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &space = process.memory();
  const std::uint32_t counters = call.arg(1);
  if (!process.handles().names_current_process(call.arg(0)) || call.arg(2) < kProcessMemoryCountersBytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t used = clamp_size(space.committed_bytes());
  const std::array<std::uint32_t, 10> fields{kProcessMemoryCountersBytes, 0, used, used, 0, 0, 0, 0, used, used};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    store32(space, counters + static_cast<std::uint32_t>(i * 4), fields[i]);
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "VirtualAlloc"}, virtual_alloc, 4},
    imports::Service{{"kernel32.dll", "VirtualFree"}, virtual_free, 3},
    imports::Service{{"kernel32.dll", "VirtualProtect"}, virtual_protect, 4},
    imports::Service{{"kernel32.dll", "VirtualQuery"}, virtual_query, 3},
    imports::Service{{"kernel32.dll", "GlobalMemoryStatus"}, global_memory_status, 1},
    imports::Service{{"kernel32.dll", "GlobalMemoryStatusEx"}, global_memory_status_ex, 1},
    imports::Service{{"kernel32.dll", "GetSystemInfo"}, get_system_info, 1},
    // Not WOW64 (IsWow64Process is not answered), so the native system is this one.
    imports::Service{{"kernel32.dll", "GetNativeSystemInfo"}, get_system_info, 1},
    imports::Service{{"psapi.dll", "GetProcessMemoryInfo"}, get_process_memory_info, 3},
    imports::Service{{"kernel32.dll", "K32GetProcessMemoryInfo"}, get_process_memory_info, 3},
};

} // namespace

std::span<const imports::Service> kernel32_virtual_memory() {
  return kServices;
}

} // namespace win32guest::services
