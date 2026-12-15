#include "win32guest/services/guest_files.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/files/win32_error.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <filesystem>
#include <system_error>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kAttributeDirectory = 0x10;
constexpr std::uint32_t kAttributeArchive = 0x20;

} // namespace

ResolvedPath resolve_path(abi::GuestCall &call, process::Process &process, unsigned index, bool wide_strings) {
  const std::string text =
      wide_strings ? utf8_from_wide(call.wide_string_arg(index)) : utf8_from_ansi(call.string_arg(index));
  std::string guest = process.full_guest_path(text);
  auto host = process.paths().host_path(guest);
  const bool above = !host && process.paths().above_mount(guest);
  return {.guest = std::move(guest), .host = std::move(host), .above_mount = above};
}

std::uint32_t missing_error(const ResolvedPath &path) {
  std::error_code error;
  if (!path.host || !std::filesystem::is_directory(path.host->path.parent_path(), error)) {
    return kErrorPathNotFound;
  }
  return kErrorFileNotFound;
}

bool may_write(abi::GuestCall &call, const ResolvedPath &path, std::string_view operation) {
  if (path.host && path.host->writable) {
    return true;
  }
  lucent::warn("files", "{} refused on read-only {}", operation, path.guest);
  call.set_last_error(kErrorAccessDenied);
  return false;
}

std::optional<files::HostFile::Stat> path_status(abi::GuestCall &call, const ResolvedPath &path) {
  files::HostFile::Stat stat{};
  if (path.above_mount) {
    stat.directory = true;
    return stat;
  }
  const int error = path.host ? files::HostFile::stat(path.host->path, stat) : ENOENT;
  if (error != 0) {
    call.set_last_error(error == ENOENT ? missing_error(path) : files::win32_error(error));
    return std::nullopt;
  }
  return stat;
}

std::uint32_t file_attributes(const files::HostFile::Stat &stat) {
  return (stat.directory ? kAttributeDirectory : kAttributeArchive) | (stat.writable ? 0 : kAttributeReadonly);
}

bool store_attribute_data(const memory::AddressSpace &memory,
                          std::uint32_t address,
                          const files::HostFile::Stat &stat) {
  const std::vector<std::uint8_t> zeros(kAttributeDataBytes, 0);
  return memory.write(address, zeros) && memory.write32(address, file_attributes(stat)) &&
         memory.write64(address + 4, stat.write_file_time) && memory.write64(address + 12, stat.access_file_time) &&
         memory.write64(address + 20, stat.write_file_time) &&
         memory.write32(address + 28, static_cast<std::uint32_t>(stat.size >> 32)) &&
         memory.write32(address + 32, static_cast<std::uint32_t>(stat.size));
}

} // namespace win32guest::services
