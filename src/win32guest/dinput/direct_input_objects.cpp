#include "win32guest/dinput/direct_input_objects.hpp"

#include <format>
#include <stdexcept>

namespace win32guest::dinput {

std::uint32_t DirectInputObjects::add_root(memory::AddressSpace &memory,
                                           imports::ThunkTable &thunks,
                                           std::span<const imports::Service> slots) {
  return add(memory, vtables_.vtable(memory, thunks, slots), std::make_unique<Object>());
}

std::uint32_t DirectInputObjects::add_mouse(memory::AddressSpace &memory,
                                            imports::ThunkTable &thunks,
                                            std::span<const imports::Service> slots) {
  auto object = std::make_unique<Object>();
  object->mouse = std::make_shared<MouseDevice>();
  return add(memory, vtables_.vtable(memory, thunks, slots), std::move(object));
}

MouseDevice &DirectInputObjects::mouse(std::uint32_t address) const {
  const Object &found = object(address);
  if (!found.mouse) {
    throw std::runtime_error(std::format("{:#010x} is no DirectInput mouse", address));
  }
  return *found.mouse;
}

std::uint32_t DirectInputObjects::add_reference(std::uint32_t address) {
  return ++object(address).references;
}

std::uint32_t DirectInputObjects::release(std::uint32_t address, user::RawMouse &mouse) {
  Object &found = object(address);
  if (--found.references != 0) {
    return found.references;
  }
  if (found.mouse) {
    static_cast<void>(found.mouse->unacquire(mouse));
  }
  proxies_.forget(address);
  objects_.erase(address);
  return 0;
}

std::uint32_t
DirectInputObjects::add(memory::AddressSpace &memory, std::uint32_t vtable, std::unique_ptr<Object> object) {
  const std::uint32_t address = proxies_.proxy(memory, object.get(), vtable);
  objects_.emplace(address, std::move(object));
  return address;
}

DirectInputObjects::Object &DirectInputObjects::object(std::uint32_t address) const {
  const auto found = objects_.find(address);
  if (found == objects_.end()) {
    throw std::runtime_error(std::format("{:#010x} is no DirectInput object", address));
  }
  return *found->second;
}

} // namespace win32guest::dinput
