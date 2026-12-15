#include "win32guest/services/ole32_runtime.hpp"

#include "win32guest/abi/hresults.hpp"
#include "win32guest/com/guid.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/dsound.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <format>
#include <random>
#include <string>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kApartmentThreaded = 0x2;
// "{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}" and its terminator.
constexpr std::uint32_t kGuidStringUnits = 39;

std::uint32_t initialize(abi::GuestCall &call, process::Process &process, std::uint32_t model) {
  switch (process.apartments().initialize(call.thread_id(), model)) {
  case com::Apartments::Result::First:
    return kSOk;
  case com::Apartments::Result::Again:
    return kSFalse;
  case com::Apartments::Result::ChangedMode:
    return kRpcEChangedMode;
  }
  return kRpcEChangedMode;
}

void co_initialize(abi::GuestCall &call, process::Process &process) {
  call.ret(initialize(call, process, kApartmentThreaded));
}

// (reserved, COINIT flags); only the threading model bit picks the apartment.
void co_initialize_ex(abi::GuestCall &call, process::Process &process) {
  call.ret(initialize(call, process, call.arg(1) & kApartmentThreaded));
}

void co_uninitialize(abi::GuestCall &call, process::Process &process) {
  static_cast<void>(process.apartments().uninitialize(call.thread_id()));
  call.ret(0);
}

void co_task_mem_alloc(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  call.ret(heaps.allocate(heaps.process_heap(), call.arg(0), false).value_or(0));
}

void co_task_mem_free(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  if (call.arg(0) != 0) {
    static_cast<void>(heaps.free(heaps.process_heap(), call.arg(0)));
  }
  call.ret(0);
}

// A version 4 (random) GUID.
void co_create_guid(abi::GuestCall &call, process::Process & /*process*/) {
  std::random_device source;
  com::Guid bytes{};
  for (std::uint8_t &byte : bytes) {
    byte = static_cast<std::uint8_t>(source());
  }
  bytes[7] = static_cast<std::uint8_t>((bytes[7] & 0x0fU) | 0x40U);
  bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3fU) | 0x80U);
  if (!call.memory().write(call.arg(0), bytes)) {
    call.ret(kEInvalidArg);
    return;
  }
  call.ret(kSOk);
}

// (GUID, buffer, capacity in characters): the characters written with the terminator, or 0.
void string_from_guid2(abi::GuestCall &call, process::Process & /*process*/) {
  const auto guid = com::load_guid(call.memory(), call.arg(0));
  if (call.arg(2) < kGuidStringUnits || !guid) {
    call.ret(0);
    return;
  }
  const Copied copied = copy_wide(call.memory(), {call.arg(1), call.arg(2)}, wide(com::guid_text(*guid)));
  call.ret(copied.truncated ? 0 : copied.length + 1);
}

// A COM class host services implement: its CLSID and the constructor that answers the IID asked
// for, storing the new object and returning the HRESULT.
struct HostClass {
  com::Guid clsid;
  std::uint32_t (*create)(process::Process &process, const com::Guid &iid, std::uint32_t &object);
};

constexpr std::array kHostClasses{
    HostClass{kClsidDirectSound8, create_direct_sound},
    HostClass{kClsidDirectSound, create_direct_sound},
};

// (CLSID, outer, context, IID, out). The process has no class registry: the classes host services
// implement are made here, and every other class is one Windows reports as not registered.
void co_create_instance(abi::GuestCall &call, process::Process &process) {
  const auto clsid = com::load_guid(call.memory(), call.arg(0));
  const auto iid = com::load_guid(call.memory(), call.arg(3));
  if (!clsid || !iid || call.arg(4) == 0) {
    call.ret(kEInvalidArg);
    return;
  }
  store32(call.memory(), call.arg(4), 0);
  const auto host = std::ranges::find(kHostClasses, *clsid, &HostClass::clsid);
  if (host == kHostClasses.end()) {
    lucent::warn("com", "CoCreateInstance({}, {}): class not registered", com::guid_text(*clsid), com::guid_text(*iid));
    call.ret(kRegdbEClassNotRegistered);
    return;
  }
  if (call.arg(1) != 0) {
    call.ret(kClassENoAggregation);
    return;
  }
  std::uint32_t object = 0;
  const std::uint32_t result = host->create(process, *iid, object);
  lucent::debug("com",
                "CoCreateInstance({}, {}): {:#010x}, object {:#010x}",
                com::guid_text(*clsid),
                com::guid_text(*iid),
                result,
                object);
  if (result == kSOk) {
    store32(call.memory(), call.arg(4), object);
  }
  call.ret(result);
}

constexpr std::array kServices{
    imports::Service{{"ole32.dll", "CoInitialize"}, co_initialize, 1},
    imports::Service{{"ole32.dll", "CoInitializeEx"}, co_initialize_ex, 2},
    imports::Service{{"ole32.dll", "CoUninitialize"}, co_uninitialize, 0},
    imports::Service{{"ole32.dll", "CoTaskMemAlloc"}, co_task_mem_alloc, 1},
    imports::Service{{"ole32.dll", "CoTaskMemFree"}, co_task_mem_free, 1},
    imports::Service{{"ole32.dll", "CoCreateGuid"}, co_create_guid, 1},
    imports::Service{{"ole32.dll", "StringFromGUID2"}, string_from_guid2, 3},
    imports::Service{{"ole32.dll", "CoCreateInstance"}, co_create_instance, 5},
};

} // namespace

std::span<const imports::Service> ole32_runtime() {
  return kServices;
}

} // namespace win32guest::services
