#include "win32guest/services/user32_hooks.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kWhKeyboardLowLevel = 13;

// (hook type, procedure, module, thread): a global hook, run on the installing thread.
void set_windows_hook_ex_w(abi::GuestCall &call, Process &process) {
  if (call.arg(0) != kWhKeyboardLowLevel) {
    throw std::runtime_error(std::format("SetWindowsHookEx of hook type {} is not modelled", call.arg(0)));
  }
  if (call.arg(1) == 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t hook = process.user_handles().insert(
      std::make_shared<user::KeyboardHook>(user::HookProcedure{.thread = call.thread_id(), .procedure = call.arg(1)}));
  process.keyboard_hooks().add(hook);
  lucent::debug("windows", "low-level keyboard hook {:#x} on thread {:#x}", hook, call.thread_id());
  call.ret(hook);
}

// (hook)
void unhook_windows_hook_ex(abi::GuestCall &call, Process &process) {
  if (!process.keyboard_hooks().remove(call.arg(0))) {
    call.set_last_error(kErrorInvalidHookHandle);
    call.ret(0);
    return;
  }
  process.user_handles().remove(call.arg(0));
  call.ret(1);
}

// (hook, code, wparam, lparam): the next hook's result, 0 at the chain's end.
void call_next_hook_ex(abi::GuestCall &call, Process &process) {
  const std::optional<std::uint32_t> next = process.keyboard_hooks().after(call.arg(0));
  if (!next) {
    call.ret(0);
    return;
  }
  const auto hook = process.user_handles().get<user::KeyboardHook>(*next);
  if (hook->thread() != call.thread_id()) {
    throw std::runtime_error("a keyboard hook chain across threads is not modelled");
  }
  const std::array args{call.arg(1), call.arg(2), call.arg(3)};
  call.ret(process.threads().running(call.thread_id()).call(hook->procedure(), args));
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "SetWindowsHookExW"}, set_windows_hook_ex_w, 4},
    imports::Service{{"user32.dll", "UnhookWindowsHookEx"}, unhook_windows_hook_ex, 1},
    imports::Service{{"user32.dll", "CallNextHookEx"}, call_next_hook_ex, 4},
};

} // namespace

std::span<const imports::Service> user32_hooks() {
  return kServices;
}

} // namespace win32guest::services
