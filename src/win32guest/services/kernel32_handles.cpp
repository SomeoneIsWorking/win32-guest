#include "win32guest/services/kernel32_handles.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <memory>
#include <utility>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kDuplicateCloseSource = 0x1;

void close_handle(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t handle = call.arg(0);
  if (process.handles().close(handle)) {
    call.ret(1);
    return;
  }
  call.set_last_error(kErrorInvalidHandle);
  call.ret(0);
}

// The object behind a handle, the pseudo-handles included; null when the handle names none.
std::shared_ptr<kernel::KernelObject> source_object(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t handle = call.arg(1);
  if (handle == kernel::kCurrentThreadHandle) {
    return process.threads().object(call.thread_id());
  }
  if (handle == kernel::kCurrentProcessHandle) {
    return std::make_shared<kernel::CurrentProcess>();
  }
  return process.handles().object(handle);
}

// (source process, source, target process, target out, access, inherit, options)
void duplicate_handle(abi::GuestCall &call, process::Process &process) {
  auto object = source_object(call, process);
  if (object == nullptr || !process.handles().names_current_process(call.arg(0)) ||
      !process.handles().names_current_process(call.arg(2))) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  store32(call.memory(), call.arg(3), process.handles().insert(std::move(object)));
  if ((call.arg(6) & kDuplicateCloseSource) != 0) {
    process.handles().close(call.arg(1));
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CloseHandle"}, close_handle, 1},
    imports::Service{{"kernel32.dll", "DuplicateHandle"}, duplicate_handle, 7},
    imports::Service{{"ws2_32.dll", "WSACloseEvent"}, close_handle, 1},
};

} // namespace

std::span<const imports::Service> kernel32_handles() {
  return kServices;
}

} // namespace win32guest::services
