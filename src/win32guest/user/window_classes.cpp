#include "win32guest/user/window_classes.hpp"

#include <stdexcept>

namespace win32guest::user {

std::optional<std::uint16_t> WindowClasses::add(WindowClass window_class) {
  if (classes_.contains(window_class.name)) {
    return std::nullopt;
  }
  if (next_atom_ == 0xffff) {
    throw std::runtime_error("the guest class atom space is exhausted");
  }
  window_class.atom = next_atom_++;
  const std::uint16_t atom = window_class.atom;
  std::string name = window_class.name;
  classes_.emplace(std::move(name), std::make_shared<const WindowClass>(std::move(window_class)));
  return atom;
}

std::shared_ptr<const WindowClass> WindowClasses::find(const ClassKey &key) const {
  if (const auto *name = std::get_if<std::string>(&key)) {
    const auto found = classes_.find(*name);
    return found == classes_.end() ? nullptr : found->second;
  }
  const std::uint16_t atom = std::get<std::uint16_t>(key);
  for (const auto &[name, window_class] : classes_) {
    if (window_class->atom == atom) {
      return window_class;
    }
  }
  return nullptr;
}

bool WindowClasses::remove(const ClassKey &key) {
  const std::shared_ptr<const WindowClass> found = find(key);
  return found != nullptr && classes_.erase(found->name) != 0;
}

} // namespace win32guest::user
