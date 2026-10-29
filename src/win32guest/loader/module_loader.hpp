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
  ModuleLoader(memory::AddressSpace &space, const std::filesystem::path &search_dir, imports::ThunkTable &thunks);

  const image::MappedImage &load_executable(const image::ImageFile &file);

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

  memory::AddressSpace &space_;
  imports::ThunkTable &thunks_;
  std::unordered_map<std::string, std::filesystem::path> files_;
  std::unordered_map<std::string, image::MappedImage *> loaded_;
  std::set<std::string> absent_;
  std::vector<std::unique_ptr<image::MappedImage>> modules_;
  std::deque<image::MappedImage *> unbound_;
};

} // namespace win32guest::loader
