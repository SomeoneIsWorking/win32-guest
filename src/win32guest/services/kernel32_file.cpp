#include "win32guest/services/kernel32_file.hpp"

#include "win32guest/files/host_file.hpp"
#include "win32guest/process/process.hpp"

#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorInvalidHandle = 6;
constexpr std::uint32_t kFileTypeUnknown = 0;
constexpr std::uint32_t kFileTypeDisk = 1;

// A GUI-subsystem process started without a console has no standard handles.
void get_std_handle(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

void set_std_handle(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(1);
}

void get_file_type(abi::GuestCall &call, process::Process &process) {
  if (process.handles().get<files::HostFile>(call.arg(0)) != nullptr) {
    call.ret(kFileTypeDisk);
    return;
  }
  call.set_last_error(kErrorInvalidHandle);
  call.ret(kFileTypeUnknown);
}

// Obsolete since Win32: the handle limit is the argument itself.
void set_handle_count(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0));
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetStdHandle"}, get_std_handle, 1},
    imports::Service{{"kernel32.dll", "SetStdHandle"}, set_std_handle, 2},
    imports::Service{{"kernel32.dll", "GetFileType"}, get_file_type, 1},
    imports::Service{{"kernel32.dll", "SetHandleCount"}, set_handle_count, 1},
};

} // namespace

std::span<const imports::Service> kernel32_file() {
  return kServices;
}

} // namespace win32guest::services
