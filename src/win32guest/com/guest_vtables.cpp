#include "win32guest/com/guest_vtables.hpp"

#include <stdexcept>

namespace win32guest::com {

std::uint32_t GuestVtables::vtable(memory::AddressSpace &space,
                                   imports::ThunkTable &thunks,
                                   std::span<const imports::Service> slots) {
  if (const auto found = vtables_.find(slots.data()); found != vtables_.end()) {
    return found->second;
  }
  const auto bytes = static_cast<std::uint32_t>(slots.size() * 4);
  const auto table = space.commit_top_down(bytes);
  if (!table) {
    throw std::runtime_error("no guest room for a COM vtable");
  }
  for (std::size_t slot = 0; slot < slots.size(); ++slot) {
    if (!space.write32(*table + static_cast<std::uint32_t>(slot * 4), thunks.bind(slots[slot].name))) {
      throw std::runtime_error("cannot write a COM vtable");
    }
  }
  vtables_.emplace(slots.data(), *table);
  return *table;
}

} // namespace win32guest::com
