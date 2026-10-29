#pragma once

#include "win32guest/image/image_file.hpp"
#include "win32guest/image/mapped_image.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace win32guest::loader {

// Maps the executable and every guest DLL it reaches that ships beside it, and binds their import
// slots: to a guest export when a guest module provides one, otherwise to a host thunk. Delay-loaded
// imports are left to the guest's own delay-load helper, which reaches LoadLibrary at run time.
class ModuleLoader {
public:
  // Guest DLLs are found in `search_dirs`, earlier ones first. A module named in `host_modules` is
  // always provided by host services, even when a guest file of that name exists.
  ModuleLoader(memory::AddressSpace &space,
               const std::vector<std::filesystem::path> &search_dirs,
               const std::vector<std::string> &host_modules,
               imports::ThunkTable &thunks);

  const image::MappedImage &load_executable(const image::ImageFile &file);

  // LoadLibrary: the handle of the module named `dll`, mapping it and every guest DLL it reaches
  // when it is not loaded yet. `file` is the host file a path names; without one, a guest DLL is
  // found in the search directories. Empty when no such module exists.
  std::optional<std::uint32_t> load(std::string_view dll, const std::optional<std::filesystem::path> &file);

  // The module handle of a mapped guest module or of a module host services provide; empty when
  // neither, as GetModuleHandle fails. Host modules get a page of their own as their handle.
  std::optional<std::uint32_t> handle(std::string_view dll);
  // The module a handle names: its guest image, or null for a host module or no module.
  [[nodiscard]] const image::MappedImage *image_at(std::uint32_t handle) const;
  // The file name of a host module handle; empty for anything else.
  [[nodiscard]] std::optional<std::string> host_module_name(std::uint32_t handle) const;
  // GetProcAddress: a guest export, following forwarders, or the thunk of an implemented host
  // service. `symbol` is "#<ordinal>" for a lookup by ordinal.
  std::optional<std::uint32_t> procedure(std::uint32_t handle, std::string_view symbol);

  // DisableThreadLibraryCalls: the module's entry point is not called for thread attach and detach.
  bool disable_thread_calls(std::uint32_t handle);
  [[nodiscard]] bool thread_calls_disabled(std::uint32_t handle) const {
    return no_thread_calls_.contains(handle);
  }

  // Guest DLLs in the order their entry points attach: every module after the modules it imports
  // from, as the Windows loader orders them. The executable is not included.
  [[nodiscard]] std::vector<const image::MappedImage *> initialization_order() const;

  // Mapped guest modules in mapping order, the executable first.
  [[nodiscard]] const std::vector<std::unique_ptr<image::MappedImage>> &modules() const {
    return modules_;
  }

private:
  image::MappedImage *module_for(std::string_view dll);
  void bind(const image::MappedImage &image);
  std::uint32_t resolve(const image::Import &entry, int depth);
  std::uint32_t resolve_forwarder(std::string_view forwarder, int depth);
  image::MappedImage &map(const image::ImageFile &file);
  void bind_mapped();

  memory::AddressSpace &space_;
  imports::ThunkTable &thunks_;
  std::unordered_map<std::string, std::filesystem::path> files_;
  std::unordered_map<std::string, image::MappedImage *> loaded_;
  std::set<std::string> absent_;
  std::vector<std::unique_ptr<image::MappedImage>> modules_;
  std::deque<image::MappedImage *> unbound_;
  std::unordered_map<std::string, std::uint32_t> host_handles_;
  std::unordered_map<std::uint32_t, std::string> host_names_;
  std::set<std::uint32_t> no_thread_calls_;
};

} // namespace win32guest::loader
