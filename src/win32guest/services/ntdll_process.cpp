#include "win32guest/services/ntdll_process.hpp"

#include "win32guest/kernel/handle_table.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kProcessDebugObjectHandle = 0x1e;
constexpr std::uint32_t kStatusInfoLengthMismatch = 0xc0000004;
constexpr std::uint32_t kStatusInvalidHandle = 0xc0000008;
constexpr std::uint32_t kStatusPortNotSet = 0xc0000353;

// (process, class, info, length, returned length): no debugger is ever attached.
void nt_query_information_process(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t info_class = call.arg(1);
  if (call.arg(0) != kernel::kCurrentProcessHandle) {
    call.ret(kStatusInvalidHandle);
    return;
  }
  if (info_class != kProcessDebugObjectHandle) {
    throw std::runtime_error(std::format("NtQueryInformationProcess class {:#x} is not implemented", info_class));
  }
  if (call.arg(3) != 4) {
    call.ret(kStatusInfoLengthMismatch);
    return;
  }
  store32(call.memory(), call.arg(2), 0);
  if (call.arg(4) != 0) {
    store32(call.memory(), call.arg(4), 4);
  }
  call.ret(kStatusPortNotSet);
}

constexpr std::array kServices{
    imports::Service{{"ntdll.dll", "NtQueryInformationProcess"}, nt_query_information_process, 5},
};

} // namespace

std::span<const imports::Service> ntdll_process() {
  return kServices;
}

} // namespace win32guest::services
