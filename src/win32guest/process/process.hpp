#pragma once

#include "win32guest/files/path_map.hpp"
#include "win32guest/image/image_file.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/kernel/dispatcher.hpp"
#include "win32guest/kernel/handle_table.hpp"
#include "win32guest/kernel/object_namespace.hpp"
#include "win32guest/loader/module_loader.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/memory/guest_heaps.hpp"
#include "win32guest/process/environment.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/static_tls.hpp"
#include "win32guest/process/tls_indices.hpp"
#include "win32guest/time/guest_clock.hpp"
#include "win32guest/user/desktop.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace win32guest::process {

struct ProcessOptions {
  // Drive mounts; the executable must lie inside one.
  std::vector<files::Mount> mounts;
  // Appended, after a space, to the quoted executable path to form the guest command line.
  std::string arguments;
  // Variables set on top of the standard Windows session environment.
  std::vector<std::pair<std::string, std::string>> environment;
  // Directories searched for guest DLLs after the executable's own, with their guest drive mounts.
  std::vector<std::filesystem::path> dll_directories;
  // Modules host services provide even when a guest DLL of that name exists.
  std::vector<std::string> host_modules;
  // The guest's monitor resolution.
  std::int32_t screen_width = 1920;
  std::int32_t screen_height = 1080;
};

// One guest Win32 process: its address space, import thunks, mapped modules, process environment
// block and main thread. Host services reach the process through the Process& they are handed.
class Process {
public:
  static constexpr std::uint32_t kProcessId = 0x1000;
  static constexpr std::uint32_t kMainThreadId = 0x1004;

  // Maps `executable` and the guest DLLs it reaches beside it, binding every import.
  Process(const image::ImageFile &executable, const imports::Catalog &catalog, ProcessOptions options);

  // Runs each guest DLL's entry point for process attach, then the executable's entry point, until
  // the process exits. Returns the exit code. Throws std::runtime_error when guest execution stops.
  std::uint32_t run();

  // LoadLibrary: the module `name` names (a module name or a guest path), loaded and attached
  // with its dependencies; empty when there is no such module.
  std::optional<std::uint32_t> load_library(std::string_view name);

  void request_exit(std::uint32_t code) {
    exit_code_ = code;
  }
  [[nodiscard]] bool exit_requested() const {
    return exit_code_.has_value();
  }

  [[nodiscard]] memory::AddressSpace &memory() {
    return space_;
  }
  [[nodiscard]] imports::ThunkTable &thunks() {
    return thunks_;
  }
  [[nodiscard]] loader::ModuleLoader &modules() {
    return loader_;
  }
  [[nodiscard]] const image::MappedImage &executable() const {
    return executable_;
  }
  [[nodiscard]] std::uint32_t peb() const {
    return peb_;
  }
  [[nodiscard]] memory::GuestHeaps &heaps() {
    return heaps_;
  }
  [[nodiscard]] Environment &environment() {
    return environment_;
  }
  [[nodiscard]] user::Desktop &desktop() {
    return desktop_;
  }
  [[nodiscard]] TlsIndices &tls() {
    return tls_;
  }
  [[nodiscard]] const StaticTls &static_tls() const {
    return static_tls_;
  }
  [[nodiscard]] kernel::Dispatcher &dispatcher() {
    return dispatcher_;
  }
  [[nodiscard]] kernel::HandleTable &handles() {
    return handles_;
  }
  [[nodiscard]] kernel::ObjectNamespace &names() {
    return names_;
  }
  // Guest threads; only the main thread exists until CreateThread is implemented.
  [[nodiscard]] std::size_t thread_count() const {
    return 1;
  }
  [[nodiscard]] const time::GuestClock &clock() const {
    return clock_;
  }
  [[nodiscard]] const files::PathMap &paths() const {
    return paths_;
  }
  // The executable's path as the guest sees it.
  [[nodiscard]] const std::string &executable_path() const {
    return executable_path_;
  }
  // The guest's current directory, an absolute path without a trailing separator.
  [[nodiscard]] const std::string &current_directory() const {
    return current_directory_;
  }
  void set_current_directory(std::string path) {
    current_directory_ = std::move(path);
  }
  // A guest path as an API receives it, made absolute against the current directory, without a
  // trailing separator unless it is a drive root.
  [[nodiscard]] std::string full_guest_path(std::string_view path) const;
  // The host path it names; empty when no mount holds it.
  [[nodiscard]] std::optional<std::filesystem::path> host_path(std::string_view path) const;
  // GetCommandLineA and GetCommandLineW: guest strings made once, so every call returns the same one.
  [[nodiscard]] std::uint32_t command_line_ansi() const {
    return command_line_ansi_;
  }
  [[nodiscard]] std::uint32_t command_line_wide() const {
    return command_line_wide_;
  }
  // SetUnhandledExceptionFilter: install `filter`, returning the previous one.
  std::uint32_t exchange_unhandled_filter(std::uint32_t filter) {
    return std::exchange(unhandled_filter_, filter);
  }

private:
  std::uint32_t store(std::string_view bytes);
  std::uint32_t store(std::u16string_view units);
  std::uint32_t store_bytes(std::span<const std::uint8_t> data);
  // Runs the TLS callbacks and DllMain for process attach of every mapped guest DLL not yet
  // attached, dependencies first.
  void attach_mapped();
  // `image`'s TLS callbacks with DLL_PROCESS_ATTACH.
  void run_tls_callbacks(const image::MappedImage &image);
  [[nodiscard]] static std::vector<const image::MappedImage *> mapped_images(const loader::ModuleLoader &loader);
  static std::uint32_t
  make_peb(memory::AddressSpace &space, const image::MappedImage &executable, std::uint32_t process_heap);

  memory::AddressSpace space_;
  files::PathMap paths_;
  std::string executable_path_;
  std::string current_directory_;
  time::GuestClock clock_;
  memory::GuestHeaps heaps_;
  TlsIndices tls_;
  kernel::Dispatcher dispatcher_;
  kernel::HandleTable handles_;
  kernel::ObjectNamespace names_;
  Environment environment_;
  user::Desktop desktop_;
  imports::ThunkTable thunks_;
  loader::ModuleLoader loader_;
  const image::MappedImage &executable_;
  std::uint32_t peb_;
  StaticTls static_tls_;
  std::unique_ptr<GuestThread> main_thread_;
  std::set<const image::MappedImage *> attached_;
  std::uint32_t command_line_ansi_ = 0;
  std::uint32_t command_line_wide_ = 0;
  std::uint32_t unhandled_filter_ = 0;
  std::optional<std::uint32_t> exit_code_;
};

} // namespace win32guest::process
