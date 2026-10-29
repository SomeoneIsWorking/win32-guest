#include "win32guest/kernel/object_namespace.hpp"

namespace win32guest::kernel {

ObjectNamespace::Opened ObjectNamespace::open_or_create(const std::u16string &name,
                                                        const std::function<std::shared_ptr<KernelObject>()> &create) {
  const std::lock_guard lock(mutex_);
  if (auto found = objects_.find(name); found != objects_.end()) {
    if (auto object = found->second.lock()) {
      return {std::move(object), true};
    }
  }
  auto object = create();
  objects_[name] = object;
  return {std::move(object), false};
}

std::shared_ptr<KernelObject> ObjectNamespace::find(const std::u16string &name) const {
  const std::lock_guard lock(mutex_);
  const auto found = objects_.find(name);
  return found == objects_.end() ? nullptr : found->second.lock();
}

} // namespace win32guest::kernel
