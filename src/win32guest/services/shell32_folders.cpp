#include "win32guest/services/shell32_folders.hpp"

#include "win32guest/com/guid.hpp"
#include "win32guest/files/known_folders.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <system_error>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kMaxPath = 260;
constexpr std::uint32_t kCsidlFolderMask = 0xff;
constexpr std::uint32_t kCsidlFlagDontVerify = 0x4000;
constexpr std::uint32_t kOk = 0;
// HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), as Windows 7 reports a folder that does not exist.
constexpr std::uint32_t kFolderMissing = 0x80070002;
constexpr std::uint32_t kOutOfMemory = 0x8007000e; // E_OUTOFMEMORY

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

// FOLDERIDs and the CSIDL each one shares its path with.
struct KnownFolderId {
  com::Guid id;
  std::uint32_t csidl;
};

constexpr std::array kKnownFolderIds{
    KnownFolderId{.id = com::guid("F1B32785-6FBA-4FCF-9D55-7B8E7F157091"), .csidl = 0x1c}, // LocalAppData
    KnownFolderId{.id = com::guid("3EB685DB-65F9-4CF6-A03A-E3EF65729F3D"), .csidl = 0x1a}, // RoamingAppData
    KnownFolderId{.id = com::guid("FDD39AD0-238F-46AF-ADB4-6C85480369C7"), .csidl = 0x05}, // Documents
    KnownFolderId{.id = com::guid("62AB5D82-FDC1-4DC3-A9DD-070D1D495D97"), .csidl = 0x23}, // ProgramData
};

// The folder of the FOLDERID at `address`.
std::string_view folder_of(const memory::AddressSpace &memory, std::uint32_t address) {
  const auto id = com::load_guid(memory, address);
  if (!id) {
    throw std::runtime_error("a FOLDERID is unmapped");
  }
  const auto *const known = std::ranges::find(kKnownFolderIds, *id, &KnownFolderId::id);
  if (known == kKnownFolderIds.end()) {
    throw std::runtime_error(std::format("FOLDERID {} is not modelled", com::guid_text(*id)));
  }
  const auto folder = files::known_folder(known->csidl);
  if (!folder) {
    throw std::logic_error("a FOLDERID's CSIDL has no folder");
  }
  return *folder;
}

// (FOLDERID, flags, token, path out): the path comes from CoTaskMemAlloc's heap.
void get_known_folder_path(abi::GuestCall &call, process::Process &process) {
  if (call.arg(2) != 0) {
    throw std::runtime_error("SHGetKnownFolderPath for another user's token is not modelled");
  }
  const memory::AddressSpace &memory = call.memory();
  const std::string_view folder = folder_of(memory, call.arg(0));
  store32(memory, call.arg(3), 0);
  if (!folder_present(process, folder)) {
    call.ret(kFolderMissing);
    return;
  }
  const std::u16string text = wide(folder);
  const auto units = static_cast<std::uint32_t>(text.size()) + 1;
  memory::GuestHeaps &heaps = process.heaps();
  const auto block = heaps.allocate(heaps.process_heap(), units * sizeof(char16_t), false);
  if (!block) {
    call.ret(kOutOfMemory);
    return;
  }
  copy_wide(memory, {.address = *block, .capacity = units}, text);
  store32(memory, call.arg(3), *block);
  call.ret(kOk);
}

constexpr std::array kServices{
    imports::Service{{"shell32.dll", "SHGetFolderPathA"}, get_folder_path_a, 5},
    imports::Service{{"shell32.dll", "SHGetFolderPathW"}, get_folder_path_w, 5},
    imports::Service{{"shell32.dll", "SHGetKnownFolderPath"}, get_known_folder_path, 4},
};

} // namespace

std::span<const imports::Service> shell32_folders() {
  return kServices;
}

} // namespace win32guest::services
