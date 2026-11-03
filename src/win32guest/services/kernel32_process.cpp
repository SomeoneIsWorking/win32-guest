#include "win32guest/services/kernel32_process.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/files/known_folders.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include "cpuid.h"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

// Windows 7 SP1, as the PEB says.
constexpr std::uint32_t kMajor = 6;
constexpr std::uint32_t kMinor = 1;
constexpr std::uint32_t kBuild = 7601;
constexpr std::uint32_t kPlatformWin32Nt = 2;
constexpr std::string_view kServicePack = "Service Pack 1";
constexpr std::uint32_t kVersionInfoExA = 156;
constexpr std::uint32_t kVersionInfoExW = 284;
constexpr std::uint32_t kStartupInfoBytes = 68;

void get_current_process_id(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(process::Process::kProcessId);
}

void get_current_thread_id(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.thread_id());
}

void get_current_process(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(kernel::kCurrentProcessHandle);
}

void get_current_thread(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(kernel::kCurrentThreadHandle);
}

void get_command_line_a(abi::GuestCall &call, process::Process &process) {
  call.ret(process.command_line_ansi());
}

void get_command_line_w(abi::GuestCall &call, process::Process &process) {
  call.ret(process.command_line_wide());
}

void exit_process(abi::GuestCall &call, process::Process &process) {
  process.request_exit(call.arg(0));
  call.ret(0);
}

void terminate_process(abi::GuestCall &call, process::Process &process) {
  if (!process.handles().names_current_process(call.arg(0))) {
    throw std::runtime_error(std::format("TerminateProcess of another process {:#x}", call.arg(0)));
  }
  process.request_exit(call.arg(1));
  call.ret(1);
}

// Only this process is visible to the guest.
void open_process(abi::GuestCall &call, process::Process &process) {
  if (call.arg(2) != process::Process::kProcessId) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  call.ret(process.handles().insert(std::make_shared<kernel::CurrentProcess>()));
}

void get_last_error(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.last_error());
}

void set_last_error(abi::GuestCall &call, process::Process & /*process*/) {
  call.set_last_error(call.arg(0));
  call.ret(0);
}

// The guest only ever decodes what it encoded, so the identity encoding is exact.
void encode_pointer(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0));
}

void is_debugger_present(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

bool feature_present(std::uint32_t feature) {
  X86pCpuidResult leaf1{};
  X86pCpuidResult extended{};
  x86p_cpuid(1, 0, &leaf1);
  x86p_cpuid(0x80000001, 0, &extended);
  switch (feature) {
  case 2: // PF_COMPARE_EXCHANGE_DOUBLE
    return (leaf1.edx & (1u << 8)) != 0;
  case 3: // PF_MMX_INSTRUCTIONS_AVAILABLE
    return (leaf1.edx & (1u << 23)) != 0;
  case 6: // PF_XMMI_INSTRUCTIONS_AVAILABLE
    return (leaf1.edx & (1u << 25)) != 0;
  case 7: // PF_3DNOW_INSTRUCTIONS_AVAILABLE
    return (extended.edx & (1u << 31)) != 0;
  case 8: // PF_RDTSC_INSTRUCTION_AVAILABLE
    return (leaf1.edx & (1u << 4)) != 0;
  case 10: // PF_XMMI64_INSTRUCTIONS_AVAILABLE
    return (leaf1.edx & (1u << 26)) != 0;
  case 13: // PF_SSE3_INSTRUCTIONS_AVAILABLE
    return (leaf1.ecx & 1u) != 0;
  default:
    return false;
  }
}

void is_processor_feature_present(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(feature_present(call.arg(0)) ? 1 : 0);
}

void set_unhandled_exception_filter(abi::GuestCall &call, process::Process &process) {
  call.ret(process.exchange_unhandled_filter(call.arg(0)));
}

// (mode): the system shows no error dialogs here whatever the mode; the flags are kept for the guest.
void set_error_mode(abi::GuestCall &call, process::Process &process) {
  call.ret(process.exchange_error_mode(call.arg(0)));
}

void get_version(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret((kBuild << 16) | (kMinor << 8) | kMajor);
}

void fill_version(abi::GuestCall &call, bool wide_strings) {
  const std::uint32_t info = call.arg(0);
  const std::uint32_t size = load32(call.memory(), info);
  const std::array<std::uint32_t, 4> numbers{kMajor, kMinor, kBuild, kPlatformWin32Nt};
  for (std::size_t i = 0; i < numbers.size(); ++i) {
    store32(call.memory(), info + 4 + static_cast<std::uint32_t>(i) * 4, numbers[i]);
  }
  const std::uint32_t csd = info + 20;
  const std::uint32_t after_csd = wide_strings ? csd + 256 : csd + 128;
  if (wide_strings) {
    copy_wide(call.memory(), {csd, 128}, wide(kServicePack));
  } else {
    copy_narrow(call.memory(), {csd, 128}, kServicePack);
  }
  if (size >= (wide_strings ? kVersionInfoExW : kVersionInfoExA)) {
    // wServicePackMajor 1, wServicePackMinor 0; wSuiteMask 0x100 (single user), wProductType 1 (workstation).
    store32(call.memory(), after_csd, 1);
    store32(call.memory(), after_csd + 4, 0x00010100);
  }
  call.ret(1);
}

void get_version_ex_a(abi::GuestCall &call, process::Process & /*process*/) {
  fill_version(call, false);
}

void get_version_ex_w(abi::GuestCall &call, process::Process & /*process*/) {
  fill_version(call, true);
}

void get_startup_info(abi::GuestCall &call, process::Process & /*process*/) {
  std::vector<std::uint8_t> info(kStartupInfoBytes, 0);
  info[0] = kStartupInfoBytes;
  if (!call.memory().write(call.arg(0), info)) {
    throw std::runtime_error("STARTUPINFO is unmapped");
  }
  call.ret(0);
}

void module_handle(abi::GuestCall &call, process::Process &process, std::optional<std::string> name) {
  if (!name) {
    call.ret(process.executable().base());
    return;
  }
  if (auto handle = process.modules().handle(*name)) {
    call.ret(*handle);
    return;
  }
  call.set_last_error(kErrorModNotFound);
  call.ret(0);
}

void get_module_handle_a(abi::GuestCall &call, process::Process &process) {
  module_handle(call, process, call.arg(0) == 0 ? std::nullopt : std::optional(utf8_from_ansi(call.string_arg(0))));
}

void get_module_handle_w(abi::GuestCall &call, process::Process &process) {
  module_handle(
      call, process, call.arg(0) == 0 ? std::nullopt : std::optional(utf8_from_wide(call.wide_string_arg(0))));
}

std::optional<std::string> module_path(process::Process &process, std::uint32_t handle) {
  if (handle == 0 || handle == process.executable().base()) {
    return process.executable_path();
  }
  if (const image::MappedImage *image = process.modules().image_at(handle)) {
    return process.paths().guest_path(image->host_path());
  }
  if (auto host = process.modules().host_module_name(handle)) {
    return std::format("{}\\{}", files::kSystemFolder, *host);
  }
  return std::nullopt;
}

void module_file_name(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const auto path = module_path(process, call.arg(0));
  if (!path) {
    call.set_last_error(kErrorModNotFound);
    call.ret(0);
    return;
  }
  const Copied copied = wide_strings ? copy_wide(call.memory(), {call.arg(1), call.arg(2)}, wide(*path))
                                     : copy_narrow(call.memory(), {call.arg(1), call.arg(2)}, ansi(*path));
  if (copied.truncated) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(call.arg(2));
    return;
  }
  call.ret(copied.length);
}

void get_module_file_name_a(abi::GuestCall &call, process::Process &process) {
  module_file_name(call, process, false);
}

void get_module_file_name_w(abi::GuestCall &call, process::Process &process) {
  module_file_name(call, process, true);
}

// LoadLibraryEx flags that only change where a DLL is searched for; the search here is fixed.
constexpr std::uint32_t kSearchFlags = 0x00000008 | 0x00001f00;

void load_library(abi::GuestCall &call, process::Process &process, const std::string &name) {
  if (auto handle = process.load_library(name, process.threads().running(call.thread_id()))) {
    call.ret(*handle);
    return;
  }
  lucent::warn("loader", "LoadLibrary({}) found nothing", name);
  call.set_last_error(kErrorModNotFound);
  call.ret(0);
}

void load_library_ex(abi::GuestCall &call, process::Process &process, const std::string &name) {
  if (call.arg(1) != 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  if ((call.arg(2) & ~kSearchFlags) != 0) {
    throw std::runtime_error(std::format("LoadLibraryEx flags {:#x} are not implemented", call.arg(2)));
  }
  load_library(call, process, name);
}

void load_library_a(abi::GuestCall &call, process::Process &process) {
  load_library(call, process, utf8_from_ansi(call.string_arg(0)));
}

void load_library_w(abi::GuestCall &call, process::Process &process) {
  load_library(call, process, utf8_from_wide(call.wide_string_arg(0)));
}

void load_library_ex_a(abi::GuestCall &call, process::Process &process) {
  load_library_ex(call, process, utf8_from_ansi(call.string_arg(0)));
}

void load_library_ex_w(abi::GuestCall &call, process::Process &process) {
  load_library_ex(call, process, utf8_from_wide(call.wide_string_arg(0)));
}

void disable_thread_library_calls(abi::GuestCall &call, process::Process &process) {
  call.ret(process.modules().disable_thread_calls(call.arg(0)) ? 1 : 0);
}

void get_proc_address(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t name = call.arg(1);
  const std::string symbol = name < 0x10000 ? "#" + std::to_string(name) : call.string_arg(1);
  if (auto address = process.modules().procedure(call.arg(0), symbol)) {
    call.ret(*address);
    return;
  }
  lucent::warn("imports", "GetProcAddress({:#010x}, {}) found nothing", call.arg(0), symbol);
  call.set_last_error(kErrorProcNotFound);
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetCurrentProcessId"}, get_current_process_id, 0},
    imports::Service{{"kernel32.dll", "GetCurrentThreadId"}, get_current_thread_id, 0},
    imports::Service{{"kernel32.dll", "GetCurrentProcess"}, get_current_process, 0},
    imports::Service{{"kernel32.dll", "GetCurrentThread"}, get_current_thread, 0},
    imports::Service{{"kernel32.dll", "GetCommandLineA"}, get_command_line_a, 0},
    imports::Service{{"kernel32.dll", "GetCommandLineW"}, get_command_line_w, 0},
    imports::Service{{"kernel32.dll", "ExitProcess"}, exit_process, 1},
    imports::Service{{"kernel32.dll", "TerminateProcess"}, terminate_process, 2},
    imports::Service{{"kernel32.dll", "GetLastError"}, get_last_error, 0},
    imports::Service{{"kernel32.dll", "SetLastError"}, set_last_error, 1},
    imports::Service{{"kernel32.dll", "EncodePointer"}, encode_pointer, 1},
    imports::Service{{"kernel32.dll", "DecodePointer"}, encode_pointer, 1},
    imports::Service{{"kernel32.dll", "IsDebuggerPresent"}, is_debugger_present, 0},
    imports::Service{{"kernel32.dll", "IsProcessorFeaturePresent"}, is_processor_feature_present, 1},
    imports::Service{{"kernel32.dll", "OpenProcess"}, open_process, 3},
    imports::Service{{"kernel32.dll", "SetUnhandledExceptionFilter"}, set_unhandled_exception_filter, 1},
    imports::Service{{"kernel32.dll", "SetErrorMode"}, set_error_mode, 1},
    imports::Service{{"kernel32.dll", "GetVersion"}, get_version, 0},
    imports::Service{{"kernel32.dll", "GetVersionExA"}, get_version_ex_a, 1},
    imports::Service{{"kernel32.dll", "GetVersionExW"}, get_version_ex_w, 1},
    imports::Service{{"kernel32.dll", "GetStartupInfoA"}, get_startup_info, 1},
    imports::Service{{"kernel32.dll", "GetStartupInfoW"}, get_startup_info, 1},
    imports::Service{{"kernel32.dll", "GetModuleHandleA"}, get_module_handle_a, 1},
    imports::Service{{"kernel32.dll", "GetModuleHandleW"}, get_module_handle_w, 1},
    imports::Service{{"kernel32.dll", "GetModuleFileNameA"}, get_module_file_name_a, 3},
    imports::Service{{"kernel32.dll", "GetModuleFileNameW"}, get_module_file_name_w, 3},
    imports::Service{{"kernel32.dll", "GetProcAddress"}, get_proc_address, 2},
    imports::Service{{"kernel32.dll", "DisableThreadLibraryCalls"}, disable_thread_library_calls, 1},
    imports::Service{{"kernel32.dll", "LoadLibraryA"}, load_library_a, 1},
    imports::Service{{"kernel32.dll", "LoadLibraryW"}, load_library_w, 1},
    imports::Service{{"kernel32.dll", "LoadLibraryExA"}, load_library_ex_a, 3},
    imports::Service{{"kernel32.dll", "LoadLibraryExW"}, load_library_ex_w, 3},
};

} // namespace

std::span<const imports::Service> kernel32_process() {
  return kServices;
}

} // namespace win32guest::services
