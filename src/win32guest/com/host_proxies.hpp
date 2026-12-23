#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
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
  [[nodiscard]] void *host(std::uint32_t object) const;
  // The host object is gone; its proxy cell is reused.
  void forget(std::uint32_t object);
  // `host` is a new object: a proxy at its address stood for one that is gone.
  void forget_host(void *host);

private:
  static constexpr std::uint32_t kCellBytes = 8;

  std::unordered_map<std::uint32_t, void *> hosts_;
  std::unordered_map<void *, std::uint32_t> objects_;
  std::vector<std::uint32_t> free_;
  std::uint32_t next_ = 0;
  std::uint32_t end_ = 0;
};

} // namespace win32guest::com
