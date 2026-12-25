#include "win32guest/d3d9/locked_memory.hpp"

#include <algorithm>
#include <format>
#include <span>
#include <stdexcept>

namespace win32guest::d3d9 {

std::uint32_t LockedMemory::open(process::Process &process,
                                 Key key,
                                 std::uint8_t *host,
                                 std::uint32_t bytes,
                                 LockCopies copies,
                                 std::uint32_t asked) {
  const std::uint32_t block = std::max(bytes, asked);
  memory::GuestHeaps &heaps = process.heaps();
  if (!heap_) {
    heap_ = heaps.create();
  }
  const std::optional<std::uint32_t> address = heaps.allocate(*heap_, block, false);
  if (!address) {
    throw std::runtime_error(std::format("no guest memory for a {}-byte Direct3D 9 lock", block));
  }
  if (copies.in && !process.memory().write(*address, std::span<const std::uint8_t>(host, bytes))) {
    throw std::runtime_error("cannot fill a Direct3D 9 lock's guest block");
  }
  open_[key].push_back({.host = host, .address = *address, .bytes = bytes, .copy_out = copies.out});
  return *address;
}

bool LockedMemory::close(process::Process &process, Key key) {
  const auto found = open_.find(key);
  if (found == open_.end()) {
    return false;
  }
  if (!heap_) {
    throw std::logic_error("a Direct3D 9 lock is open without its guest heap");
  }
  const Open lock = found->second.back();
  found->second.pop_back();
  if (found->second.empty()) {
    open_.erase(found);
  }
  if (lock.copy_out && !process.memory().read(lock.address, std::span<std::uint8_t>(lock.host, lock.bytes))) {
    throw std::runtime_error("cannot read back a Direct3D 9 lock's guest block");
  }
  static_cast<void>(process.heaps().free(*heap_, lock.address));
  return true;
}

} // namespace win32guest::d3d9
