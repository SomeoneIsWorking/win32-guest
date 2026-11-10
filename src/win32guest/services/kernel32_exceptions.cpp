#include "win32guest/services/kernel32_exceptions.hpp"

#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kMaximumParameters = 15;
constexpr std::uint32_t kRaiseExceptionArguments = 4;
constexpr std::uint32_t kCxxException = 0xe06d7363;

// What an MSVC C++ throw carries: a thrown string pointer's text, or what a std::exception holds at +4.
std::string thrown_message(const memory::AddressSpace &memory, std::string_view type, std::uint32_t object) {
  if (type == ".PA_W" || type == ".PB_W") {
    const auto wide = memory.read_wide_string(memory.read32(object).value_or(0));
    return wide ? utf8_from_wide(*wide) : "?";
  }
  if (type == ".PAD" || type == ".PBD") {
    return memory.read_string(memory.read32(object).value_or(0)).value_or("?");
  }
  return memory.read_string(memory.read32(object + 4).value_or(0)).value_or("?");
}

// An MSVC C++ throw's first catchable type and its message.
std::string cxx_exception_text(const memory::AddressSpace &memory,
                               std::uint32_t code,
                               const std::vector<std::uint32_t> &information) {
  if (code != kCxxException || information.size() < 3) {
    return {};
  }
  const std::uint32_t types = memory.read32(information[2] + 12).value_or(0);
  const std::uint32_t first = memory.read32(types + 4).value_or(0);
  const std::uint32_t descriptor = memory.read32(first + 4).value_or(0);
  const std::string type = memory.read_string(descriptor + 8).value_or("?");
  return std::format(" type {} message \"{}\"", type, thrown_message(memory, type, information[1]));
}

void raise_exception(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t count = std::min(call.arg(2), kMaximumParameters);
  std::vector<std::uint32_t> information;
  for (std::uint32_t i = 0; i < count && call.arg(3) != 0; ++i) {
    information.push_back(load32(call.memory(), call.arg(3) + i * 4));
  }
  const std::uint32_t return_address = call.return_address();
  lucent::debug("exceptions",
                "RaiseException {:#010x} from {:#010x}{}; frames{}",
                call.arg(0),
                return_address,
                cxx_exception_text(call.memory(), call.arg(0), information),
                process::frame_chain(call.memory(), call.cpu().reg[kX86pEbp]));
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
