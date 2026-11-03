#include "win32guest/services/wininet_client.hpp"

#include "win32guest/abi/win32_errors.hpp"

#include <lucent/log.h>

#include <array>

namespace win32guest::services {
namespace {

// (handle)
void internet_close_handle(abi::GuestCall &call, process::Process & /*process*/) {
  lucent::debug("net", "InternetCloseHandle({:#x}): no such WinInet handle", call.arg(0));
  call.set_last_error(kErrorInvalidHandle);
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"wininet.dll", "InternetCloseHandle"}, internet_close_handle, 1},
};

} // namespace

std::span<const imports::Service> wininet_client() {
  return kServices;
}

} // namespace win32guest::services
