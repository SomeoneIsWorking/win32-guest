#include "win32guest/services/kernel32_directories.hpp"

#include "win32guest/files/win32_error.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_files.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <system_error>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorDirNotEmpty = 145;
constexpr std::uint32_t kErrorAlreadyExists = 183;

void fail(abi::GuestCall &call, std::uint32_t error) {
  call.set_last_error(error);
  call.ret(0);
}

// The security attributes argument is ignored: the host directory takes the user's defaults.
void create_directory(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  std::error_code error;
  if (!path.host || !std::filesystem::is_directory(path.host->path.parent_path(), error)) {
    fail(call, files::kErrorPathNotFound);
    return;
  }
  if (std::filesystem::exists(path.host->path, error)) {
    fail(call, kErrorAlreadyExists);
    return;
  }
  if (!may_write(call, path, "CreateDirectory")) {
    call.ret(0);
    return;
  }
  if (!std::filesystem::create_directory(path.host->path, error)) {
    fail(call, files::win32_error(error.value()));
    return;
  }
  lucent::info("files", "created directory {}", path.guest);
  call.ret(1);
}

void create_directory_a(abi::GuestCall &call, process::Process &process) {
  create_directory(call, process, false);
}

void create_directory_w(abi::GuestCall &call, process::Process &process) {
  create_directory(call, process, true);
}

void remove_directory(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  std::error_code error;
  if (!path.host || !std::filesystem::is_directory(path.host->path, error)) {
    fail(call, files::kErrorPathNotFound);
    return;
  }
  if (!std::filesystem::is_empty(path.host->path, error)) {
    fail(call, kErrorDirNotEmpty);
    return;
  }
  if (!may_write(call, path, "RemoveDirectory")) {
    call.ret(0);
    return;
  }
  if (!std::filesystem::remove(path.host->path, error)) {
    fail(call, files::win32_error(error.value()));
    return;
  }
  call.ret(1);
}

void remove_directory_a(abi::GuestCall &call, process::Process &process) {
  remove_directory(call, process, false);
}

void remove_directory_w(abi::GuestCall &call, process::Process &process) {
  remove_directory(call, process, true);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CreateDirectoryA"}, create_directory_a, 2},
    imports::Service{{"kernel32.dll", "CreateDirectoryW"}, create_directory_w, 2},
    imports::Service{{"kernel32.dll", "RemoveDirectoryA"}, remove_directory_a, 1},
    imports::Service{{"kernel32.dll", "RemoveDirectoryW"}, remove_directory_w, 1},
};

} // namespace

std::span<const imports::Service> kernel32_directories() {
  return kServices;
}

} // namespace win32guest::services
