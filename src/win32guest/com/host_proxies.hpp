#pragma once

#include "win32guest/memory/address_space.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace win32guest::com {

// Guest objects standing for host COM objects: a vtable word, then a word the guest never reads. A
// host object has at most one proxy while it is alive.
class HostProxies {
public:
  // The proxy of `host`, made with `vtable` the first time.
  std::uint32_t proxy(memory::AddressSpace &space, void *host, std::uint32_t vtable);
  // The host object behind a guest object; null when the address is no live proxy.
  [[nodiscard]] void *host(std::uint32_t object) const {
    void *const *const found = cell(object);
    return found == nullptr ? nullptr : *found;
  }
  // The host object is gone; its proxy cell is reused.
  void forget(std::uint32_t object);
  // `host` is a new object: a proxy at its address stood for one that is gone.
  void forget_host(void *host);

private:
  static constexpr std::uint32_t kCellBytes = 8;
  // One allocation's cells: the host object behind each, null for a free one.
  using Cells = std::array<void *, memory::kAllocationGranularity / kCellBytes>;

  // The entry for a cell's address; null outside every allocation.
  [[nodiscard]] void **cell(std::uint32_t object) const {
    const auto &cells = chunks_[object / memory::kAllocationGranularity];
    return cells == nullptr || object % kCellBytes != 0
               ? nullptr
               : &(*cells)[object % memory::kAllocationGranularity / kCellBytes];
  }

  // By guest address: every method call on a proxy looks here.
  std::vector<std::unique_ptr<Cells>> chunks_{(std::uint64_t{1} << 32) / memory::kAllocationGranularity};
  std::unordered_map<void *, std::uint32_t> objects_;
  std::vector<std::uint32_t> free_;
  std::uint32_t next_ = 0;
  std::uint32_t end_ = 0;
};

} // namespace win32guest::com
