#pragma once

#include "win32guest/com/apartments.hpp"
#include "win32guest/com/guest_vtables.hpp"
#include "win32guest/dinput/direct_input_objects.hpp"
#include "win32guest/dsound/direct_sound_objects.hpp"
#include "win32guest/files/path_map.hpp"
#include "win32guest/gdi/font_library.hpp"
#include "win32guest/gdi/objects.hpp"
#include "win32guest/image/image_file.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/kernel/address_objects.hpp"
#include "win32guest/kernel/dispatcher.hpp"
#include "win32guest/kernel/handle_table.hpp"
#include "win32guest/kernel/object_namespace.hpp"
#include "win32guest/kernel/sync_objects.hpp"
#include "win32guest/loader/module_loader.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/memory/guest_heaps.hpp"
#include "win32guest/net/winsock.hpp"
#include "win32guest/process/environment.hpp"
#include "win32guest/process/guest_engine.hpp"
#include "win32guest/process/guest_lock.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/host_event_filter.hpp"
#include "win32guest/process/host_extension.hpp"
#include "win32guest/process/static_tls.hpp"
#include "win32guest/process/structured_exceptions.hpp"
#include "win32guest/process/threads.hpp"
#include "win32guest/process/tls_indices.hpp"
#include "win32guest/registry/registry.hpp"
#include "win32guest/time/guest_clock.hpp"
#include "win32guest/user/desktop.hpp"
#include "win32guest/user/host_windows.hpp"
#include "win32guest/user/icons.hpp"
#include "win32guest/user/keyboard_hooks.hpp"
#include "win32guest/user/keyboard_state.hpp"
#include "win32guest/user/message_queues.hpp"
#include "win32guest/user/mouse_clicks.hpp"
#include "win32guest/user/raw_mouse.hpp"
#include "win32guest/user/user_handles.hpp"
#include "win32guest/user/window_classes.hpp"
#include "win32guest/user/windows.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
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
  // The sizes Direct3D 9 lists as the display's modes; empty for the display's real ones. With sizes given, the guest
  // works in the display's own pixels: windows are sized in them on a scaled desktop, and full screen is a window over
  // the whole display that the frame is scaled to, at any back buffer size and with no mode change.
  std::vector<user::Point> display_modes;
  // Host windows stay unmapped while the guest sees them shown: the mode tools run in.
  bool hidden_windows = false;
  // Sound plays through SDL's dummy driver, which takes it at the real-time rate but plays it
  // nowhere: the mode tools run in.
  bool silent_audio = false;
  // Where each sound buffer writes what it plays as a WAV file while LUCENT_DEBUG names
  // `audio-dump`; empty for nowhere.
  std::filesystem::path audio_dump_directory;
  // DirectSoundCreate fails with DSERR_NODRIVER while CoCreateInstance's DirectSound still plays:
  // a program's movie codec, which opens its own device that way, runs its movies silent.
  bool refuse_direct_sound_create = false;
  // What executes guest instructions. The host CPU takes a host program linked as PIE, so the guest's
  // addresses are free in it, and refuses the JIT's diagnostics below.
  Execution execution = Execution::kTranslated;
  // The JIT counts each guest block entry; GuestCode::report() logs the hottest.
  bool profile_blocks = false;
  // GuestCode writes /tmp/perf-<pid>.map, so perf charges translated code to guest blocks.
  bool perf_map = false;
  // The port's own service state, one object per concern.
  std::vector<std::unique_ptr<HostExtension>> extensions;
  // Host code owning guest functions of modules the port has verified (GuestOverride).
  std::vector<GuestOverride> overrides;
  std::optional<NativeCode> native_code;
  // The port's filters of host events, each offered every event in order until one takes it.
  std::vector<std::unique_ptr<HostEventFilter>> host_event_filters;
};

// One guest Win32 process: its address space, import thunks, mapped modules, process environment
// block and main thread. Host services reach the process through the Process& they are handed.
class Process {
public:
  static constexpr std::uint32_t kProcessId = 0x1000;

  // Maps `executable` and the guest DLLs it reaches beside it, binding every import.
  Process(const image::ImageFile &executable, const imports::Catalog &catalog, ProcessOptions options);

  // Runs each guest DLL's entry point for process attach, then the executable's entry point, until
  // the process exits, then waits for every guest thread to end. Returns the exit code. Throws
  // std::runtime_error when guest execution stops on any thread.
  std::uint32_t run();

  // LoadLibrary on `caller`: the module `name` names (a module name or a guest path), loaded and
  // attached with its dependencies; empty when there is no such module.
  std::optional<std::uint32_t> load_library(std::string_view name, GuestThread &caller);

  // Every thread stops running guest code and every wait ends.
  void request_exit(std::uint32_t code);
  // A thread's guest execution stopped for `reason`: the process exits and run() throws it.
  void fail(std::string reason);
  // DLL_THREAD_ATTACH or DLL_THREAD_DETACH on `thread`: the TLS callbacks and the entry point of
  // every attached image that has not disabled thread calls.
  void notify_thread(GuestThread &thread, std::uint32_t reason);
  [[nodiscard]] bool exit_requested() const {
    return exit_code_.load(std::memory_order_acquire).has_value();
  }
  [[nodiscard]] std::optional<std::uint32_t> exit_code() const {
    return exit_code_;
  }

  [[nodiscard]] memory::AddressSpace &memory() {
    return space_;
  }
  [[nodiscard]] imports::ThunkTable &thunks() {
    return thunks_;
  }
  [[nodiscard]] GuestEngine &code() {
    return *code_;
  }
  [[nodiscard]] GuestOverrides &overrides() {
    return overrides_;
  }
  // Held by a guest thread in a host service, and under the JIT in guest code too; a service that blocks releases it
  // (GuestLock::Released).
  [[nodiscard]] GuestLock &guest_lock() {
    return guest_lock_;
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
  [[nodiscard]] user::UserHandles &user_handles() {
    return user_handles_;
  }
  [[nodiscard]] user::Windows &windows() {
    return windows_;
  }
  [[nodiscard]] user::Icons &icons() {
    return icons_;
  }
  [[nodiscard]] user::WindowClasses &window_classes() {
    return window_classes_;
  }
  [[nodiscard]] user::MessageQueues &message_queues() {
    return message_queues_;
  }
  [[nodiscard]] com::GuestVtables &security_tables() {
    return security_tables_;
  }
  [[nodiscard]] dinput::DirectInputObjects &direct_input() {
    return direct_input_;
  }
  [[nodiscard]] dsound::DirectSoundObjects &direct_sound() {
    return direct_sound_;
  }
  [[nodiscard]] user::Keyboard &keyboard() {
    return keyboard_;
  }
  [[nodiscard]] user::KeyboardHooks &keyboard_hooks() {
    return keyboard_hooks_;
  }
  [[nodiscard]] user::MouseClicks &mouse_clicks() {
    return mouse_clicks_;
  }
  [[nodiscard]] user::RawMouse &raw_mouse() {
    return raw_mouse_;
  }
  [[nodiscard]] gdi::GdiHandles &gdi_handles() {
    return gdi_handles_;
  }
  [[nodiscard]] gdi::FontLibrary &fonts() {
    return fonts_;
  }
  [[nodiscard]] user::HostWindows &host_windows() {
    return host_windows_;
  }
  [[nodiscard]] user::Gamepads &gamepads() {
    return gamepads_;
  }
  [[nodiscard]] net::Winsock &winsock() {
    return winsock_;
  }
  [[nodiscard]] com::Apartments &apartments() {
    return apartments_;
  }
  [[nodiscard]] registry::Registry &registry() {
    return registry_;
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
  // A guest thread's blocking wait: the dispatcher's, with the guest lock released.
  struct Wait {
    std::span<kernel::Waitable *const> objects;
    bool all = false;
    std::optional<std::chrono::milliseconds> timeout; // empty: INFINITE
    std::uint32_t thread = 0;
  };
  std::optional<std::size_t> wait(const Wait &wait);
  // What the threads waiting for a guest CRITICAL_SECTION wait on, set when it comes free.
  [[nodiscard]] kernel::AddressObjects<kernel::Event> &critical_sections() {
    return critical_sections_;
  }
  // Each INIT_ONCE's gate, held while its callback runs.
  [[nodiscard]] kernel::AddressObjects<kernel::Mutex> &init_onces() {
    return init_onces_;
  }
  // The host objects behind guest SRWLOCK structures.
  [[nodiscard]] kernel::AddressObjects<kernel::SrwLock> &srw_locks() {
    return srw_locks_;
  }
  [[nodiscard]] kernel::HandleTable &handles() {
    return handles_;
  }
  [[nodiscard]] kernel::ObjectNamespace &names() {
    return names_;
  }
  [[nodiscard]] Threads &threads() {
    return threads_;
  }
  [[nodiscard]] StructuredExceptions &exceptions() {
    return exceptions_;
  }
  [[nodiscard]] const time::GuestClock &clock() const {
    return clock_;
  }
  // The guest clock, for a host that pauses it (GuestClock::Pause).
  [[nodiscard]] time::GuestClock &clock() {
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
  // GetCommandLineA and GetCommandLineW: guest strings made once, so every call returns the same one.
  [[nodiscard]] std::uint32_t command_line_ansi() const {
    return command_line_ansi_;
  }
  [[nodiscard]] std::uint32_t command_line_wide() const {
    return command_line_wide_;
  }
  // The port's extension of type T, one of those the options gave; throws std::logic_error when the port gave none.
  template <class T> [[nodiscard]] T &extension() {
    if constexpr (std::is_final_v<T>) { // services ask on every call, and type_info's own comparison is of names
      for (const auto &candidate : extensions_) {
        HostExtension &extension = *candidate;
        if (&typeid(extension) == &typeid(T)) {
          return static_cast<T &>(extension);
        }
      }
    }
    for (const auto &candidate : extensions_) {
      if (auto *found = dynamic_cast<T *>(candidate.get())) {
        return *found;
      }
    }
    throw std::logic_error("the port registered no host extension a service needs");
  }
  // Whether a port's host event filter takes `event` from the guest; on the main thread, with the
  // guest lock held.
  bool filter_host_event(const SDL_Event &event);
  // SetUnhandledExceptionFilter: install `filter`, returning the previous one.
  std::uint32_t exchange_unhandled_filter(std::uint32_t filter) {
    return std::exchange(unhandled_filter_, filter);
  }
  // SetErrorMode: the process's error mode flags, returning the previous ones.
  std::uint32_t exchange_error_mode(std::uint32_t mode) {
    return std::exchange(error_mode_, mode);
  }

private:
  std::uint32_t store(std::string_view bytes);
  // Checks `entry`'s address lies in the mapped module it names, then installs it.
  void add_override(GuestOverride entry);
  void add_native_code(const NativeCode &native);
  // The first bytes at an address that must lie in the mapped `module`; `name` is for the exception.
  [[nodiscard]] EntryCode entry_code(std::string_view module, std::uint32_t address, std::string_view name) const;
  std::uint32_t store(std::u16string_view units);
  std::uint32_t store_bytes(std::span<const std::uint8_t> data);
  // Runs the TLS callbacks and DllMain for process attach of every mapped guest DLL not yet
  // attached, dependencies first, on `thread`.
  void attach_mapped(GuestThread &thread);
  // `image`'s TLS callbacks with `reason`.
  void run_tls_callbacks(const image::MappedImage &image, GuestThread &thread, std::uint32_t reason);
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
  kernel::AddressObjects<kernel::Event> critical_sections_;
  kernel::AddressObjects<kernel::SrwLock> srw_locks_;
  kernel::AddressObjects<kernel::Mutex> init_onces_;
  kernel::HandleTable handles_;
  kernel::ObjectNamespace names_;
  Environment environment_;
  gdi::GdiHandles gdi_handles_;
  gdi::FontLibrary fonts_;
  user::Desktop desktop_;
  user::HostWindows host_windows_;
  user::Gamepads gamepads_;
  user::UserHandles user_handles_;
  user::Windows windows_{user_handles_};
  user::Icons icons_;
  user::WindowClasses window_classes_;
  user::MessageQueues message_queues_;
  user::RawMouse raw_mouse_;
  user::MouseClicks mouse_clicks_;
  user::Keyboard keyboard_;
  user::KeyboardHooks keyboard_hooks_;
  com::GuestVtables security_tables_;
  dinput::DirectInputObjects direct_input_;
  dsound::DirectSoundObjects direct_sound_;
  net::Winsock winsock_;
  com::Apartments apartments_;
  registry::Registry registry_;
  imports::ThunkTable thunks_;
  GuestOverrides overrides_;
  GuestLock guest_lock_;
  std::unique_ptr<GuestEngine> code_;
  loader::ModuleLoader loader_;
  const image::MappedImage &executable_;
  std::uint32_t peb_;
  StaticTls static_tls_;
  StructuredExceptions exceptions_{*this};
  std::vector<const image::MappedImage *> attached_; // in attach order
  std::uint32_t command_line_ansi_ = 0;
  std::uint32_t command_line_wide_ = 0;
  std::uint32_t unhandled_filter_ = 0;
  std::uint32_t error_mode_ = 0;
  std::atomic<std::optional<std::uint32_t>> exit_code_{std::nullopt}; // read with no lock by unlocked services
  std::optional<std::string> failure_;
  std::vector<std::unique_ptr<HostExtension>> extensions_;
  std::vector<std::unique_ptr<HostEventFilter>> host_event_filters_;
  Threads threads_; // last: its host threads end before anything they use
};

} // namespace win32guest::process
