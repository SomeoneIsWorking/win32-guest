#include "win32guest/com/host_proxies.hpp"

#include <stdexcept>

namespace win32guest::com {

std::uint32_t HostProxies::proxy(memory::AddressSpace &space, void *host, std::uint32_t vtable) {
  if (const auto found = objects_.find(host); found != objects_.end()) {
    return found->second;
  }
  std::uint32_t object = 0;
  if (!free_.empty()) {
    object = free_.back();
    free_.pop_back();
  } else {
    if (next_ == end_) {
      const auto chunk = space.commit_anywhere(memory::kAllocationGranularity, memory::RegionType::Private);
      if (!chunk) {
        throw std::runtime_error("no guest room for COM proxies");
      }
      next_ = *chunk;
      end_ = *chunk + memory::kAllocationGranularity;
      chunks_[*chunk / memory::kAllocationGranularity] = std::make_unique<Cells>();
    }
    object = next_;
    next_ += kCellBytes;
  }
  if (!space.write32(object, vtable) || !space.write32(object + 4, 0)) {
    throw std::runtime_error("cannot write a COM proxy");
  }
  *cell(object) = host;
  objects_.emplace(host, object);
  return object;
}

void *HostProxies::host(std::uint32_t object) const {
  void *const *const found = cell(object);
  return found == nullptr ? nullptr : *found;
}

void HostProxies::forget(std::uint32_t object) {
  void **const found = cell(object);
  if (found == nullptr || *found == nullptr) {
    return;
  }
  objects_.erase(*found);
  *found = nullptr;
  free_.push_back(object);
}

void HostProxies::forget_host(void *host) {
  if (const auto found = objects_.find(host); found != objects_.end()) {
    forget(found->second);
  }
}

} // namespace win32guest::com
