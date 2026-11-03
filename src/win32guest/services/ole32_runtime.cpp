#include "win32guest/services/ole32_runtime.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>
#include <format>
#include <random>
#include <string>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kOk = 0;
constexpr std::uint32_t kFalse = 1;
constexpr std::uint32_t kChangedMode = 0x80010106;
constexpr std::uint32_t kInvalidArg = 0x80070057;
constexpr std::uint32_t kClassNotRegistered = 0x80040154;
constexpr std::uint32_t kApartmentThreaded = 0x2;
constexpr std::uint32_t kGuidBytes = 16;
// "{xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx}" and its terminator.
constexpr std::uint32_t kGuidStringUnits = 39;

std::uint32_t initialize(abi::GuestCall &call, process::Process &process, std::uint32_t model) {
  switch (process.apartments().initialize(call.thread_id(), model)) {
  case com::Apartments::Result::First:
    return kOk;
  case com::Apartments::Result::Again:
    return kFalse;
  case com::Apartments::Result::ChangedMode:
    return kChangedMode;
  }
  return kChangedMode;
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
  std::array<std::uint8_t, kGuidBytes> bytes{};
  for (std::uint8_t &byte : bytes) {
    byte = static_cast<std::uint8_t>(source());
  }
  bytes[7] = static_cast<std::uint8_t>((bytes[7] & 0x0fU) | 0x40U);
  bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3fU) | 0x80U);
  if (!call.memory().write(call.arg(0), bytes)) {
    call.ret(kInvalidArg);
    return;
  }
  call.ret(kOk);
}

// The registry form of the GUID at `address`, or empty when it is unmapped.
std::optional<std::string> guid_text(const memory::AddressSpace &memory, std::uint32_t address) {
  std::array<std::uint8_t, kGuidBytes> guid{};
  if (!memory.read(address, guid)) {
    return std::nullopt;
  }
  const auto word = [&](std::size_t at, std::size_t bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = bytes; i-- > 0;) {
      value = (value << 8) | guid.at(at + i);
    }
    return value;
  };
  std::string text = std::format("{{{:08X}-{:04X}-{:04X}-", word(0, 4), word(4, 2), word(6, 2));
  for (std::size_t i = 8; i < kGuidBytes; ++i) {
    text += std::format("{:02X}", guid.at(i));
    if (i == 9) {
      text += '-';
    }
  }
  text += '}';
  return text;
}

// (GUID, buffer, capacity in characters): the characters written with the terminator, or 0.
void string_from_guid2(abi::GuestCall &call, process::Process & /*process*/) {
  const auto text = guid_text(call.memory(), call.arg(0));
  if (call.arg(2) < kGuidStringUnits || !text) {
    call.ret(0);
    return;
  }
  const Copied copied = copy_wide(call.memory(), {call.arg(1), call.arg(2)}, wide(*text));
  call.ret(copied.truncated ? 0 : copied.length + 1);
}

// (CLSID, outer, context, IID, out). The process has no class registry, so every class is one
// Windows reports as not registered.
void co_create_instance(abi::GuestCall &call, process::Process & /*process*/) {
  const auto clsid = guid_text(call.memory(), call.arg(0));
  const auto iid = guid_text(call.memory(), call.arg(3));
  if (!clsid || !iid || call.arg(4) == 0) {
    call.ret(kInvalidArg);
    return;
  }
  store32(call.memory(), call.arg(4), 0);
  lucent::warn("com", "CoCreateInstance({}, {}): class not registered", *clsid, *iid);
  call.ret(kClassNotRegistered);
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
