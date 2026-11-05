#include "win32guest/services/kernel32_file_moves.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/files/win32_error.hpp"
#include "win32guest/services/guest_files.hpp"

#include <array>
#include <cerrno>
#include <filesystem>
#include <optional>
#include <system_error>

namespace win32guest::services {
namespace {

using process::Process;

void fail(abi::GuestCall &call, std::uint32_t error) {
  call.set_last_error(error);
  call.ret(0);
}

// The host path of a destination that can be written; empty with the error set when not.
std::optional<std::filesystem::path>
writable_target(abi::GuestCall &call, const ResolvedPath &target, std::string_view operation) {
  if (!target.host) {
    call.set_last_error(missing_error(target));
    return std::nullopt;
  }
  if (!may_write(call, target, operation)) {
    return std::nullopt;
  }
  return target.host->path;
}

// (existing, new, fail if the new file exists)
void copy_file_w(abi::GuestCall &call, Process &process) {
  const ResolvedPath source = resolve_path(call, process, 0, true);
  const auto from = source.host;
  const auto to = writable_target(call, resolve_path(call, process, 1, true), "CopyFile");
  if (!path_status(call, source) || !from || !to) {
    call.ret(0);
    return;
  }
  std::error_code error;
  const std::filesystem::copy_options options =
      call.arg(2) != 0 ? std::filesystem::copy_options::none : std::filesystem::copy_options::overwrite_existing;
  std::filesystem::copy_file(from->path, *to, options, error);
  if (error) {
    fail(call, error.value() == EEXIST ? kErrorFileExists : files::win32_error(error.value()));
    return;
  }
  call.ret(1);
}

// (existing, new): the new name must be free.
void move_file_w(abi::GuestCall &call, Process &process) {
  const ResolvedPath source = resolve_path(call, process, 0, true);
  const auto from = source.host;
  const auto to = writable_target(call, resolve_path(call, process, 1, true), "MoveFile");
  if (!path_status(call, source) || !from || !to || !may_write(call, source, "MoveFile")) {
    call.ret(0);
    return;
  }
  std::error_code error;
  if (std::filesystem::exists(*to, error)) {
    fail(call, kErrorAlreadyExists);
    return;
  }
  std::filesystem::rename(from->path, *to, error);
  if (error.value() == EXDEV) {
    error.clear();
    std::filesystem::copy(from->path, *to, std::filesystem::copy_options::recursive, error);
    if (!error) {
      std::filesystem::remove_all(from->path, error);
    }
  }
  if (error) {
    fail(call, files::win32_error(error.value()));
    return;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CopyFileW"}, copy_file_w, 3},
    imports::Service{{"kernel32.dll", "MoveFileW"}, move_file_w, 2},
};

} // namespace

std::span<const imports::Service> kernel32_file_moves() {
  return kServices;
}

} // namespace win32guest::services
