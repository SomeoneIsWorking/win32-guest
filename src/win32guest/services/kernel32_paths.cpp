#include "win32guest/services/kernel32_paths.hpp"

#include "win32guest/files/guest_path.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <filesystem>
#include <system_error>

namespace win32guest::services {
namespace {

constexpr std::string_view kWindowsDirectory = "C:\\Windows";
constexpr std::string_view kSystemDirectory = "C:\\Windows\\system32";
constexpr std::uint32_t kErrorPathNotFound = 3;

// The directory APIs' rule: the length stored, or the size needed with the terminator.
std::uint32_t answer(abi::GuestCall &call, CharacterBuffer buffer, std::string_view text, bool wide_strings) {
  const std::size_t length = wide_strings ? wide(text).size() : ansi(text).size();
  if (buffer.capacity <= length) {
    return static_cast<std::uint32_t>(length + 1);
  }
  const Copied copied =
      wide_strings ? copy_wide(call.memory(), buffer, wide(text)) : copy_narrow(call.memory(), buffer, ansi(text));
  return copied.length;
}

std::string text_arg(abi::GuestCall &call, unsigned index, bool wide_strings) {
  return wide_strings ? utf8_from_wide(call.wide_string_arg(index)) : utf8_from_ansi(call.string_arg(index));
}

// (buffer, size) APIs.
void windows_directory(abi::GuestCall &call, std::string_view text, bool wide_strings) {
  call.ret(answer(call, {call.arg(0), call.arg(1)}, text, wide_strings));
}

void get_windows_directory_a(abi::GuestCall &call, process::Process & /*process*/) {
  windows_directory(call, kWindowsDirectory, false);
}

void get_windows_directory_w(abi::GuestCall &call, process::Process & /*process*/) {
  windows_directory(call, kWindowsDirectory, true);
}

void get_system_directory_a(abi::GuestCall &call, process::Process & /*process*/) {
  windows_directory(call, kSystemDirectory, false);
}

void get_system_directory_w(abi::GuestCall &call, process::Process & /*process*/) {
  windows_directory(call, kSystemDirectory, true);
}

// (size, buffer) APIs.
void temp_path(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string temp = process.environment().get("TEMP").value_or(std::string(kWindowsDirectory) + "\\Temp");
  call.ret(answer(call, {call.arg(1), call.arg(0)}, temp + "\\", wide_strings));
}

void get_temp_path_a(abi::GuestCall &call, process::Process &process) {
  temp_path(call, process, false);
}

void get_temp_path_w(abi::GuestCall &call, process::Process &process) {
  temp_path(call, process, true);
}

void current_directory(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  call.ret(answer(call, {call.arg(1), call.arg(0)}, process.current_directory(), wide_strings));
}

void get_current_directory_a(abi::GuestCall &call, process::Process &process) {
  current_directory(call, process, false);
}

void get_current_directory_w(abi::GuestCall &call, process::Process &process) {
  current_directory(call, process, true);
}

void set_current(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  std::string path = files::full_path(process.current_directory(), text_arg(call, 0, wide_strings));
  while (path.size() > 3 && path.back() == '\\') {
    path.pop_back();
  }
  const auto host = process.paths().host_path(path);
  std::error_code error;
  if (!host || !std::filesystem::is_directory(*host, error)) {
    call.set_last_error(kErrorPathNotFound);
    call.ret(0);
    return;
  }
  process.set_current_directory(std::move(path));
  call.ret(1);
}

void set_current_directory_a(abi::GuestCall &call, process::Process &process) {
  set_current(call, process, false);
}

void set_current_directory_w(abi::GuestCall &call, process::Process &process) {
  set_current(call, process, true);
}

// (name, size, buffer, file part) API.
void full_path_name(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::string full = files::full_path(process.current_directory(), text_arg(call, 0, wide_strings));
  const std::uint32_t result = answer(call, {call.arg(2), call.arg(1)}, full, wide_strings);
  const std::uint32_t file_part = call.arg(3);
  if (file_part != 0 && result < call.arg(1)) {
    const std::size_t slash = full.rfind('\\');
    const bool directory = slash == full.size() - 1;
    const std::size_t offset =
        wide_strings ? wide(full.substr(0, slash + 1)).size() * 2 : ansi(full.substr(0, slash + 1)).size();
    store32(call.memory(), file_part, directory ? 0 : call.arg(2) + static_cast<std::uint32_t>(offset));
  }
  call.ret(result);
}

void get_full_path_name_a(abi::GuestCall &call, process::Process &process) {
  full_path_name(call, process, false);
}

void get_full_path_name_w(abi::GuestCall &call, process::Process &process) {
  full_path_name(call, process, true);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetWindowsDirectoryA"}, get_windows_directory_a, 2},
    imports::Service{{"kernel32.dll", "GetWindowsDirectoryW"}, get_windows_directory_w, 2},
    imports::Service{{"kernel32.dll", "GetSystemDirectoryA"}, get_system_directory_a, 2},
    imports::Service{{"kernel32.dll", "GetSystemDirectoryW"}, get_system_directory_w, 2},
    imports::Service{{"kernel32.dll", "GetTempPathA"}, get_temp_path_a, 2},
    imports::Service{{"kernel32.dll", "GetTempPathW"}, get_temp_path_w, 2},
    imports::Service{{"kernel32.dll", "GetCurrentDirectoryA"}, get_current_directory_a, 2},
    imports::Service{{"kernel32.dll", "GetCurrentDirectoryW"}, get_current_directory_w, 2},
    imports::Service{{"kernel32.dll", "SetCurrentDirectoryA"}, set_current_directory_a, 1},
    imports::Service{{"kernel32.dll", "SetCurrentDirectoryW"}, set_current_directory_w, 1},
    imports::Service{{"kernel32.dll", "GetFullPathNameA"}, get_full_path_name_a, 4},
    imports::Service{{"kernel32.dll", "GetFullPathNameW"}, get_full_path_name_w, 4},
};

} // namespace

std::span<const imports::Service> kernel32_paths() {
  return kServices;
}

} // namespace win32guest::services
