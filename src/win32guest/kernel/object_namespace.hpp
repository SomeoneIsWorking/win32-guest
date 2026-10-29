#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace win32guest::kernel {

// Named kernel objects. A name lives while any handle to its object is open.
class ObjectNamespace {
public:
  struct Opened {
    std::shared_ptr<KernelObject> object;
    bool existed = false;
  };

  // The live object called `name`, or the one `create` makes and registers under it.
  Opened open_or_create(const std::u16string &name, const std::function<std::shared_ptr<KernelObject>()> &create);
  // The live object called `name`; null when there is none.
  [[nodiscard]] std::shared_ptr<KernelObject> find(const std::u16string &name) const;

private:
  mutable std::mutex mutex_;
  std::unordered_map<std::u16string, std::weak_ptr<KernelObject>> objects_;
};

} // namespace win32guest::kernel
