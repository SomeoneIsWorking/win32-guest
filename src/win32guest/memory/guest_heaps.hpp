#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

namespace win32guest::memory {

// Win32 heaps over guest memory. Every heap draws on one arena of committed chunks; block
// bookkeeping lives on the host, so a guest overrun cannot corrupt the allocator. Blocks are 8-byte
// aligned, as the Win32 heap guarantees on x86.
class GuestHeaps {
public:
  explicit GuestHeaps(AddressSpace &space);

  [[nodiscard]] std::uint32_t process_heap() const {
    return process_heap_;
  }
  std::uint32_t create();
  // Frees every block of `heap`; false when it is not a heap or is the process heap.
  bool destroy(std::uint32_t heap);

  std::optional<std::uint32_t> allocate(std::uint32_t heap, std::uint32_t size, bool zero);
  // False when `block` is not a live block of `heap`.
  bool free(std::uint32_t heap, std::uint32_t block);
  // Moves the block when it cannot grow in place; the old block stays live when this fails.
  std::optional<std::uint32_t> reallocate(std::uint32_t heap, std::uint32_t block, std::uint32_t size, bool zero);
  [[nodiscard]] std::optional<std::uint32_t> size(std::uint32_t heap, std::uint32_t block) const;

private:
  struct Block {
    std::uint32_t heap;
    std::uint32_t requested;
    std::uint32_t reserved;
  };

  std::optional<std::uint32_t> take(std::uint32_t reserved);
  void release(std::uint32_t address, std::uint32_t reserved);
  struct BlockOf {
    std::uint32_t heap;
    std::uint32_t address;
  };
  // The live block at `address`, if `heap` owns it; null otherwise.
  [[nodiscard]] const Block *owned(BlockOf block) const;
  void zero_fill(memory::GuestRange range) const;

  AddressSpace &space_;
  std::set<std::uint32_t> heaps_;
  std::uint32_t process_heap_ = 0;
  std::map<std::uint32_t, std::uint32_t> free_by_address_;
  std::set<std::pair<std::uint32_t, std::uint32_t>> free_by_size_; // (size, address)
  std::unordered_map<std::uint32_t, Block> live_;
};

} // namespace win32guest::memory
