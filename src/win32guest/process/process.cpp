#include "win32guest/process/process.hpp"

#include "win32guest/files/guest_path.hpp"
#include "win32guest/files/known_folders.hpp"
#include "win32guest/process/guest_code.hpp"
#include "win32guest/text/code_page.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <stdexcept>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kDllProcessAttach = 1;
constexpr std::uint32_t kDllThreadDetach = 3;
// The exit code of a process whose guest execution failed: STATUS_UNSUCCESSFUL.
constexpr std::uint32_t kFailureExitCode = 0xc0000001;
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

std::unique_ptr<GuestEngine> make_engine(memory::AddressSpace &space,
                                         imports::ThunkTable &thunks,
                                         const GuestOverrides &overrides,
                                         GuestLock &lock,
                                         const ProcessOptions &options) {
  if (options.execution == Execution::kTranslated) {
    return std::make_unique<GuestCode>(
        space,
        thunks,
        overrides,
        lock,
        GuestCode::Diagnostics{.profile = options.profile_blocks, .perf_map = options.perf_map});
  }
  if (options.profile_blocks || options.perf_map) {
    throw std::invalid_argument("the block profile and the perf map describe the JIT, which the host CPU replaces");
  }
  return make_host_code(space, thunks, lock);
}

} // namespace

Process::Process(const image::ImageFile &executable, const imports::Catalog &catalog, ProcessOptions options)
    : space_(options.execution == Execution::kHostCpu ? memory::AddressSpace::Placement::kIdentity
                                                      : memory::AddressSpace::Placement::kAnywhere),
      paths_(std::move(options.mounts)), executable_path_(guest_executable_path(paths_, executable)),
      current_directory_(executable_path_.substr(0, executable_path_.rfind('\\'))), heaps_(space_),
      environment_(options.environment), desktop_(options.screen_width, options.screen_height, options.display_modes),
      host_windows_(options.hidden_windows, !options.display_modes.empty()),
      direct_sound_({.silent = options.silent_audio,
                     .refuse_create = options.refuse_direct_sound_create,
                     .dump_directory = std::move(options.audio_dump_directory)}),
      thunks_(space_, catalog), code_(make_engine(space_, thunks_, overrides_, guest_lock_, options)),
      loader_(space_, search_directories(executable, options), options.host_modules, thunks_),
      executable_(loader_.load_executable(executable)), peb_(make_peb(space_, executable_, heaps_.process_heap())),
      static_tls_(space_, mapped_images(loader_)), extensions_(std::move(options.extensions)),
      host_event_filters_(std::move(options.host_event_filters)), threads_(*this) {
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
  for (GuestOverride &entry : options.overrides) {
    add_override(std::move(entry));
  }
  if (options.native_code && code_->takes_native_functions()) {
    add_native_code(*options.native_code);
  }
}

bool Process::filter_host_event(const SDL_Event &event) {
  return std::ranges::any_of(host_event_filters_, [&](const std::unique_ptr<HostEventFilter> &filter) {
    return filter->take(*this, event);
  });
}

void Process::add_override(GuestOverride entry) {
  const EntryCode code = entry_code(entry.module, entry.address, entry.name);
  const std::uint32_t address = entry.address;
  overrides_.add(std::move(entry), code);
  code_->take_over(address);
}

void Process::add_native_code(const NativeCode &native) {
  for (const NativeFunction &function : native.functions) {
    static_cast<void>(entry_code(native.module, function.address, function.name));
    overrides_.add(function);
  }
  for (const CodePatch &patch : native.patches) {
    static_cast<void>(entry_code(native.module, patch.address, "patch"));
    if (!space_.write(patch.address, patch.bytes)) {
      throw std::invalid_argument(std::format("a patch at {:#010x} is not mapped", patch.address));
    }
  }
}

EntryCode Process::entry_code(std::string_view module_name, std::uint32_t address, std::string_view name) const {
  for (const auto &module : loader_.modules()) {
    if (!lucent::text::ascii_iequals(module->name(), module_name)) {
      continue;
    }
    if (address < module->base() || address - module->base() >= module->size()) {
      throw std::invalid_argument(std::format("override {} at {:#010x} lies outside {}", name, address, module_name));
    }
    EntryCode code{};
    if (!space_.read(address, code)) {
      throw std::invalid_argument(std::format("override {} at {:#010x} is not mapped", name, address));
    }
    return code;
  }
  throw std::invalid_argument(std::format("override {}: module {} is not mapped", name, module_name));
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

std::optional<std::uint32_t> Process::load_library(std::string_view name, GuestThread &caller) {
  std::optional<std::filesystem::path> file;
  std::string_view module = name;
  if (name.find_first_of("\\/") != std::string_view::npos) {
    const std::string guest = files::full_path(current_directory_, name);
    module = name.substr(name.find_last_of("\\/") + 1);
    const std::string_view folder = std::string_view(guest).substr(0, guest.find_last_of('\\'));
    // A host-provided DLL has no file, so the system folder is searched by name.
    if (!lucent::text::ascii_iequals(folder, files::kSystemFolder)) {
      const auto host = paths_.host_path(guest);
      if (!host) {
        return std::nullopt;
      }
      file = host->path;
    }
  }
  const auto handle = loader_.load(module, file);
  if (handle) {
    attach_mapped(caller);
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

void Process::run_tls_callbacks(const image::MappedImage &image, GuestThread &thread, std::uint32_t reason) {
  if (reason == kDllProcessAttach && image.tls() && !static_tls_.covers(image)) {
    throw std::runtime_error(image.name() + " has static TLS but was loaded after process start");
  }
  for (const std::uint32_t callback : static_tls_.callbacks(image)) {
    if (exit_requested()) {
      return;
    }
    lucent::info("process", "TLS callback {} at {:#010x} reason {}", image.name(), callback, reason);
    const std::array<std::uint32_t, 3> args{image.base(), reason, 0};
    thread.call(callback, args);
  }
}

void Process::attach_mapped(GuestThread &thread) {
  for (const image::MappedImage *module : loader_.initialization_order()) {
    const image::MappedImage &dll = *module;
    if (exit_requested()) {
      break;
    }
    if (std::ranges::find(attached_, module) != attached_.end()) {
      continue;
    }
    attached_.push_back(module);
    run_tls_callbacks(dll, thread, kDllProcessAttach);
    if (dll.entry() == 0 || exit_requested()) {
      continue;
    }
    lucent::info("process", "DllMain {} at {:#010x}", dll.name(), dll.entry());
    const std::array<std::uint32_t, 3> args{dll.base(), kDllProcessAttach, 0};
    if (thread.call(dll.entry(), args) == 0 && !exit_requested()) {
      throw std::runtime_error(dll.name() + " refused process attach");
    }
  }
}

void Process::notify_thread(GuestThread &thread, std::uint32_t reason) {
  std::vector<const image::MappedImage *> order{&executable_};
  order.insert(order.end(), attached_.begin(), attached_.end());
  if (reason == kDllThreadDetach) {
    std::ranges::reverse(order);
  }
  for (const image::MappedImage *image : order) {
    if (exit_requested()) {
      return;
    }
    run_tls_callbacks(*image, thread, reason);
    if (image == &executable_ || image->entry() == 0 || loader_.thread_calls_disabled(image->base()) ||
        exit_requested()) {
      continue;
    }
    const std::array<std::uint32_t, 3> args{image->base(), reason, 0};
    thread.call(image->entry(), args);
  }
}

std::optional<std::size_t> Process::wait(const Wait &wait) {
  const kernel::Dispatcher::Wait request{wait.objects, wait.all, wait.timeout, wait.thread, threads_.live() > 1};
  std::optional<std::size_t> satisfied;
  {
    const GuestLock::Released released(guest_lock_);
    satisfied = dispatcher_.wait(request);
    if (guest_lock_.turns().on()) {
      TurnLog::note_wake(satisfied ? "signalled" : "timed out");
    }
  }
  return satisfied;
}

void Process::request_exit(std::uint32_t code) {
  exit_code_ = code;
  code_->interrupt();
  dispatcher_.stop();
  message_queues_.wake();
  host_windows_.wake();
}

void Process::fail(std::string reason) {
  if (!failure_) {
    failure_ = std::move(reason);
  }
  if (!exit_requested()) {
    request_exit(kFailureExitCode);
  }
}

std::uint32_t Process::run() {
  {
    TurnLog::name_thread(Threads::kMainThreadId);
    const std::lock_guard running(guest_lock_);
    GuestThread &main = threads_.main();
    try {
      attach_mapped(main);
      run_tls_callbacks(executable_, main, kDllProcessAttach);
      if (!exit_requested()) {
        lucent::info("process", "entry {} at {:#010x}", executable_.name(), executable_.entry());
        const std::uint32_t result = main.call(executable_.entry(), {});
        if (!exit_requested()) {
          request_exit(result);
        }
      }
    } catch (const std::exception &failure) {
      fail(failure.what());
    }
  }
  threads_.join();
  if (failure_) {
    throw std::runtime_error(*failure_);
  }
  const std::optional<std::uint32_t> code = exit_code();
  if (!code) {
    throw std::logic_error("the process ended without an exit code");
  }
  return *code;
}

std::string Process::full_guest_path(std::string_view path) const {
  std::string full = files::full_path(current_directory_, path);
  while (full.size() > 3 && full.back() == '\\') {
    full.pop_back();
  }
  return full;
}

} // namespace win32guest::process
