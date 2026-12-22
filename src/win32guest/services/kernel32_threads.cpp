#include "win32guest/services/kernel32_threads.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/processors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <memory>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kCreateSuspended = 0x4;
constexpr std::uint32_t kStackSizeIsReservation = 0x10000;
constexpr std::uint32_t kStillActive = 259;
constexpr std::uint32_t kSuspendFailed = 0xffffffff;
constexpr std::uint32_t kThreadPriorityNormal = 0;
constexpr std::uint32_t kThreadPriorityErrorReturn = 0x7fffffff;

// The thread a handle names, the GetCurrentThread pseudo-handle included; null when it names none.
std::shared_ptr<kernel::Thread> thread_of(abi::GuestCall &call, process::Process &process, std::uint32_t handle) {
  if (handle == kernel::kCurrentThreadHandle) {
    return process.threads().object(call.thread_id());
  }
  return process.handles().get<kernel::Thread>(handle);
}

void create_thread(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t flags = call.arg(4);
  if ((flags & ~(kCreateSuspended | kStackSizeIsReservation)) != 0) {
    throw std::runtime_error(std::format("CreateThread flags {:#x} are not implemented", flags));
  }
  const auto object = process.threads().create({
      .routine = call.arg(2),
      .parameter = call.arg(3),
      .stack_bytes = call.arg(1),
      .suspended = (flags & kCreateSuspended) != 0,
  });
  if (call.arg(5) != 0) {
    store32(call.memory(), call.arg(5), object->id());
  }
  call.ret(process.handles().insert(object));
}

void exit_thread(abi::GuestCall &call, process::Process &process) {
  if (call.thread_id() == process::Threads::kMainThreadId) {
    throw std::runtime_error("ExitThread on the main thread is not implemented");
  }
  process.threads().running(call.thread_id()).request_exit(call.arg(0));
  call.ret(0);
}

void get_exit_code_thread(abi::GuestCall &call, process::Process &process) {
  const auto thread = thread_of(call, process, call.arg(0));
  if (thread == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const auto code = process.dispatcher().change([&](const kernel::Held &held) {
    return thread->exit_code(held);
  });
  store32(call.memory(), call.arg(1), code.value_or(kStillActive));
  call.ret(1);
}

void suspend_thread(abi::GuestCall &call, process::Process &process) {
  const auto thread = thread_of(call, process, call.arg(0));
  if (thread == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(kSuspendFailed);
    return;
  }
  const std::uint32_t previous = process.dispatcher().change([&](const kernel::Held &held) {
    return thread->suspend(held);
  });
  process.code().interrupt();
  if (thread->id() == call.thread_id()) {
    process.threads().wait_runnable(process.threads().running(call.thread_id()));
  }
  call.ret(previous);
}

void resume_thread(abi::GuestCall &call, process::Process &process) {
  const auto thread = thread_of(call, process, call.arg(0));
  if (thread == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(kSuspendFailed);
    return;
  }
  call.ret(process.dispatcher().change([&](const kernel::Held &held) {
    return thread->resume(held);
  }));
}

void open_thread(abi::GuestCall &call, process::Process &process) {
  const auto thread = process.threads().object(call.arg(2));
  if (thread == nullptr) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  call.ret(process.handles().insert(thread));
}

// One guest thread runs at a time, so priorities, affinities and ideal processors only need to be
// remembered as accepted.
void set_thread_priority(abi::GuestCall &call, process::Process &process) {
  const bool known = thread_of(call, process, call.arg(0)) != nullptr;
  if (!known) {
    call.set_last_error(kErrorInvalidHandle);
  }
  call.ret(known ? 1 : 0);
}

void get_thread_priority(abi::GuestCall &call, process::Process &process) {
  const bool known = thread_of(call, process, call.arg(0)) != nullptr;
  if (!known) {
    call.set_last_error(kErrorInvalidHandle);
  }
  call.ret(known ? kThreadPriorityNormal : kThreadPriorityErrorReturn);
}

void set_thread_affinity_mask(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t all = kernel::guest_processors().mask;
  const bool valid = thread_of(call, process, call.arg(0)) != nullptr && (call.arg(1) & all) != 0;
  if (!valid) {
    call.set_last_error(kErrorInvalidParameter);
  }
  call.ret(valid ? all : 0);
}

// GROUP_AFFINITY's Mask and Group; its three reserved words stay zero.
void store_group_affinity(const memory::AddressSpace &memory, std::uint32_t address, std::uint32_t mask) {
  store32(memory, address, mask);
  store64(memory, address + 4, 0);
}

// (thread, GROUP_AFFINITY, previous or null)
void set_thread_group_affinity(abi::GuestCall &call, process::Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t all = kernel::guest_processors().mask;
  const std::uint32_t wanted = call.arg(1);
  const bool valid = thread_of(call, process, call.arg(0)) != nullptr && (load32(memory, wanted) & all) != 0 &&
                     (load32(memory, wanted + 4) & 0xffff) == 0;
  if (!valid) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  if (call.arg(2) != 0) {
    store_group_affinity(memory, call.arg(2), all);
  }
  call.ret(1);
}

// (thread, GROUP_AFFINITY)
void get_thread_group_affinity(abi::GuestCall &call, process::Process &process) {
  if (thread_of(call, process, call.arg(0)) == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  store_group_affinity(call.memory(), call.arg(1), kernel::guest_processors().mask);
  call.ret(1);
}

void set_thread_ideal_processor(abi::GuestCall &call, process::Process &process) {
  const bool valid = thread_of(call, process, call.arg(0)) != nullptr && call.arg(1) < kernel::guest_processors().count;
  if (!valid) {
    call.set_last_error(kErrorInvalidParameter);
  }
  call.ret(valid ? 0 : kSuspendFailed);
}

void switch_to_thread(abi::GuestCall &call, process::Process &process) {
  call.ret(process.guest_lock().yield() ? 1 : 0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CreateThread"}, create_thread, 6},
    imports::Service{{"kernel32.dll", "ExitThread"}, exit_thread, 1},
    imports::Service{{"kernel32.dll", "GetExitCodeThread"}, get_exit_code_thread, 2},
    imports::Service{{"kernel32.dll", "SuspendThread"}, suspend_thread, 1},
    imports::Service{{"kernel32.dll", "ResumeThread"}, resume_thread, 1},
    imports::Service{{"kernel32.dll", "OpenThread"}, open_thread, 3},
    imports::Service{{"kernel32.dll", "SetThreadPriority"}, set_thread_priority, 2},
    imports::Service{{"kernel32.dll", "GetThreadPriority"}, get_thread_priority, 1},
    imports::Service{{"kernel32.dll", "SetThreadAffinityMask"}, set_thread_affinity_mask, 2},
    imports::Service{{"kernel32.dll", "SetThreadGroupAffinity"}, set_thread_group_affinity, 3},
    imports::Service{{"kernel32.dll", "GetThreadGroupAffinity"}, get_thread_group_affinity, 2},
    imports::Service{{"kernel32.dll", "SetThreadIdealProcessor"}, set_thread_ideal_processor, 2},
    imports::Service{{"kernel32.dll", "SwitchToThread"}, switch_to_thread, 0},
};

} // namespace

std::span<const imports::Service> kernel32_threads() {
  return kServices;
}

} // namespace win32guest::services
