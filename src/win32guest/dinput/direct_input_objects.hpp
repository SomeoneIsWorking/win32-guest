#pragma once

#include "win32guest/com/guest_vtables.hpp"
#include "win32guest/com/host_proxies.hpp"
#include "win32guest/dinput/mouse_device.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>

namespace win32guest::dinput {

// The DirectInput objects the guest holds, each a guest object whose vtable is its interface's
// slot table: IDirectInput8W instances and their devices, counted by the guest's references.
class DirectInputObjects {
public:
  // A new IDirectInput8W with one reference.
  std::uint32_t
  add_root(memory::AddressSpace &memory, imports::ThunkTable &thunks, std::span<const imports::Service> slots);
  // A new system mouse device with one reference.
  std::uint32_t
  add_mouse(memory::AddressSpace &memory, imports::ThunkTable &thunks, std::span<const imports::Service> slots);

  // The device behind a guest pointer; throws std::runtime_error when it is no live mouse.
  [[nodiscard]] MouseDevice &mouse(std::uint32_t object) const;
  // The reference count after the change; throws std::runtime_error for no live object.
  std::uint32_t add_reference(std::uint32_t object);
  std::uint32_t release(std::uint32_t object, user::RawMouse &mouse);

private:
  struct Object {
    std::uint32_t references = 1;
    std::shared_ptr<MouseDevice> mouse; // null for an IDirectInput8W
  };

  std::uint32_t add(memory::AddressSpace &memory, std::uint32_t vtable, std::unique_ptr<Object> object);
  [[nodiscard]] Object &object(std::uint32_t address) const;

  com::GuestVtables vtables_;
  com::HostProxies proxies_;
  std::unordered_map<std::uint32_t, std::unique_ptr<Object>> objects_;
};

} // namespace win32guest::dinput
