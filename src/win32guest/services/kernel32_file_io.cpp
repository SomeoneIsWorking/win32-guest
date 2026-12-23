#include "win32guest/services/kernel32_file_io.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/files/host_file.hpp"
#include "win32guest/files/win32_error.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/guest_files.hpp"

#include <lucent/log.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <format>
#include <limits>
#include <span>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kInvalidHandleValue = 0xffffffff;
constexpr std::uint32_t kInvalidSetFilePointer = 0xffffffff;
constexpr std::uint32_t kInvalidFileSize = 0xffffffff;
constexpr std::uint32_t kInvalidFileAttributes = 0xffffffff;
// dwDesiredAccess bits that read or change the file's data.
constexpr std::uint32_t kReadAccess = 0x80000000 | 0x10000000 | 0x20000000 | 0x0001;
constexpr std::uint32_t kWriteAccess = 0x40000000 | 0x10000000 | 0x0002 | 0x0004;
// dwFlagsAndAttributes: flags this layer cannot honour, and the one that opens a directory.
constexpr std::uint32_t kFlagOverlapped = 0x40000000;
constexpr std::uint32_t kFlagDeleteOnClose = 0x04000000;
constexpr std::uint32_t kFlagBackupSemantics = 0x02000000;
// OVERLAPPED.Offset and OffsetHigh, the position a read or write on a synchronous handle starts at.
constexpr std::uint32_t kOverlappedOffset = 0x08;
// FILE_INFO_BY_HANDLE_CLASS values and the structures they fill.
constexpr std::uint32_t kFileBasicInfo = 0;
constexpr std::uint32_t kFileStandardInfo = 1;
constexpr std::size_t kFileBasicInfoBytes = 40;
constexpr std::size_t kFileStandardInfoBytes = 24;
constexpr std::size_t kStandardInfoDirectory = 21;

std::optional<files::HostFile::Disposition> disposition_of(std::uint32_t value) {
  switch (value) {
  case 1:
    return files::HostFile::Disposition::CreateNew;
  case 2:
    return files::HostFile::Disposition::CreateAlways;
  case 3:
    return files::HostFile::Disposition::OpenExisting;
  case 4:
    return files::HostFile::Disposition::OpenAlways;
  case 5:
    return files::HostFile::Disposition::TruncateExisting;
  default:
    return std::nullopt;
  }
}

void create_file(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::uint32_t access = call.arg(1);
  const std::uint32_t flags = call.arg(5);
  if ((flags & (kFlagOverlapped | kFlagDeleteOnClose)) != 0) {
    throw std::runtime_error(std::format("CreateFile flags {:#x} are not implemented", flags));
  }
  const auto disposition = disposition_of(call.arg(4));
  if (!disposition) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(kInvalidHandleValue);
    return;
  }
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  if (!path.host) {
    lucent::debug("files", "CreateFile({}) is outside every mount", path.guest);
    call.set_last_error(kErrorPathNotFound);
    call.ret(kInvalidHandleValue);
    return;
  }
  const files::HostFile::Access mode{(access & kReadAccess) != 0, (access & kWriteAccess) != 0};
  std::error_code error;
  const bool exists = std::filesystem::exists(path.host->path, error);
  const bool changes = mode.write || *disposition == files::HostFile::Disposition::CreateNew ||
                       *disposition == files::HostFile::Disposition::CreateAlways ||
                       (*disposition == files::HostFile::Disposition::OpenAlways && !exists);
  if (changes && !may_write(call, path, "CreateFile")) {
    call.ret(kInvalidHandleValue);
    return;
  }
  const auto opened = files::HostFile::open({
      .host = path.host->path,
      .guest = path.guest,
      .access = mode,
      .disposition = *disposition,
      .directory = (flags & kFlagBackupSemantics) != 0,
  });
  lucent::debug("files", "CreateFile({}, {:#x}, {}) -> {}", path.guest, access, call.arg(4), opened.error);
  if (opened.file == nullptr) {
    call.set_last_error(opened.error == ENOENT ? missing_error(path) : files::win32_error(opened.error));
    call.ret(kInvalidHandleValue);
    return;
  }
  const bool reopened = opened.existed && (*disposition == files::HostFile::Disposition::CreateAlways ||
                                           *disposition == files::HostFile::Disposition::OpenAlways);
  call.set_last_error(reopened ? kErrorAlreadyExists : 0);
  call.ret(process.handles().insert(opened.file));
}

void create_file_a(abi::GuestCall &call, process::Process &process) {
  create_file(call, process, false);
}

void create_file_w(abi::GuestCall &call, process::Process &process) {
  create_file(call, process, true);
}

std::shared_ptr<files::HostFile> file_arg(abi::GuestCall &call, process::Process &process) {
  auto file = process.handles().get<files::HostFile>(call.arg(0));
  if (file == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
  }
  return file;
}

// A synchronous handle given an OVERLAPPED starts at its offset.
bool seek_overlapped(abi::GuestCall &call, const files::HostFile &file, std::uint32_t overlapped) {
  if (overlapped == 0) {
    return true;
  }
  const std::uint64_t offset = load32(call.memory(), overlapped + kOverlappedOffset) |
                               (std::uint64_t{load32(call.memory(), overlapped + kOverlappedOffset + 4)} << 32);
  std::uint64_t position = 0;
  const int error = file.seek(static_cast<std::int64_t>(offset), files::HostFile::Origin::Begin, position);
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
    return false;
  }
  return true;
}

// Fills `bytes` from the file's position, with the guest lock released: the disk may take seconds, and the other guest
// threads, the mixer among them, run on meanwhile.
int read_from(process::Process &process,
              const files::HostFile &file,
              std::span<std::uint8_t> bytes,
              std::size_t &done) {
  files::HostFile::Part part{};
  if (!file.take_part(bytes.size(), part)) {
    return file.read(bytes, done);
  }
  const process::GuestLock::Released released(process.guest_lock());
  return file.read_at(part.offset, bytes.first(part.size), done);
}

// (handle, buffer, count, done, overlapped)
void read_file(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  if (file == nullptr || !seek_overlapped(call, *file, call.arg(4))) {
    call.ret(0);
    return;
  }
  std::vector<std::uint8_t> bytes(call.arg(2));
  std::size_t done = 0;
  const int error = read_from(process, *file, bytes, done);
  if (error == 0 && !call.memory().write(call.arg(1), std::span(bytes).first(done))) {
    call.set_last_error(kErrorNoAccess);
    call.ret(0);
    return;
  }
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), static_cast<std::uint32_t>(done));
  }
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
  }
  call.ret(error == 0 ? 1 : 0);
}

void write_file(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  if (file == nullptr || !seek_overlapped(call, *file, call.arg(4))) {
    call.ret(0);
    return;
  }
  std::vector<std::uint8_t> bytes(call.arg(2));
  if (!call.memory().read(call.arg(1), bytes)) {
    call.set_last_error(kErrorNoAccess);
    call.ret(0);
    return;
  }
  std::size_t done = 0;
  const int error = file->write(bytes, done);
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), static_cast<std::uint32_t>(done));
  }
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
  }
  call.ret(error == 0 ? 1 : 0);
}

std::optional<files::HostFile::Origin> origin_of(std::uint32_t method) {
  switch (method) {
  case 0:
    return files::HostFile::Origin::Begin;
  case 1:
    return files::HostFile::Origin::Current;
  case 2:
    return files::HostFile::Origin::End;
  default:
    return std::nullopt;
  }
}

// A file pointer move: the signed distance and the FILE_BEGIN/CURRENT/END method.
struct PointerMove {
  std::int64_t distance;
  std::uint32_t method;
};

// The landing position, or empty with the last error set.
std::optional<std::uint64_t> move_pointer(abi::GuestCall &call, const files::HostFile &file, PointerMove move) {
  const auto origin = origin_of(move.method);
  if (!origin) {
    call.set_last_error(kErrorInvalidParameter);
    return std::nullopt;
  }
  std::uint64_t position = 0;
  const int error = file.seek(move.distance, *origin, position);
  if (error != 0) {
    call.set_last_error(error == EINVAL ? kErrorNegativeSeek : files::win32_error(error));
    return std::nullopt;
  }
  return position;
}

// (handle, low distance, high distance pointer, method); the low half is signed alone.
void set_file_pointer(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  if (file == nullptr) {
    call.ret(kInvalidSetFilePointer);
    return;
  }
  const std::uint32_t high_pointer = call.arg(2);
  const std::int64_t distance =
      high_pointer == 0
          ? std::int64_t{static_cast<std::int32_t>(call.arg(1))}
          : static_cast<std::int64_t>((std::uint64_t{load32(call.memory(), high_pointer)} << 32) | call.arg(1));
  const auto position = move_pointer(call, *file, {distance, call.arg(3)});
  if (!position) {
    call.ret(kInvalidSetFilePointer);
    return;
  }
  if (high_pointer != 0) {
    store32(call.memory(), high_pointer, static_cast<std::uint32_t>(*position >> 32));
  } else if (*position > std::numeric_limits<std::uint32_t>::max()) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(kInvalidSetFilePointer);
    return;
  }
  call.set_last_error(0);
  call.ret(static_cast<std::uint32_t>(*position));
}

// (handle, LARGE_INTEGER distance as two words, new position pointer, method)
void set_file_pointer_ex(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  if (file == nullptr) {
    call.ret(0);
    return;
  }
  const auto distance = static_cast<std::int64_t>((std::uint64_t{call.arg(2)} << 32) | call.arg(1));
  const auto position = move_pointer(call, *file, {distance, call.arg(4)});
  if (!position) {
    call.ret(0);
    return;
  }
  if (call.arg(3) != 0) {
    store64(call.memory(), call.arg(3), *position);
  }
  call.ret(1);
}

std::optional<files::HostFile::Stat> status_of(abi::GuestCall &call, const files::HostFile &file) {
  files::HostFile::Stat stat{};
  const int error = file.status(stat);
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
    return std::nullopt;
  }
  return stat;
}

void get_file_size(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  const auto stat = file == nullptr ? std::nullopt : status_of(call, *file);
  if (!stat) {
    call.ret(kInvalidFileSize);
    return;
  }
  if (call.arg(1) != 0) {
    store32(call.memory(), call.arg(1), static_cast<std::uint32_t>(stat->size >> 32));
  }
  call.set_last_error(0);
  call.ret(static_cast<std::uint32_t>(stat->size));
}

void get_file_size_ex(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  const auto stat = file == nullptr ? std::nullopt : status_of(call, *file);
  if (!stat) {
    call.ret(0);
    return;
  }
  store64(call.memory(), call.arg(1), stat->size);
  call.ret(1);
}

// (handle, creation, last access, last write); the host keeps no creation time, so it is the
// last write.
void get_file_time(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  const auto stat = file == nullptr ? std::nullopt : status_of(call, *file);
  if (!stat) {
    call.ret(0);
    return;
  }
  const std::array<std::pair<std::uint32_t, std::uint64_t>, 3> times{{
      {call.arg(1), stat->write_file_time},
      {call.arg(2), stat->access_file_time},
      {call.arg(3), stat->write_file_time},
  }};
  for (const auto &[address, value] : times) {
    if (address != 0) {
      store64(call.memory(), address, value);
    }
  }
  call.ret(1);
}

// FILE_BASIC_INFO: creation, access, write and change times, then the attributes.
bool store_basic_info(abi::GuestCall &call, std::uint32_t address, const files::HostFile::Stat &stat) {
  std::array<std::uint8_t, kFileBasicInfoBytes> info{};
  const std::array times{stat.write_file_time, stat.access_file_time, stat.write_file_time, stat.write_file_time};
  std::memcpy(info.data(), times.data(), sizeof(times));
  const std::uint32_t attributes = file_attributes(stat);
  std::memcpy(info.data() + sizeof(times), &attributes, sizeof(attributes));
  return call.memory().write(address, info);
}

// FILE_STANDARD_INFO: allocation and file sizes, links, delete pending, directory.
bool store_standard_info(abi::GuestCall &call, std::uint32_t address, const files::HostFile::Stat &stat) {
  std::array<std::uint8_t, kFileStandardInfoBytes> info{};
  const std::uint64_t size = stat.directory ? 0 : stat.size;
  const std::array sizes{size, size};
  std::memcpy(info.data(), sizes.data(), sizeof(sizes));
  const std::uint32_t links = 1;
  std::memcpy(info.data() + sizeof(sizes), &links, sizeof(links));
  info[kStandardInfoDirectory] = stat.directory ? 1 : 0;
  return call.memory().write(address, info);
}

// (handle, class, buffer, size)
void get_file_information_by_handle_ex(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t information = call.arg(1);
  if (information != kFileBasicInfo && information != kFileStandardInfo) {
    throw std::runtime_error(std::format("GetFileInformationByHandleEx class {} is not implemented", information));
  }
  if (call.arg(3) < (information == kFileBasicInfo ? kFileBasicInfoBytes : kFileStandardInfoBytes)) {
    call.set_last_error(kErrorBadLength);
    call.ret(0);
    return;
  }
  const auto file = file_arg(call, process);
  const auto stat = file == nullptr ? std::nullopt : status_of(call, *file);
  if (!stat) {
    call.ret(0);
    return;
  }
  const bool stored = information == kFileBasicInfo ? store_basic_info(call, call.arg(2), *stat)
                                                    : store_standard_info(call, call.arg(2), *stat);
  if (!stored) {
    call.set_last_error(kErrorNoAccess);
  }
  call.ret(stored ? 1 : 0);
}

void flush_file_buffers(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  const int error = file == nullptr ? 0 : file->sync();
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
  }
  call.ret(file != nullptr && error == 0 ? 1 : 0);
}

void set_end_of_file(abi::GuestCall &call, process::Process &process) {
  const auto file = file_arg(call, process);
  const int error = file == nullptr ? 0 : file->truncate_here();
  if (error != 0) {
    call.set_last_error(files::win32_error(error));
  }
  call.ret(file != nullptr && error == 0 ? 1 : 0);
}

void get_file_attributes(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const auto stat = path_status(call, resolve_path(call, process, 0, wide_strings));
  call.ret(stat ? file_attributes(*stat) : kInvalidFileAttributes);
}

void get_file_attributes_a(abi::GuestCall &call, process::Process &process) {
  get_file_attributes(call, process, false);
}

void get_file_attributes_w(abi::GuestCall &call, process::Process &process) {
  get_file_attributes(call, process, true);
}

// (name, GetFileExInfoStandard, WIN32_FILE_ATTRIBUTE_DATA)
void get_file_attributes_ex(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  if (call.arg(1) != 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const auto stat = path_status(call, resolve_path(call, process, 0, wide_strings));
  if (!stat) {
    call.ret(0);
    return;
  }
  if (!store_attribute_data(call.memory(), call.arg(2), *stat)) {
    call.set_last_error(kErrorNoAccess);
    call.ret(0);
    return;
  }
  call.ret(1);
}

void get_file_attributes_ex_a(abi::GuestCall &call, process::Process &process) {
  get_file_attributes_ex(call, process, false);
}

void get_file_attributes_ex_w(abi::GuestCall &call, process::Process &process) {
  get_file_attributes_ex(call, process, true);
}

// Of the attributes only read-only has a host meaning, the owner's write permission.
void set_file_attributes(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  const auto stat = path_status(call, path);
  if (!stat || !path.host) {
    call.ret(0);
    return;
  }
  const bool read_only = (call.arg(1) & kAttributeReadonly) != 0;
  if (read_only == !stat->writable) {
    call.ret(1);
    return;
  }
  if (!may_write(call, path, "SetFileAttributes")) {
    call.ret(0);
    return;
  }
  std::error_code error;
  std::filesystem::permissions(path.host->path,
                               std::filesystem::perms::owner_write,
                               read_only ? std::filesystem::perm_options::remove : std::filesystem::perm_options::add,
                               error);
  if (error) {
    call.set_last_error(files::win32_error(error.value()));
    call.ret(0);
    return;
  }
  call.ret(1);
}

void set_file_attributes_a(abi::GuestCall &call, process::Process &process) {
  set_file_attributes(call, process, false);
}

void set_file_attributes_w(abi::GuestCall &call, process::Process &process) {
  set_file_attributes(call, process, true);
}

void delete_file(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const ResolvedPath path = resolve_path(call, process, 0, wide_strings);
  const auto stat = path_status(call, path);
  if (!stat || !path.host) {
    call.ret(0);
    return;
  }
  if (stat->directory) {
    call.set_last_error(kErrorAccessDenied);
    call.ret(0);
    return;
  }
  if (!may_write(call, path, "DeleteFile")) {
    call.ret(0);
    return;
  }
  std::error_code error;
  if (!std::filesystem::remove(path.host->path, error)) {
    call.set_last_error(files::win32_error(error.value()));
    call.ret(0);
    return;
  }
  call.ret(1);
}

void delete_file_a(abi::GuestCall &call, process::Process &process) {
  delete_file(call, process, false);
}

void delete_file_w(abi::GuestCall &call, process::Process &process) {
  delete_file(call, process, true);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CreateFileA"}, create_file_a, 7},
    imports::Service{{"kernel32.dll", "CreateFileW"}, create_file_w, 7},
    imports::Service{{"kernel32.dll", "ReadFile"}, read_file, 5},
    imports::Service{{"kernel32.dll", "WriteFile"}, write_file, 5},
    imports::Service{{"kernel32.dll", "SetFilePointer"}, set_file_pointer, 4},
    imports::Service{{"kernel32.dll", "SetFilePointerEx"}, set_file_pointer_ex, 5},
    imports::Service{{"kernel32.dll", "GetFileSize"}, get_file_size, 2},
    imports::Service{{"kernel32.dll", "GetFileSizeEx"}, get_file_size_ex, 2},
    imports::Service{{"kernel32.dll", "GetFileTime"}, get_file_time, 4},
    imports::Service{{"kernel32.dll", "GetFileInformationByHandleEx"}, get_file_information_by_handle_ex, 4},
    imports::Service{{"kernel32.dll", "FlushFileBuffers"}, flush_file_buffers, 1},
    imports::Service{{"kernel32.dll", "SetEndOfFile"}, set_end_of_file, 1},
    imports::Service{{"kernel32.dll", "GetFileAttributesA"}, get_file_attributes_a, 1},
    imports::Service{{"kernel32.dll", "GetFileAttributesW"}, get_file_attributes_w, 1},
    imports::Service{{"kernel32.dll", "GetFileAttributesExA"}, get_file_attributes_ex_a, 3},
    imports::Service{{"kernel32.dll", "GetFileAttributesExW"}, get_file_attributes_ex_w, 3},
    imports::Service{{"kernel32.dll", "SetFileAttributesA"}, set_file_attributes_a, 2},
    imports::Service{{"kernel32.dll", "SetFileAttributesW"}, set_file_attributes_w, 2},
    imports::Service{{"kernel32.dll", "DeleteFileA"}, delete_file_a, 1},
    imports::Service{{"kernel32.dll", "DeleteFileW"}, delete_file_w, 1},
};

} // namespace

std::span<const imports::Service> kernel32_file_io() {
  return kServices;
}

} // namespace win32guest::services
