#include "win32guest/imports/catalog.hpp"

#include "win32guest/image/module_name.hpp"

#include <stdexcept>

namespace win32guest::imports {
std::string import_key(ImportName name) {
  return image::module_key(name.dll) + "!" + std::string(name.symbol);
}

void Catalog::add(std::span<const Service> services) {
  for (const Service &service : services) {
    if (!services_.emplace(import_key(service.name), service).second) {
      throw std::logic_error("service registered twice: " + import_key(service.name));
    }
  }
}

void Catalog::add_slots(std::span<const Service> slots) {
  for (const Service &slot : slots) {
    if (slot.handler != nullptr) {
      add(std::span(&slot, 1));
    }
  }
}

bool Catalog::provides(std::string_view dll) const {
  const std::string prefix = image::module_key(dll) + "!";
  const auto found = services_.lower_bound(prefix);
  return found != services_.end() && found->first.starts_with(prefix);
}

const Service *Catalog::find(ImportName name) const {
  const auto found = services_.find(import_key(name));
  return found == services_.end() ? nullptr : &found->second;
}

} // namespace win32guest::imports
