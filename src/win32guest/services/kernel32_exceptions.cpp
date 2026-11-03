#include "win32guest/services/kernel32_exceptions.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kMaximumParameters = 15;
constexpr std::uint32_t kRaiseExceptionArguments = 4;

void raise_exception(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t count = std::min(call.arg(2), kMaximumParameters);
  std::vector<std::uint32_t> information;
  for (std::uint32_t i = 0; i < count && call.arg(3) != 0; ++i) {
    information.push_back(load32(call.memory(), call.arg(3) + i * 4));
  }
  const std::uint32_t return_address = call.return_address();
  X86pCpu resume = call.cpu();
  resume.eip = return_address;
  resume.reg[kX86pEsp] += 4 + kRaiseExceptionArguments * 4;
  process.exceptions().raise(call.cpu(),
                             {
                                 .code = call.arg(0),
                                 .flags = call.arg(1) & process::StructuredExceptions::kNoncontinuable,
                                 .address = return_address,
                                 .information = information,
                             },
                             resume);
  call.transfer();
}

// (TargetFrame, TargetIp, ExceptionRecord, ReturnValue); on x86 the unwind returns to its caller,
// so TargetIp is not used.
void rtl_unwind(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t target_frame = call.arg(0);
  const std::uint32_t record = call.arg(2);
  const std::uint32_t value = call.arg(3);
  process.exceptions().unwind(process.threads().running(call.thread_id()), call.cpu(), target_frame, record);
  call.ret(value);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "RaiseException"}, raise_exception, 4},
    imports::Service{{"kernel32.dll", "RtlUnwind"}, rtl_unwind, 4},
};

} // namespace

std::span<const imports::Service> kernel32_exceptions() {
  return kServices;
}

} // namespace win32guest::services
