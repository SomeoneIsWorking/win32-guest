#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace win32guest::files {

// The standard folders of a Windows 7 session of user "Player", as a 32-bit process sees them.
inline constexpr std::string_view kWindowsFolder = "C:\\Windows";
inline constexpr std::string_view kSystemFolder = "C:\\Windows\\system32";
inline constexpr std::string_view kProgramFilesFolder = "C:\\Program Files (x86)";
inline constexpr std::string_view kCommonFilesFolder = "C:\\Program Files (x86)\\Common Files";
inline constexpr std::string_view kProgramDataFolder = "C:\\ProgramData";
inline constexpr std::string_view kPublicFolder = "C:\\Users\\Public";
inline constexpr std::string_view kProfileFolder = "C:\\Users\\Player";
inline constexpr std::string_view kRoamingAppDataFolder = "C:\\Users\\Player\\AppData\\Roaming";
inline constexpr std::string_view kLocalAppDataFolder = "C:\\Users\\Player\\AppData\\Local";
inline constexpr std::string_view kTempFolder = "C:\\Users\\Player\\AppData\\Local\\Temp";
inline constexpr std::string_view kUserName = "Player";

// The folder a CSIDL (without its flag bits) names, or empty when it is not modelled.
[[nodiscard]] std::optional<std::string_view> known_folder(std::uint32_t csidl);

} // namespace win32guest::files
