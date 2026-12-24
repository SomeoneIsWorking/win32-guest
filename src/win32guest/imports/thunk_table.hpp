#pragma once

#include "win32guest/imports/catalog.hpp"
#include "win32guest/memory/address_space.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace win32guest::imports {

struct Thunk {
  std::string dll;
  std::string symbol;
  const Service *service = nullptr; // null: bound, but no host service implements it
};

// The guest range whose addresses stand for host code: one address per bound import, plus the
// return address a host-initiated guest call comes back to and the one an exception handler the
// host dispatched to returns to. The bytes there are INT3, so a thunk the
// JIT ever executes traps instead of running whatever follows; the host-CPU engine puts its jumps
// to host code there.
class ThunkTable {
public:
  // Room for a jump in each slot.
  static constexpr std::uint32_t kStride = 8;

  ThunkTable(memory::AddressSpace &space, const Catalog &catalog);

  // The thunk address for an import, made on first use; the same import always gets the same one.
  std::uint32_t bind(ImportName name);
  [[nodiscard]] const Catalog &catalog() const {
    return catalog_;
  }

  [[nodiscard]] bool contains(std::uint32_t address) const {
    return address >= begin() && address < end();
  }
  // The range, one slot every kStride bytes.
  [[nodiscard]] std::uint32_t begin() const {
    return base_;
  }
  [[nodiscard]] std::uint32_t end() const {
    return base_ + kCapacity * kStride;
  }
  [[nodiscard]] std::uint32_t return_address() const {
    return base_;
  }
  [[nodiscard]] std::uint32_t handler_return_address() const {
    return base_ + kStride;
  }
  // The import a thunk address stands for; null for the reserved addresses and unbound slots. Needs no lock.
  [[nodiscard]] Thunk *at(std::uint32_t address);

  // Run end: one line per module of imports bound with no host service, then the totals.
  void report() const;

private:
  static constexpr std::uint32_t kReserved = 2;
  static constexpr std::uint32_t kCapacity = 0x10000;

  const Catalog &catalog_;
  std::uint32_t base_ = 0;
  // thunks_[i] lives at base_ + (i + kReserved) * kStride; it never grows past what it
  // reserves, so at()'s pointer stays valid while a service binds more.
  std::vector<Thunk> thunks_;
  std::atomic<std::uint32_t> bound_ = 0; // thunks_'s size, for at()
  std::unordered_map<std::string, std::uint32_t> by_key_;
};

} // namespace win32guest::imports
