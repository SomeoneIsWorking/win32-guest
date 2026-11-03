#include "win32guest/process/process.hpp"

#include "win32guest/files/guest_path.hpp"
#include "win32guest/text/code_page.hpp"

#include <lucent/log.h>

#include <array>
#include <filesystem>
#include <stdexcept>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kDllProcessAttach = 1;
// PEB fields; the OS version is Windows 7 SP1, the oldest the retail titles we run support.
constexpr std::uint32_t kPebImageBase = 0x08;
constexpr std::uint32_t kPebProcessHeap = 0x18;
constexpr std::uint32_t kPebOsMajor = 0xa4;
constexpr std::uint32_t kPebOsMinor = 0xa8;
constexpr std::uint32_t kPebOsBuild = 0xac;
constexpr std::uint32_t kPebOsPlatform = 0xb0;
constexpr std::uint32_t kPlatformWin32Nt = 2;

std::string guest_executable_path(const files::PathMap &paths, const image::ImageFile &executable) {
  if (auto path = paths.guest_path(std::filesystem::absolute(executable.path()))) {
    return *path;
  }
  throw std::runtime_error(executable.path().string() + " is not inside a guest drive mount");
}

std::vector<std::filesystem::path> search_directories(const image::ImageFile &executable,
                                                      const ProcessOptions &options) {
  std::vector<std::filesystem::path> directories{executable.path().parent_path()};
  directories.insert(directories.end(), options.dll_directories.begin(), options.dll_directories.end());
  return directories;
}

} // namespace

Process::Process(const image::ImageFile &executable, const imports::Catalog &catalog, ProcessOptions options)
    : paths_(std::move(options.mounts)), executable_path_(guest_executable_path(paths_, executable)),
      current_directory_(executable_path_.substr(0, executable_path_.rfind('\\'))), heaps_(space_),
      environment_(options.environment), desktop_(options.screen_width, options.screen_height),
      thunks_(space_, catalog), loader_(space_, search_directories(executable, options), options.host_modules, thunks_),
      executable_(loader_.load_executable(executable)), peb_(make_peb(space_, executable_, heaps_.process_heap())),
      static_tls_(space_, mapped_images(loader_)), main_thread_(std::make_unique<GuestThread>(*this, kMainThreadId)) {
  const std::string line = "\"" + executable_path_ + "\"" + (options.arguments.empty() ? "" : " " + options.arguments);
  const auto utf16 = text::to_utf16(line, text::kUtf8CodePage);
  if (!utf16) {
    throw std::invalid_argument("the guest command line is not UTF-8");
  }
  const auto ansi = text::from_utf16(*utf16, text::kAnsiCodePage);
  if (!ansi) {
    throw std::invalid_argument("the guest command line has no ANSI form");
  }
  command_line_ansi_ = store(*ansi);
  command_line_wide_ = store(*utf16);
}

std::uint32_t Process::store(std::string_view bytes) {
  std::vector<std::uint8_t> data(bytes.begin(), bytes.end());
  data.push_back(0);
  return store_bytes(data);
}

std::uint32_t Process::store(std::u16string_view units) {
  std::vector<std::uint8_t> data;
  for (const char16_t unit : units) {
    data.push_back(static_cast<std::uint8_t>(unit));
    data.push_back(static_cast<std::uint8_t>(unit >> 8));
  }
  data.insert(data.end(), {0, 0});
  return store_bytes(data);
}

std::uint32_t Process::store_bytes(std::span<const std::uint8_t> data) {
  const auto block = heaps_.allocate(heaps_.process_heap(), static_cast<std::uint32_t>(data.size()), false);
  if (!block || !space_.write(*block, data)) {
    throw std::runtime_error("no guest heap for a process string");
  }
  return *block;
}

std::uint32_t
Process::make_peb(memory::AddressSpace &space, const image::MappedImage &executable, std::uint32_t process_heap) {
  const auto peb = space.commit_top_down(memory::kPageSize);
  if (!peb) {
    throw std::runtime_error("no guest room for the PEB");
  }
  const std::array<std::pair<std::uint32_t, std::uint32_t>, 6> fields{{
      {kPebImageBase, executable.base()},
      {kPebProcessHeap, process_heap},
      {kPebOsMajor, 6},
      {kPebOsMinor, 1},
      {kPebOsBuild, 7601},
      {kPebOsPlatform, kPlatformWin32Nt},
  }};
  for (const auto &[offset, value] : fields) {
    if (!space.write32(*peb + offset, value)) {
      throw std::runtime_error("cannot write the PEB");
    }
  }
  return *peb;
}

std::optional<std::uint32_t> Process::load_library(std::string_view name) {
  std::optional<std::filesystem::path> file;
  std::string_view module = name;
  if (name.find_first_of("\\/") != std::string_view::npos) {
    const std::string guest = files::full_path(current_directory_, name);
    file = paths_.host_path(guest);
    if (!file) {
      return std::nullopt;
    }
    module = name.substr(name.find_last_of("\\/") + 1);
  }
  const auto handle = loader_.load(module, file);
  if (handle) {
    attach_mapped();
  }
  return handle;
}

std::vector<const image::MappedImage *> Process::mapped_images(const loader::ModuleLoader &loader) {
  std::vector<const image::MappedImage *> images;
  for (const auto &module : loader.modules()) {
    images.push_back(module.get());
  }
  return images;
}

void Process::run_tls_callbacks(const image::MappedImage &image) {
  if (image.tls() && !static_tls_.covers(image)) {
    throw std::runtime_error(image.name() + " has static TLS but was loaded after process start");
  }
  for (const std::uint32_t callback : static_tls_.callbacks(image)) {
    if (exit_requested()) {
      return;
    }
    lucent::info("process", "TLS callback {} at {:#010x}", image.name(), callback);
    const std::array<std::uint32_t, 3> args{image.base(), kDllProcessAttach, 0};
    main_thread_->call(callback, args);
  }
}

void Process::attach_mapped() {
  for (const image::MappedImage *module : loader_.initialization_order()) {
    const image::MappedImage &dll = *module;
    if (exit_requested()) {
      break;
    }
    if (!attached_.insert(module).second) {
      continue;
    }
    run_tls_callbacks(dll);
    if (dll.entry() == 0 || exit_requested()) {
      continue;
    }
    lucent::info("process", "DllMain {} at {:#010x}", dll.name(), dll.entry());
    const std::array<std::uint32_t, 3> args{dll.base(), kDllProcessAttach, 0};
    if (main_thread_->call(dll.entry(), args) == 0 && !exit_requested()) {
      throw std::runtime_error(dll.name() + " refused process attach");
    }
  }
}

std::uint32_t Process::run() {
  attach_mapped();
  run_tls_callbacks(executable_);
  if (!exit_requested()) {
    lucent::info("process", "entry {} at {:#010x}", executable_.name(), executable_.entry());
    const std::uint32_t result = main_thread_->call(executable_.entry(), {});
    if (!exit_requested()) {
      request_exit(result);
    }
  }
  if (!exit_code_) {
    throw std::logic_error("the process ended without an exit code");
  }
  lucent::info("process", "exit code {:#x}", *exit_code_);
  return *exit_code_;
}

std::string Process::full_guest_path(std::string_view path) const {
  std::string full = files::full_path(current_directory_, path);
  while (full.size() > 3 && full.back() == '\\') {
    full.pop_back();
  }
  return full;
}

std::optional<std::filesystem::path> Process::host_path(std::string_view path) const {
  return paths_.host_path(full_guest_path(path));
}

} // namespace win32guest::process
