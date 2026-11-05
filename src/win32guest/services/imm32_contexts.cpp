#include "win32guest/services/imm32_contexts.hpp"

#include "win32guest/process/process.hpp"

#include <array>

namespace win32guest::services {
namespace {

void no_context(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"imm32.dll", "ImmGetContext"}, no_context, 1},
    imports::Service{{"imm32.dll", "ImmCreateContext"}, no_context, 0},
};

} // namespace

std::span<const imports::Service> imm32_contexts() {
  return kServices;
}

} // namespace win32guest::services
