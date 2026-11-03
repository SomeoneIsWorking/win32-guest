#include "win32guest/files/known_folders.hpp"

#include <array>
#include <utility>

namespace win32guest::files {
namespace {

constexpr std::array<std::pair<std::uint32_t, std::string_view>, 17> kFolders{{
    {0x05, "C:\\Users\\Player\\Documents"},
    {0x0d, "C:\\Users\\Player\\Music"},
    {0x0e, "C:\\Users\\Player\\Videos"},
    {0x10, "C:\\Users\\Player\\Desktop"},
    {0x14, "C:\\Windows\\Fonts"},
    {0x1a, kRoamingAppDataFolder},
    {0x1c, kLocalAppDataFolder},
    {0x23, kProgramDataFolder},
    {0x24, kWindowsFolder},
    {0x25, kSystemFolder},
    {0x26, kProgramFilesFolder},
    {0x27, "C:\\Users\\Player\\Pictures"},
    {0x28, kProfileFolder},
    {0x2a, kProgramFilesFolder},
    {0x2b, kCommonFilesFolder},
    {0x2c, kCommonFilesFolder},
    {0x2e, "C:\\Users\\Public\\Documents"},
}};

} // namespace

std::optional<std::string_view> known_folder(std::uint32_t csidl) {
  for (const auto &[id, path] : kFolders) {
    if (id == csidl) {
      return path;
    }
  }
  return std::nullopt;
}

} // namespace win32guest::files
