#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/files/path_map.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace win32guest::services {

// A file service's path argument, made absolute against the current directory, and the host path
// it names; `host` is empty when no mount holds it.
struct ResolvedPath {
  std::string guest;
  std::optional<files::HostPath> host;
};
[[nodiscard]] ResolvedPath
resolve_path(abi::GuestCall &call, process::Process &process, unsigned index, bool wide_strings);

// The error for a path that does not exist: ERROR_PATH_NOT_FOUND when its directory is missing or
// no mount holds it, else ERROR_FILE_NOT_FOUND.
[[nodiscard]] std::uint32_t missing_error(const ResolvedPath &path);

// Whether a change to `path` is allowed; when not, logs it and sets ERROR_ACCESS_DENIED.
[[nodiscard]] bool may_write(abi::GuestCall &call, const ResolvedPath &path, std::string_view operation);

} // namespace win32guest::services
