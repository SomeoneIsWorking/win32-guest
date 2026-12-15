#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/files/host_file.hpp"
#include "win32guest/files/path_map.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace win32guest::services {

inline constexpr std::uint32_t kAttributeReadonly = 0x01;

// A file service's path argument, made absolute against the current directory, and the host path
// it names; `host` is empty when no mount holds it. `above_mount` is set for a directory above a
// mount's root (files::PathMap::above_mount), which exists for the guest though no mount holds it.
struct ResolvedPath {
  std::string guest;
  std::optional<files::HostPath> host;
  bool above_mount = false;
};
[[nodiscard]] ResolvedPath
resolve_path(abi::GuestCall &call, process::Process &process, unsigned index, bool wide_strings);

// The error for a path that does not exist: ERROR_PATH_NOT_FOUND when its directory is missing or
// no mount holds it, else ERROR_FILE_NOT_FOUND.
[[nodiscard]] std::uint32_t missing_error(const ResolvedPath &path);

// Whether a change to `path` is allowed; when not, logs it and sets ERROR_ACCESS_DENIED.
[[nodiscard]] bool may_write(abi::GuestCall &call, const ResolvedPath &path, std::string_view operation);

// The host status of `path`; empty with the error set when it cannot be read.
[[nodiscard]] std::optional<files::HostFile::Stat> path_status(abi::GuestCall &call, const ResolvedPath &path);

// The FILE_ATTRIBUTE_* word of a host status.
[[nodiscard]] std::uint32_t file_attributes(const files::HostFile::Stat &stat);

// WIN32_FILE_ATTRIBUTE_DATA, which also begins WIN32_FIND_DATA; false when `address` is unmapped.
inline constexpr std::uint32_t kAttributeDataBytes = 36;
[[nodiscard]] bool
store_attribute_data(const memory::AddressSpace &memory, std::uint32_t address, const files::HostFile::Stat &stat);

} // namespace win32guest::services
