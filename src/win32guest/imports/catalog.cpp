#include "win32guest/imports/catalog.hpp"

#include "win32guest/image/module_name.hpp"

#include <stdexcept>

namespace win32guest::imports {
std::string import_key(ImportName name) {
  return image::module_key(name.dll) + "!" + std::string(name.symbol);
}

void Catalog::add(std::span<const Service> services) {
  for (const Service &service : services) {
    if (!handlers_.emplace(import_key(service.name), service.handler).second) {
      throw std::logic_error("service registered twice: " + import_key(service.name));
    }
  }
}

Handler Catalog::find(ImportName name) const {
  const auto found = handlers_.find(import_key(name));
  return found == handlers_.end() ? nullptr : found->second;
}

} // namespace win32guest::imports
