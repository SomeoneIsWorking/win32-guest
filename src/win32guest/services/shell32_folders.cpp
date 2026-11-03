#include "win32guest/services/shell32_folders.hpp"

#include "win32guest/files/known_folders.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <system_error>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kMaxPath = 260;
constexpr std::uint32_t kCsidlFolderMask = 0xff;
constexpr std::uint32_t kCsidlFlagDontVerify = 0x4000;
constexpr std::uint32_t kOk = 0;
// HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), as Windows 7 reports a folder that does not exist.
constexpr std::uint32_t kFolderMissing = 0x80070002;

// Whether `guest` exists, creating it on a writable mount as a Windows profile always has it.
bool folder_present(process::Process &process, std::string_view guest) {
  const auto host = process.paths().host_path(guest);
  if (!host) {
    return false;
  }
  std::error_code error;
  if (std::filesystem::is_directory(host->path, error)) {
    return true;
  }
  if (!host->writable) {
    return false;
  }
  std::filesystem::create_directories(host->path, error);
  if (error) {
    lucent::warn("files", "cannot create {} at {}: {}", guest, host->path.string(), error.message());
    return false;
  }
  lucent::info("files", "created {} at {}", guest, host->path.string());
  return true;
}

// (window, CSIDL with flags, token, SHGFP_TYPE, MAX_PATH buffer)
void get_folder_path(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::uint32_t csidl = call.arg(1);
  if (call.arg(2) != 0) {
    throw std::runtime_error("SHGetFolderPath for another user's token is not modelled");
  }
  const auto folder = files::known_folder(csidl & kCsidlFolderMask);
  if (!folder) {
    throw std::runtime_error(std::format("CSIDL {:#x} is not modelled", csidl));
  }
  if ((csidl & kCsidlFlagDontVerify) == 0 && !folder_present(process, *folder)) {
    call.ret(kFolderMissing);
    return;
  }
  const CharacterBuffer buffer{call.arg(4), kMaxPath};
  if (wide_strings) {
    copy_wide(call.memory(), buffer, wide(*folder));
  } else {
    copy_narrow(call.memory(), buffer, ansi(*folder));
  }
  call.ret(kOk);
}

void get_folder_path_a(abi::GuestCall &call, process::Process &process) {
  get_folder_path(call, process, false);
}

void get_folder_path_w(abi::GuestCall &call, process::Process &process) {
  get_folder_path(call, process, true);
}

constexpr std::array kServices{
    imports::Service{{"shell32.dll", "SHGetFolderPathA"}, get_folder_path_a, 5},
    imports::Service{{"shell32.dll", "SHGetFolderPathW"}, get_folder_path_w, 5},
};

} // namespace

std::span<const imports::Service> shell32_folders() {
  return kServices;
}

} // namespace win32guest::services
