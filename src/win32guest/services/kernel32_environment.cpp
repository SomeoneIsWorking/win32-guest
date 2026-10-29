#include "win32guest/services/kernel32_environment.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorEnvvarNotFound = 203;
constexpr std::uint32_t kErrorNotEnoughMemory = 8;

// A block of "NAME=value\0" entries ending in an empty one, in the process heap.
std::uint32_t make_block(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  std::vector<std::uint8_t> bytes;
  const auto append = [&](std::string_view entry) {
    if (wide_strings) {
      for (const char16_t unit : wide(entry)) {
        bytes.push_back(static_cast<std::uint8_t>(unit));
        bytes.push_back(static_cast<std::uint8_t>(unit >> 8));
      }
      bytes.insert(bytes.end(), {0, 0});
    } else {
      const std::string text = ansi(entry);
      bytes.insert(bytes.end(), text.begin(), text.end());
      bytes.push_back(0);
    }
  };
  for (const std::string &entry : process.environment().entries()) {
    append(entry);
  }
  append("");
  memory::GuestHeaps &heaps = process.heaps();
  const auto block = heaps.allocate(heaps.process_heap(), static_cast<std::uint32_t>(bytes.size()), false);
  if (!block || !call.memory().write(*block, bytes)) {
    call.set_last_error(kErrorNotEnoughMemory);
    return 0;
  }
  return *block;
}

void get_environment_strings_a(abi::GuestCall &call, process::Process &process) {
  call.ret(make_block(call, process, false));
}

void get_environment_strings_w(abi::GuestCall &call, process::Process &process) {
  call.ret(make_block(call, process, true));
}

void free_environment_strings(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  call.ret(heaps.free(heaps.process_heap(), call.arg(0)) ? 1 : 0);
}

// The length stored, or the size needed including the terminator when the buffer is too small.
void get_variable(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string name = wide_strings ? utf8_from_wide(call.wide_string_arg(0)) : utf8_from_ansi(call.string_arg(0));
  const auto value = process.environment().get(name);
  if (!value) {
    call.set_last_error(kErrorEnvvarNotFound);
    call.ret(0);
    return;
  }
  const std::uint32_t needed = static_cast<std::uint32_t>(wide_strings ? wide(*value).size() : ansi(*value).size()) + 1;
  if (call.arg(2) < needed) {
    call.ret(needed);
    return;
  }
  const Copied copied = wide_strings ? copy_wide(call.memory(), {call.arg(1), call.arg(2)}, wide(*value))
                                     : copy_narrow(call.memory(), {call.arg(1), call.arg(2)}, ansi(*value));
  call.ret(copied.length);
}

void get_environment_variable_a(abi::GuestCall &call, process::Process &process) {
  get_variable(call, process, false);
}

void get_environment_variable_w(abi::GuestCall &call, process::Process &process) {
  get_variable(call, process, true);
}

void set_variable(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string name = wide_strings ? utf8_from_wide(call.wide_string_arg(0)) : utf8_from_ansi(call.string_arg(0));
  std::optional<std::string> value;
  if (call.arg(1) != 0) {
    value = wide_strings ? utf8_from_wide(call.wide_string_arg(1)) : utf8_from_ansi(call.string_arg(1));
  }
  process.environment().set(name, std::move(value));
  call.ret(1);
}

void set_environment_variable_a(abi::GuestCall &call, process::Process &process) {
  set_variable(call, process, false);
}

void set_environment_variable_w(abi::GuestCall &call, process::Process &process) {
  set_variable(call, process, true);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetEnvironmentStrings"}, get_environment_strings_a, 0},
    imports::Service{{"kernel32.dll", "GetEnvironmentStringsA"}, get_environment_strings_a, 0},
    imports::Service{{"kernel32.dll", "GetEnvironmentStringsW"}, get_environment_strings_w, 0},
    imports::Service{{"kernel32.dll", "FreeEnvironmentStringsA"}, free_environment_strings, 1},
    imports::Service{{"kernel32.dll", "FreeEnvironmentStringsW"}, free_environment_strings, 1},
    imports::Service{{"kernel32.dll", "GetEnvironmentVariableA"}, get_environment_variable_a, 3},
    imports::Service{{"kernel32.dll", "GetEnvironmentVariableW"}, get_environment_variable_w, 3},
    imports::Service{{"kernel32.dll", "SetEnvironmentVariableA"}, set_environment_variable_a, 2},
    imports::Service{{"kernel32.dll", "SetEnvironmentVariableW"}, set_environment_variable_w, 2},
};

} // namespace

std::span<const imports::Service> kernel32_environment() {
  return kServices;
}

} // namespace win32guest::services
