#include "win32guest/services/kernel32_directories.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <system_error>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorPathNotFound = 3;
constexpr std::uint32_t kErrorAccessDenied = 5;
constexpr std::uint32_t kErrorDirNotEmpty = 145;
constexpr std::uint32_t kErrorAlreadyExists = 183;

std::string path_arg(abi::GuestCall &call, bool wide_strings) {
  return wide_strings ? utf8_from_wide(call.wide_string_arg(0)) : utf8_from_ansi(call.string_arg(0));
}

void fail(abi::GuestCall &call, std::uint32_t error) {
  call.set_last_error(error);
  call.ret(0);
}

// The security attributes argument is ignored: the host directory takes the user's defaults.
void create_directory(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string guest = process.full_guest_path(path_arg(call, wide_strings));
  const auto host = process.paths().host_path(guest);
  std::error_code error;
  if (!host || !std::filesystem::is_directory(host->parent_path(), error)) {
    fail(call, kErrorPathNotFound);
    return;
  }
  if (std::filesystem::exists(*host, error)) {
    fail(call, kErrorAlreadyExists);
    return;
  }
  if (!std::filesystem::create_directory(*host, error)) {
    lucent::warn("files", "CreateDirectory({}) failed: {}", guest, error.message());
    fail(call, kErrorAccessDenied);
    return;
  }
  lucent::info("files", "created directory {}", guest);
  call.ret(1);
}

void create_directory_a(abi::GuestCall &call, process::Process &process) {
  create_directory(call, process, false);
}

void create_directory_w(abi::GuestCall &call, process::Process &process) {
  create_directory(call, process, true);
}

void remove_directory(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string guest = process.full_guest_path(path_arg(call, wide_strings));
  const auto host = process.paths().host_path(guest);
  std::error_code error;
  if (!host || !std::filesystem::is_directory(*host, error)) {
    fail(call, kErrorPathNotFound);
    return;
  }
  if (!std::filesystem::is_empty(*host, error)) {
    fail(call, kErrorDirNotEmpty);
    return;
  }
  if (!std::filesystem::remove(*host, error)) {
    lucent::warn("files", "RemoveDirectory({}) failed: {}", guest, error.message());
    fail(call, kErrorAccessDenied);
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
