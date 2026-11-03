#pragma once

#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <span>
#include <unordered_map>

namespace win32guest::com {

// Guest vtables whose slot i is the thunk of `slots[i]`, one per slot table, made on first use. A slot
// with no handler still gets its thunk, which reports the unimplemented method when called.
class GuestVtables {
public:
  std::uint32_t
  vtable(memory::AddressSpace &space, imports::ThunkTable &thunks, std::span<const imports::Service> slots);

private:
  std::unordered_map<const imports::Service *, std::uint32_t> vtables_;
};

} // namespace win32guest::com
