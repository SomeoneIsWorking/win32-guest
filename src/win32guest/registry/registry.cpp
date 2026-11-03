#include "win32guest/registry/registry.hpp"

#include <utility>

namespace win32guest::registry {
namespace {

// Each non-empty component of a backslash-separated key path, in order.
template <class Visit> bool for_each_component(std::string_view path, Visit visit) {
  while (!path.empty()) {
    const std::size_t separator = path.find('\\');
    const std::string_view component = path.substr(0, separator);
    if (!component.empty() && !visit(component)) {
      return false;
    }
    path = separator == std::string_view::npos ? std::string_view{} : path.substr(separator + 1);
  }
  return true;
}

} // namespace

std::shared_ptr<Key> Key::subkey(std::string_view name) const {
  const auto found = subkeys_.find(name);
  return found == subkeys_.end() ? nullptr : found->second;
}

std::shared_ptr<Key> Key::create_subkey(std::string_view name) {
  if (auto found = subkey(name)) {
    return found;
  }
  auto key = std::make_shared<Key>();
  subkeys_.emplace(std::string(name), key);
  return key;
}

const Value *Key::value(std::string_view name) const {
  const auto found = values_.find(name);
  return found == values_.end() ? nullptr : &found->second;
}

void Key::set_value(std::string_view name, Value value) {
  values_.insert_or_assign(std::string(name), std::move(value));
}

Registry::Registry() {
  for (const std::uint32_t hkey : {kClassesRoot, kCurrentUser, kLocalMachine, kUsers}) {
    roots_.emplace(hkey, std::make_shared<Key>());
  }
}

std::shared_ptr<Key> Registry::root(std::uint32_t hkey) const {
  const auto found = roots_.find(hkey);
  return found == roots_.end() ? nullptr : found->second;
}

std::shared_ptr<Key> Registry::open(const std::shared_ptr<Key> &base, std::string_view path) {
  std::shared_ptr<Key> key = base;
  const bool found = for_each_component(path, [&key](std::string_view component) {
    key = key->subkey(component);
    return key != nullptr;
  });
  return found ? key : nullptr;
}

std::shared_ptr<Key> Registry::create(const std::shared_ptr<Key> &base, std::string_view path) {
  std::shared_ptr<Key> key = base;
  for_each_component(path, [&key](std::string_view component) {
    key = key->create_subkey(component);
    return true;
  });
  return key;
}

} // namespace win32guest::registry
