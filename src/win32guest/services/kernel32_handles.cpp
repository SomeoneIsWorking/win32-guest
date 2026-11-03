#include "win32guest/services/kernel32_handles.hpp"

#include "win32guest/process/process.hpp"

#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorInvalidHandle = 6;

void close_handle(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t handle = call.arg(0);
  if (process.handles().close(handle)) {
    call.ret(1);
    return;
  }
  call.set_last_error(kErrorInvalidHandle);
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CloseHandle"}, close_handle, 1},
};

} // namespace

std::span<const imports::Service> kernel32_handles() {
  return kServices;
}

} // namespace win32guest::services
