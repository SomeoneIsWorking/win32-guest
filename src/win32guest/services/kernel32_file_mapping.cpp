#include "win32guest/services/kernel32_file_mapping.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/memory/section.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/named_objects.hpp"

#include <lucent/log.h>

#include <array>
#include <memory>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kInvalidHandleValue = 0xffffffff;
constexpr std::uint32_t kPageProtectionMask = 0xff;
constexpr std::uint32_t kFileMapCopy = 0x01;
constexpr std::uint32_t kFileMapWrite = 0x02;
constexpr std::uint32_t kFileMapExecute = 0x20;

// The page protection a view gets for MapViewOfFile's desired access.
std::uint32_t view_protection(std::uint32_t access) {
  const bool execute = (access & kFileMapExecute) != 0;
  if ((access & kFileMapCopy) != 0 && (access & kFileMapWrite) == 0) {
    return execute ? memory::kPageExecuteWriteCopy : memory::kPageWriteCopy;
  }
  if ((access & kFileMapWrite) != 0) {
    return execute ? memory::kPageExecuteReadWrite : memory::kPageReadWrite;
  }
  return execute ? memory::kPageExecuteRead : memory::kPageReadOnly;
}

// (file, attributes, protect, size high, size low, name)
void create_file_mapping_a(abi::GuestCall &call, process::Process &process) {
  if (call.arg(0) != kInvalidHandleValue) {
    throw std::runtime_error("CreateFileMapping of a file is not modelled; only pagefile-backed sections are");
  }
  const std::uint64_t size = (static_cast<std::uint64_t>(call.arg(3)) << 32) | call.arg(4);
  if (size == 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t protect = call.arg(2) & kPageProtectionMask;
  const auto name = object_name(call, 5, false);
  lucent::debug("memory", "CreateFileMapping {} bytes, protection {:#x}{}", size, protect, name ? ", named" : "");
  create_object<memory::Section>(call, process, name, [&] {
    return std::make_shared<memory::Section>(size);
  });
}

// (section, access, offset high, offset low, bytes)
void map_view_of_file(abi::GuestCall &call, process::Process &process) {
  const auto section = process.handles().get<memory::Section>(call.arg(0));
  if (!section) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const std::uint64_t offset = (static_cast<std::uint64_t>(call.arg(2)) << 32) | call.arg(3);
  if (offset % memory::kAllocationGranularity != 0) {
    call.set_last_error(kErrorMappedAlignment);
    call.ret(0);
    return;
  }
  const std::uint64_t bytes = call.arg(4) == 0 && offset < section->size() ? section->size() - offset : call.arg(4);
  if (bytes == 0 || offset + bytes > section->size() || bytes > memory::kUserTop) {
    call.set_last_error(kErrorAccessDenied);
    call.ret(0);
    return;
  }
  const auto view = process.memory().map_view(
      {section->descriptor(), offset, static_cast<std::uint32_t>(bytes), view_protection(call.arg(1))});
  if (!view) {
    call.set_last_error(kErrorNotEnoughMemory);
    call.ret(0);
    return;
  }
  lucent::debug("memory", "MapViewOfFile {} bytes at {:#010x}", bytes, *view);
  call.ret(*view);
}

// (view base)
void unmap_view_of_file(abi::GuestCall &call, process::Process &process) {
  if (!process.memory().unmap_view(call.arg(0))) {
    call.set_last_error(kErrorInvalidAddress);
    call.ret(0);
    return;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CreateFileMappingA"}, create_file_mapping_a, 6},
    imports::Service{{"kernel32.dll", "MapViewOfFile"}, map_view_of_file, 5},
    imports::Service{{"kernel32.dll", "UnmapViewOfFile"}, unmap_view_of_file, 1},
};

} // namespace

std::span<const imports::Service> kernel32_file_mapping() {
  return kServices;
}

} // namespace win32guest::services
