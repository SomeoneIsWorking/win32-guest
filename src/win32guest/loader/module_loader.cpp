#include "win32guest/loader/module_loader.hpp"

#include "win32guest/image/module_name.hpp"

#include <lucent/log.h>
#include <lucent/text.h>

#include <format>
#include <stdexcept>

namespace win32guest::loader {
namespace {

// Forwarder chains in system DLLs are short; a longer one is a cycle.
constexpr int kMaxForwarderDepth = 8;
// "MZ", so code that checks a module handle for an image header sees one.
constexpr std::uint32_t kDosMagic = 0x5a4d;

std::string symbol_text(const image::Import &entry) {
  return entry.symbol.empty() ? "#" + std::to_string(entry.ordinal) : entry.symbol;
}

} // namespace

ModuleLoader::ModuleLoader(memory::AddressSpace &space,
                           const std::vector<std::filesystem::path> &search_dirs,
                           const std::vector<std::string> &host_modules,
                           imports::ThunkTable &thunks)
    : space_(space), thunks_(thunks) {
  for (const auto &directory : search_dirs) {
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
      if (entry.is_regular_file()) {
        files_.emplace(lucent::text::ascii_lower(entry.path().filename().string()), entry.path());
      }
    }
  }
  for (const std::string &module : host_modules) {
    files_.erase(image::module_key(module));
  }
}

image::MappedImage &ModuleLoader::map(const image::ImageFile &file) {
  modules_.push_back(std::make_unique<image::MappedImage>(file, space_));
  image::MappedImage &mapped = *modules_.back();
  loaded_.emplace(lucent::text::ascii_lower(mapped.name()), &mapped);
  unbound_.push_back(&mapped);
  lucent::info("loader",
               "mapped {} at {:#010x} size {:#x}{}",
               mapped.name(),
               mapped.base(),
               mapped.size(),
               mapped.base() == mapped.preferred_base() ? "" : " (relocated)");
  return mapped;
}

const image::MappedImage &ModuleLoader::load_executable(const image::ImageFile &file) {
  const image::MappedImage &executable = map(file);
  bind_mapped();
  return executable;
}

std::optional<std::uint32_t> ModuleLoader::load(std::string_view dll,
                                                const std::optional<std::filesystem::path> &file) {
  const std::string key = image::module_key(dll);
  if (auto found = loaded_.find(key); found != loaded_.end()) {
    return found->second->base();
  }
  if (!files_.contains(key) && !file) {
    return handle(dll);
  }
  if (file && !std::filesystem::is_regular_file(*file)) {
    return std::nullopt;
  }
  const image::MappedImage *mapped = file ? &map(image::ImageFile(*file)) : module_for(dll);
  if (mapped == nullptr) {
    return std::nullopt;
  }
  bind_mapped();
  return mapped->base();
}

void ModuleLoader::bind_mapped() {
  while (!unbound_.empty()) {
    const image::MappedImage *next = unbound_.front();
    unbound_.pop_front();
    bind(*next);
  }
}

image::MappedImage *ModuleLoader::module_for(std::string_view dll) {
  const std::string key = image::module_key(dll);
  if (auto found = loaded_.find(key); found != loaded_.end()) {
    return found->second;
  }
  if (absent_.contains(key)) {
    return nullptr;
  }
  const auto file = files_.find(key);
  if (file == files_.end()) {
    absent_.insert(key);
    return nullptr;
  }
  return &map(image::ImageFile(file->second));
}

void ModuleLoader::bind(const image::MappedImage &image) {
  for (const image::Import &entry : image.imports()) {
    if (entry.delay_loaded) {
      continue;
    }
    if (!space_.write32(entry.slot, resolve(entry, 0))) {
      throw std::runtime_error(std::format(
          "{}: import slot {:#010x} for {}!{} is unmapped", image.name(), entry.slot, entry.dll, symbol_text(entry)));
    }
  }
}

std::uint32_t ModuleLoader::resolve(const image::Import &entry, int depth) {
  const image::MappedImage *provider = module_for(entry.dll);
  if (provider != nullptr) {
    const auto target =
        entry.symbol.empty() ? provider->find_export(entry.ordinal) : provider->find_export(entry.symbol);
    if (target && target->forwarder.empty()) {
      return target->address;
    }
    if (target) {
      return resolve_forwarder(target->forwarder, depth + 1);
    }
  }
  const std::string symbol = symbol_text(entry);
  return thunks_.bind({entry.dll, symbol});
}

std::optional<std::uint32_t> ModuleLoader::handle(std::string_view dll) {
  const std::string key = image::module_key(dll);
  if (auto guest = loaded_.find(key); guest != loaded_.end()) {
    return guest->second->base();
  }
  if (auto found = host_handles_.find(key); found != host_handles_.end()) {
    return found->second;
  }
  if (!thunks_.catalog().provides(key)) {
    return std::nullopt;
  }
  const auto page = space_.commit_top_down(memory::kPageSize);
  if (!page || !space_.write32(*page, kDosMagic)) {
    throw std::runtime_error("no guest room for the module handle of " + key);
  }
  host_handles_.emplace(key, *page);
  host_names_.emplace(*page, key);
  return page;
}

const image::MappedImage *ModuleLoader::image_at(std::uint32_t handle) const {
  for (const auto &module : modules_) {
    if (module->base() == handle) {
      return module.get();
    }
  }
  return nullptr;
}

std::optional<std::string> ModuleLoader::host_module_name(std::uint32_t handle) const {
  if (auto found = host_names_.find(handle); found != host_names_.end()) {
    return found->second;
  }
  return std::nullopt;
}

std::optional<std::uint32_t> ModuleLoader::procedure(std::uint32_t handle, std::string_view symbol) {
  image::Import entry;
  if (symbol.starts_with('#')) {
    entry.ordinal = static_cast<std::uint16_t>(std::stoul(std::string(symbol.substr(1))));
  } else {
    entry.symbol = std::string(symbol);
  }
  if (const image::MappedImage *guest = image_at(handle)) {
    const auto target = entry.symbol.empty() ? guest->find_export(entry.ordinal) : guest->find_export(entry.symbol);
    if (!target) {
      return std::nullopt;
    }
    return target->forwarder.empty() ? target->address : resolve_forwarder(target->forwarder, 1);
  }
  if (auto host = host_module_name(handle); host && thunks_.catalog().find({*host, symbol}) != nullptr) {
    return thunks_.bind({*host, symbol});
  }
  return std::nullopt;
}

bool ModuleLoader::disable_thread_calls(std::uint32_t handle) {
  if (image_at(handle) == nullptr) {
    return false;
  }
  no_thread_calls_.insert(handle);
  return true;
}

std::vector<const image::MappedImage *> ModuleLoader::initialization_order() const {
  std::vector<const image::MappedImage *> order;
  std::set<const image::MappedImage *> visited;
  const auto visit = [&](const auto &self, const image::MappedImage &module) -> void {
    if (!visited.insert(&module).second) {
      return;
    }
    for (const image::Import &entry : module.imports()) {
      if (auto found = loaded_.find(image::module_key(entry.dll)); !entry.delay_loaded && found != loaded_.end()) {
        self(self, *found->second);
      }
    }
    order.push_back(&module);
  };
  for (const auto &module : modules_) {
    visit(visit, *module);
  }
  std::erase(order, modules_.front().get());
  return order;
}

std::uint32_t ModuleLoader::resolve_forwarder(std::string_view forwarder, int depth) {
  const auto dot = forwarder.rfind('.');
  if (depth > kMaxForwarderDepth || dot == std::string_view::npos) {
    throw std::runtime_error("unresolvable export forwarder " + std::string(forwarder));
  }
  image::Import entry;
  entry.dll = std::string(forwarder.substr(0, dot));
  const std::string_view symbol = forwarder.substr(dot + 1);
  if (symbol.starts_with('#')) {
    entry.ordinal = static_cast<std::uint16_t>(std::stoul(std::string(symbol.substr(1))));
  } else {
    entry.symbol = std::string(symbol);
  }
  return resolve(entry, depth);
}

} // namespace win32guest::loader
