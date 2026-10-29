#include "win32guest/loader/module_loader.hpp"

#include "win32guest/image/module_name.hpp"

#include <lucent/log.h>

#include <format>
#include <stdexcept>

namespace win32guest::loader {
namespace {

// Forwarder chains in system DLLs are short; a longer one is a cycle.
constexpr int kMaxForwarderDepth = 8;

std::string symbol_text(const image::Import &entry) {
  return entry.symbol.empty() ? "#" + std::to_string(entry.ordinal) : entry.symbol;
}

} // namespace

ModuleLoader::ModuleLoader(memory::AddressSpace &space,
                           const std::filesystem::path &search_dir,
                           imports::ThunkTable &thunks)
    : space_(space), thunks_(thunks) {
  for (const auto &entry : std::filesystem::directory_iterator(search_dir)) {
    if (entry.is_regular_file()) {
      files_.emplace(image::lower(entry.path().filename().string()), entry.path());
    }
  }
}

image::MappedImage &ModuleLoader::map(const image::ImageFile &file) {
  modules_.push_back(std::make_unique<image::MappedImage>(file, space_));
  image::MappedImage &mapped = *modules_.back();
  loaded_.emplace(image::lower(mapped.name()), &mapped);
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
  while (!unbound_.empty()) {
    const image::MappedImage *next = unbound_.front();
    unbound_.pop_front();
    bind(*next);
  }
  return executable;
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
      throw std::runtime_error(
          std::format("{}: import slot {:#010x} for {}!{} is unmapped", image.name(), entry.slot, entry.dll, symbol_text(entry)));
    }
  }
}

std::uint32_t ModuleLoader::resolve(const image::Import &entry, int depth) {
  const image::MappedImage *provider = module_for(entry.dll);
  if (provider != nullptr) {
    const auto target = entry.symbol.empty() ? provider->find_export(entry.ordinal) : provider->find_export(entry.symbol);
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
