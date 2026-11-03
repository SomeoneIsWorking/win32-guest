#include "win32guest/services/kernel32_find_files.hpp"

#include "win32guest/files/directory_search.hpp"
#include "win32guest/files/win32_error.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/guest_files.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kInvalidHandleValue = 0xffffffff;
constexpr std::uint32_t kErrorInvalidHandle = 6;
constexpr std::uint32_t kErrorNoMoreFiles = 18;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kErrorNoAccess = 998;
// WIN32_FIND_DATA: the attribute data, two reserved words, cFileName[260], cAlternateFileName[14].
constexpr std::uint32_t kFindName = 0x2c;
constexpr std::uint32_t kMaxPath = 260;
constexpr std::uint32_t kFindDataBytesA = 320;
constexpr std::uint32_t kFindDataBytesW = 592;
// FINDEX_INFO_LEVELS and FINDEX_SEARCH_OPS this layer answers; FIND_FIRST_EX_CASE_SENSITIVE.
constexpr std::uint32_t kInfoBasic = 1;
constexpr std::uint32_t kSearchLimitToDirectories = 1;
constexpr std::uint32_t kFindCaseSensitive = 1;
// A drive root, "X:\", is the one directory without "." and "..".
constexpr std::size_t kDriveRootLength = 3;

// Fills WIN32_FIND_DATA; false when the buffer is unmapped.
bool store_entry(abi::GuestCall &call,
                 std::uint32_t data,
                 const files::DirectorySearch::Entry &entry,
                 bool wide_strings) {
  const std::vector<std::uint8_t> zeros(wide_strings ? kFindDataBytesW : kFindDataBytesA, 0);
  if (!call.memory().write(data, zeros) || !store_attribute_data(call.memory(), data, entry.stat)) {
    return false;
  }
  const CharacterBuffer name{data + kFindName, kMaxPath};
  if (wide_strings) {
    copy_wide(call.memory(), name, wide(entry.name));
  } else {
    copy_narrow(call.memory(), name, ansi(entry.name));
  }
  return true;
}

// Starts the search a FindFirstFile path names and returns its handle with the first entry stored.
void find_first(abi::GuestCall &call, process::Process &process, std::uint32_t data, bool wide_strings) {
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  const std::size_t separator = path.guest.rfind('\\');
  const std::string pattern = separator == std::string::npos ? std::string() : path.guest.substr(separator + 1);
  std::string directory = path.guest.substr(0, separator);
  if (directory.size() < kDriveRootLength) {
    directory += '\\';
  }
  const auto host = process.paths().host_path(directory);
  std::error_code error;
  if (pattern.empty() || !host || !std::filesystem::is_directory(host->path, error)) {
    call.set_last_error(pattern.empty() ? files::kErrorFileNotFound : files::kErrorPathNotFound);
    call.ret(kInvalidHandleValue);
    return;
  }
  const auto started = files::DirectorySearch::start(host->path, pattern, directory.size() > kDriveRootLength);
  if (started.search == nullptr) {
    call.set_last_error(files::win32_error(started.error));
    call.ret(kInvalidHandleValue);
    return;
  }
  const files::DirectorySearch::Entry *first = started.search->next();
  lucent::debug("files", "FindFirstFile({}) -> {}", path.guest, first == nullptr ? "nothing" : first->name);
  if (first == nullptr) {
    call.set_last_error(files::kErrorFileNotFound);
    call.ret(kInvalidHandleValue);
    return;
  }
  if (!store_entry(call, data, *first, wide_strings)) {
    call.set_last_error(kErrorNoAccess);
    call.ret(kInvalidHandleValue);
    return;
  }
  call.set_last_error(0);
  call.ret(process.handles().insert(started.search));
}

// (name, WIN32_FIND_DATA)
void find_first_file_a(abi::GuestCall &call, process::Process &process) {
  find_first(call, process, call.arg(1), false);
}

void find_first_file_w(abi::GuestCall &call, process::Process &process) {
  find_first(call, process, call.arg(1), true);
}

// (name, info level, WIN32_FIND_DATA, search op, search filter, flags)
void find_first_file_ex(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  if (call.arg(1) > kInfoBasic || call.arg(3) > kSearchLimitToDirectories || call.arg(4) != 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(kInvalidHandleValue);
    return;
  }
  if ((call.arg(5) & kFindCaseSensitive) != 0) {
    throw std::runtime_error("case-sensitive FindFirstFileEx is not modelled");
  }
  // Limiting to directories is advisory, and NTFS returns files too.
  find_first(call, process, call.arg(2), wide_strings);
}

void find_first_file_ex_a(abi::GuestCall &call, process::Process &process) {
  find_first_file_ex(call, process, false);
}

void find_first_file_ex_w(abi::GuestCall &call, process::Process &process) {
  find_first_file_ex(call, process, true);
}

// (handle, WIN32_FIND_DATA)
void find_next_file(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const auto search = process.handles().get<files::DirectorySearch>(call.arg(0));
  if (search == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const files::DirectorySearch::Entry *entry = search->next();
  if (entry == nullptr) {
    call.set_last_error(kErrorNoMoreFiles);
    call.ret(0);
    return;
  }
  if (!store_entry(call, call.arg(1), *entry, wide_strings)) {
    call.set_last_error(kErrorNoAccess);
    call.ret(0);
    return;
  }
  call.ret(1);
}

void find_next_file_a(abi::GuestCall &call, process::Process &process) {
  find_next_file(call, process, false);
}

void find_next_file_w(abi::GuestCall &call, process::Process &process) {
  find_next_file(call, process, true);
}

void find_close(abi::GuestCall &call, process::Process &process) {
  if (process.handles().get<files::DirectorySearch>(call.arg(0)) == nullptr || !process.handles().close(call.arg(0))) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "FindFirstFileA"}, find_first_file_a, 2},
    imports::Service{{"kernel32.dll", "FindFirstFileW"}, find_first_file_w, 2},
    imports::Service{{"kernel32.dll", "FindFirstFileExA"}, find_first_file_ex_a, 6},
    imports::Service{{"kernel32.dll", "FindFirstFileExW"}, find_first_file_ex_w, 6},
    imports::Service{{"kernel32.dll", "FindNextFileA"}, find_next_file_a, 2},
    imports::Service{{"kernel32.dll", "FindNextFileW"}, find_next_file_w, 2},
    imports::Service{{"kernel32.dll", "FindClose"}, find_close, 1},
};

} // namespace

std::span<const imports::Service> kernel32_find_files() {
  return kServices;
}

} // namespace win32guest::services
