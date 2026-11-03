#include "win32guest/memory/guest_heaps.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace win32guest::memory {
namespace {

constexpr std::uint32_t kAlignment = 8;
constexpr std::uint32_t kChunkBytes = 16u << 20;

std::uint32_t round_up(std::uint32_t value, std::uint32_t to) {
  return (value + to - 1) / to * to;
}

} // namespace

GuestHeaps::GuestHeaps(AddressSpace &space) : space_(space) {
  process_heap_ = create();
}

std::uint32_t GuestHeaps::create() {
  // A heap handle is a page of its own, so it is a distinct, valid guest pointer.
  const auto handle = space_.commit_top_down(kPageSize);
  if (!handle) {
    throw std::runtime_error("no guest room for a heap handle");
  }
  heaps_.insert(*handle);
  return *handle;
}

bool GuestHeaps::destroy(std::uint32_t heap) {
  if (heap == process_heap_ || heaps_.erase(heap) == 0) {
    return false;
  }
  std::vector<std::uint32_t> blocks;
  for (const auto &[address, block] : live_) {
    if (block.heap == heap) {
      blocks.push_back(address);
    }
  }
  for (const std::uint32_t address : blocks) {
    release(address, live_.at(address).reserved);
    live_.erase(address);
  }
  return true;
}

std::optional<std::uint32_t> GuestHeaps::take(std::uint32_t reserved) {
  auto fit = free_by_size_.lower_bound({reserved, 0});
  if (fit == free_by_size_.end()) {
    const std::uint32_t chunk = std::max(kChunkBytes, round_up(reserved, kPageSize));
    const auto base = space_.commit_anywhere(chunk, RegionType::Private);
    if (!base) {
      return std::nullopt;
    }
    release(*base, chunk);
    fit = free_by_size_.lower_bound({reserved, 0});
  }
  const auto [size, address] = *fit;
  free_by_size_.erase(fit);
  free_by_address_.erase(address);
  if (size > reserved) {
    free_by_address_.emplace(address + reserved, size - reserved);
    free_by_size_.emplace(size - reserved, address + reserved);
  }
  return address;
}

void GuestHeaps::release(std::uint32_t address, std::uint32_t reserved) {
  std::uint32_t start = address;
  std::uint32_t size = reserved;
  if (auto next = free_by_address_.find(address + reserved); next != free_by_address_.end()) {
    size += next->second;
    free_by_size_.erase({next->second, next->first});
    free_by_address_.erase(next);
  }
  if (auto after = free_by_address_.lower_bound(address); after != free_by_address_.begin()) {
    const auto previous = std::prev(after);
    if (previous->first + previous->second == address) {
      start = previous->first;
      size += previous->second;
      free_by_size_.erase({previous->second, previous->first});
      free_by_address_.erase(previous);
    }
  }
  free_by_address_.emplace(start, size);
  free_by_size_.emplace(size, start);
}

const GuestHeaps::Block *GuestHeaps::owned(BlockOf block) const {
  const auto found = live_.find(block.address);
  return found != live_.end() && found->second.heap == block.heap ? &found->second : nullptr;
}

void GuestHeaps::zero_fill(memory::GuestRange range) const {
  if (!space_.zero(range)) {
    throw std::logic_error("heap block outside committed memory");
  }
}

std::optional<std::uint32_t> GuestHeaps::allocate(std::uint32_t heap, std::uint32_t size, bool zero) {
  if (!heaps_.contains(heap)) {
    return std::nullopt;
  }
  const std::uint32_t reserved = round_up(std::max(size, kAlignment), kAlignment);
  const auto address = take(reserved);
  if (!address) {
    return std::nullopt;
  }
  live_.emplace(*address, Block{heap, size, reserved});
  if (zero) {
    zero_fill({*address, reserved});
  }
  return address;
}

bool GuestHeaps::free(std::uint32_t heap, std::uint32_t block) {
  if (owned({heap, block}) == nullptr) {
    return false;
  }
  release(block, live_.at(block).reserved);
  live_.erase(block);
  return true;
}

std::optional<std::uint32_t>
GuestHeaps::reallocate(std::uint32_t heap, std::uint32_t block, std::uint32_t size, bool zero) {
  if (owned({heap, block}) == nullptr) {
    return std::nullopt;
  }
  Block &current = live_.at(block);
  if (round_up(std::max(size, kAlignment), kAlignment) <= current.reserved) {
    if (zero && size > current.requested) {
      zero_fill({block + current.requested, size - current.requested});
    }
    current.requested = size;
    return block;
  }
  const std::uint32_t old_size = current.requested;
  const auto moved = allocate(heap, size, zero);
  if (!moved) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> bytes(old_size);
  if (!space_.read(block, bytes) || !space_.write(*moved, bytes)) {
    throw std::logic_error("heap block outside committed memory");
  }
  free(heap, block);
  return moved;
}

std::optional<std::uint32_t> GuestHeaps::size(std::uint32_t heap, std::uint32_t block) const {
  if (owned({heap, block}) == nullptr) {
    return std::nullopt;
  }
  return live_.at(block).requested;
}

} // namespace win32guest::memory
