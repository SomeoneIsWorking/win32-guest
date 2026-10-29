#include "win32guest/services/kernel32_debug.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>

namespace win32guest::services {
namespace {

std::string trimmed(std::string text) {
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.pop_back();
  }
  return text;
}

void output_debug_string_a(abi::GuestCall &call, process::Process & /*process*/) {
  lucent::info("guest", "{}", trimmed(utf8_from_ansi(call.string_arg(0))));
  call.ret(0);
}

void output_debug_string_w(abi::GuestCall &call, process::Process & /*process*/) {
  lucent::info("guest", "{}", trimmed(utf8_from_wide(call.wide_string_arg(0))));
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "OutputDebugStringA"}, output_debug_string_a, 1},
    imports::Service{{"kernel32.dll", "OutputDebugStringW"}, output_debug_string_w, 1},
};

} // namespace

std::span<const imports::Service> kernel32_debug() {
  return kServices;
}

} // namespace win32guest::services
