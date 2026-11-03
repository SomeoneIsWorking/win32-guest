#include "win32guest/services/guest_files.hpp"

#include "win32guest/files/win32_error.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <filesystem>
#include <system_error>

namespace win32guest::services {

ResolvedPath resolve_path(abi::GuestCall &call, process::Process &process, unsigned index, bool wide_strings) {
  const std::string text =
      wide_strings ? utf8_from_wide(call.wide_string_arg(index)) : utf8_from_ansi(call.string_arg(index));
  std::string guest = process.full_guest_path(text);
  auto host = process.paths().host_path(guest);
  return {std::move(guest), std::move(host)};
}

std::uint32_t missing_error(const ResolvedPath &path) {
  std::error_code error;
  if (!path.host || !std::filesystem::is_directory(path.host->path.parent_path(), error)) {
    return files::kErrorPathNotFound;
  }
  return files::kErrorFileNotFound;
}

bool may_write(abi::GuestCall &call, const ResolvedPath &path, std::string_view operation) {
  if (path.host && path.host->writable) {
    return true;
  }
  lucent::warn("files", "{} refused on read-only {}", operation, path.guest);
  call.set_last_error(files::kErrorAccessDenied);
  return false;
}

} // namespace win32guest::services
