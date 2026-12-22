#include "win32guest/memory/address_space.hpp"

#include <sys/mman.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <system_error>

namespace win32guest::memory {
namespace {

constexpr std::uint64_t kSpanBytes = 1ULL << 32;
constexpr std::uint64_t kPageCount = kSpanBytes / kPageSize;
// The lowest address a top-down search may use: the first 64 KiB are never allocated.
constexpr std::uint32_t kLowestAllocation = kAllocationGranularity;

std::uint64_t first_page(std::uint32_t address) {
  return address / kPageSize;
}

std::uint64_t end_page(std::uint32_t address, std::uint32_t size) {
  return (static_cast<std::uint64_t>(address) + size + kPageSize - 1) / kPageSize;
}

std::uint64_t round_up(std::uint64_t value, std::uint64_t step) {
  return (value + step - 1) / step * step;
}

} // namespace

AddressSpace::AddressSpace(Placement placement)
    : access_(PROT_READ | PROT_WRITE | (placement == Placement::kIdentity ? PROT_EXEC : 0)),
      states_(kPageCount, PageState::Free), protects_(kPageCount, 0) {
  int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
  if (placement == Placement::kIdentity) {
#if defined(MAP_FIXED_NOREPLACE)
    flags |= MAP_FIXED_NOREPLACE;
#else
    throw std::system_error(ENOTSUP, std::generic_category(), "reserve the guest's own addresses");
#endif
  }
  // At kIdentity the host itself keeps the first 64 KiB, and what lies below 0, inaccessible.
  void *wanted = placement == Placement::kIdentity ? host(kLowestAllocation) : nullptr;
  reservation_bytes_ =
      placement == Placement::kIdentity ? kSpanBytes + kEdgeGuard - kLowestAllocation : kSpanBytes + 2ULL * kEdgeGuard;
  reservation_ = mmap(wanted, reservation_bytes_, PROT_NONE, flags, -1, 0);
  if (reservation_ == MAP_FAILED) {
    throw std::system_error(errno,
                            std::generic_category(),
                            placement == Placement::kIdentity
                                ? "reserve host addresses 0x10000 to 4 GiB for the guest (the program must be PIE)"
                                : "reserve the 4 GiB guest address space");
  }
  if (placement == Placement::kAnywhere) {
    base_ = reinterpret_cast<std::uintptr_t>(reservation_) + kEdgeGuard;
  } else if (reservation_ != wanted) {
    // A kernel older than MAP_FIXED_NOREPLACE takes the address as a hint.
    munmap(reservation_, reservation_bytes_);
    throw std::system_error(EEXIST, std::generic_category(), "reserve host addresses 0x10000 to 4 GiB for the guest");
  }
  memory_.host = host(0);
  memory_.lo = 0;
  memory_.size = UINT32_MAX;
  memory_.guard_above = kEdgeGuard;
  memory_.edge_guard = kEdgeGuard;
}

AddressSpace::~AddressSpace() {
  munmap(reservation_, reservation_bytes_);
}

bool AddressSpace::is_free(std::uint32_t base, std::uint32_t size) const {
  if (size == 0 || base < kLowestAllocation || end_page(base, size) > kPageCount - kEdgeGuard / kPageSize) {
    return false;
  }
  for (std::uint64_t page = first_page(base); page < end_page(base, size); ++page) {
    if (states_[page] != PageState::Free) {
      return false;
    }
  }
  return true;
}

bool AddressSpace::committed(std::uint32_t address, std::uint32_t size) const {
  if (size == 0 || end_page(address, size) > kPageCount) {
    return false;
  }
  for (std::uint64_t page = first_page(address); page < end_page(address, size); ++page) {
    if (states_[page] != PageState::Committed) {
      return false;
    }
  }
  return true;
}

void AddressSpace::set_host(GuestRange pages, bool accessible) {
  std::uint8_t *start = host(pages.address);
  if (accessible) {
    if (mprotect(start, pages.size, access_) != 0) {
      throw std::system_error(errno, std::generic_category(), "commit guest pages");
    }
    return;
  }
  // Decommitted contents are discarded, so a later commit reads zeros as on Windows.
  if (madvise(start, pages.size, MADV_DONTNEED) != 0 || mprotect(start, pages.size, PROT_NONE) != 0) {
    throw std::system_error(errno, std::generic_category(), "decommit guest pages");
  }
}

void AddressSpace::allocate(std::uint32_t base, std::uint32_t size, RegionType type, std::uint32_t protect) {
  allocations_.emplace(base, Allocation{static_cast<std::uint32_t>(round_up(size, kPageSize)), type, protect});
}

std::optional<std::uint32_t> AddressSpace::find_free(std::uint32_t size, bool top_down) const {
  const std::uint64_t bytes = round_up(size, kPageSize);
  if (bytes == 0) {
    return std::nullopt;
  }
  // The gaps between allocations, from the floor (or top) inward.
  std::uint64_t floor = top_down ? kLowestAllocation : kFloatingFloor;
  if (!top_down) {
    std::uint64_t candidate = floor;
    for (auto it = allocations_.lower_bound(0); it != allocations_.end(); ++it) {
      const std::uint64_t end = static_cast<std::uint64_t>(it->first) + it->second.size;
      if (end <= candidate) {
        continue;
      }
      if (it->first >= candidate + bytes) {
        break;
      }
      candidate = round_up(end, kAllocationGranularity);
    }
    if (candidate + bytes <= kUserTop) {
      return static_cast<std::uint32_t>(candidate);
    }
    return std::nullopt;
  }
  std::uint64_t ceiling = kUserTop;
  for (auto it = allocations_.rbegin(); it != allocations_.rend(); ++it) {
    const std::uint64_t end = static_cast<std::uint64_t>(it->first) + it->second.size;
    if (end > ceiling) {
      ceiling = std::min<std::uint64_t>(ceiling, it->first);
      continue;
    }
    if (ceiling >= bytes) {
      const std::uint64_t candidate = (ceiling - bytes) / kAllocationGranularity * kAllocationGranularity;
      if (candidate >= end && candidate >= floor) {
        return static_cast<std::uint32_t>(candidate);
      }
    }
    ceiling = it->first;
  }
  if (ceiling >= bytes) {
    const std::uint64_t candidate = (ceiling - bytes) / kAllocationGranularity * kAllocationGranularity;
    if (candidate >= floor) {
      return static_cast<std::uint32_t>(candidate);
    }
  }
  return std::nullopt;
}

bool AddressSpace::commit(std::uint32_t base, std::uint32_t size, RegionType type) {
  if (!is_free(base, size)) {
    return false;
  }
  const std::uint64_t begin = first_page(base);
  const std::uint64_t end = end_page(base, size);
  set_host({static_cast<std::uint32_t>(begin * kPageSize), static_cast<std::uint32_t>((end - begin) * kPageSize)},
           true);
  for (std::uint64_t page = begin; page < end; ++page) {
    states_[page] = PageState::Committed;
    protects_[page] = kPageReadWrite;
  }
  allocate(static_cast<std::uint32_t>(begin * kPageSize), size, type, kPageReadWrite);
  return true;
}

std::optional<std::uint32_t> AddressSpace::commit_anywhere(std::uint32_t size, RegionType type) {
  const auto base = find_free(size, false);
  if (!base || !commit(*base, size, type)) {
    return std::nullopt;
  }
  return base;
}

std::optional<std::uint32_t> AddressSpace::commit_top_down(std::uint32_t size) {
  const auto base = find_free(size, true);
  if (!base || !commit(*base, size, RegionType::Private)) {
    return std::nullopt;
  }
  return base;
}

std::optional<std::uint32_t> AddressSpace::reserve(std::uint32_t base, std::uint32_t size, bool top_down) {
  if (base == 0) {
    const auto found = find_free(size, top_down);
    if (!found) {
      return std::nullopt;
    }
    base = *found;
  }
  base = base / kAllocationGranularity * kAllocationGranularity;
  if (!is_free(base, size)) {
    return std::nullopt;
  }
  for (std::uint64_t page = first_page(base); page < end_page(base, size); ++page) {
    states_[page] = PageState::Reserved;
  }
  allocate(base, size, RegionType::Private, 0);
  return base;
}

std::optional<std::uint32_t> AddressSpace::allocation_of(GuestRange range) const {
  if (range.size == 0) {
    return std::nullopt;
  }
  auto it = allocations_.upper_bound(range.address);
  if (it == allocations_.begin()) {
    return std::nullopt;
  }
  it = std::prev(it);
  const std::uint64_t end = static_cast<std::uint64_t>(it->first) + it->second.size;
  if (static_cast<std::uint64_t>(range.address) + range.size > end) {
    return std::nullopt;
  }
  return it->first;
}

bool AddressSpace::commit_pages(GuestRange range, std::uint32_t protect) {
  if (!allocation_of(range)) {
    return false;
  }
  const std::uint64_t begin = first_page(range.address);
  const std::uint64_t end = end_page(range.address, range.size);
  for (std::uint64_t page = begin; page < end; ++page) {
    if (states_[page] != PageState::Committed) {
      set_host({static_cast<std::uint32_t>(page * kPageSize), kPageSize}, true);
      states_[page] = PageState::Committed;
    }
    protects_[page] = protect;
  }
  return true;
}

bool AddressSpace::decommit(GuestRange range) {
  if (!allocation_of(range)) {
    return false;
  }
  const std::uint64_t begin = first_page(range.address);
  const std::uint64_t end = end_page(range.address, range.size);
  set_host({static_cast<std::uint32_t>(begin * kPageSize), static_cast<std::uint32_t>((end - begin) * kPageSize)},
           false);
  for (std::uint64_t page = begin; page < end; ++page) {
    states_[page] = PageState::Reserved;
    protects_[page] = 0;
  }
  return true;
}

std::optional<std::uint32_t> AddressSpace::map_view(const SharedView &view) {
  const auto base = find_free(view.size, false);
  if (!base) {
    return std::nullopt;
  }
  const auto bytes = static_cast<std::size_t>(round_up(view.size, kPageSize));
  if (mmap(host(*base),
           bytes,
           PROT_READ | PROT_WRITE,
           (view.shared ? MAP_SHARED : MAP_PRIVATE) | MAP_FIXED,
           view.descriptor,
           static_cast<off_t>(view.offset)) == MAP_FAILED) {
    throw std::system_error(errno, std::generic_category(), "map a file mapping view");
  }
  for (std::uint64_t page = first_page(*base); page < end_page(*base, view.size); ++page) {
    states_[page] = PageState::Committed;
    protects_[page] = view.protect;
  }
  allocate(*base, view.size, RegionType::Mapped, view.protect);
  return base;
}

bool AddressSpace::unmap_view(std::uint32_t base) {
  const auto it = allocations_.find(base);
  if (it == allocations_.end() || it->second.type != RegionType::Mapped) {
    return false;
  }
  // The view's range goes back to the reservation's inaccessible anonymous pages.
  if (mmap(host(base), it->second.size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) ==
      MAP_FAILED) {
    throw std::system_error(errno, std::generic_category(), "unmap a file mapping view");
  }
  for (std::uint64_t page = first_page(base); page < end_page(base, it->second.size); ++page) {
    states_[page] = PageState::Free;
    protects_[page] = 0;
  }
  allocations_.erase(it);
  return true;
}

bool AddressSpace::release(std::uint32_t base) {
  const auto it = allocations_.find(base);
  if (it == allocations_.end() || it->second.type == RegionType::Mapped) {
    return false;
  }
  set_host({base, it->second.size}, false);
  for (std::uint64_t page = first_page(base); page < end_page(base, it->second.size); ++page) {
    states_[page] = PageState::Free;
    protects_[page] = 0;
  }
  allocations_.erase(it);
  return true;
}

std::optional<std::uint32_t> AddressSpace::protect(GuestRange range, std::uint32_t protect) {
  if (!committed(range.address, range.size)) {
    return std::nullopt;
  }
  const std::uint32_t old = protects_[first_page(range.address)];
  for (std::uint64_t page = first_page(range.address); page < end_page(range.address, range.size); ++page) {
    protects_[page] = protect;
  }
  return old;
}

std::optional<RegionInfo> AddressSpace::query(std::uint32_t address) const {
  if (address >= kUserTop) {
    return std::nullopt;
  }
  const std::uint64_t first = first_page(address);
  const auto owner = allocation_of({address, 1});
  std::uint64_t limit = first_page(kUserTop);
  RegionInfo info{static_cast<std::uint32_t>(first * kPageSize), 0, 0, 0, states_[first], 0, RegionType::Private};
  if (owner) {
    const Allocation &allocation = allocations_.at(*owner);
    info.allocation_base = *owner;
    info.allocation_protect = allocation.protect;
    info.type = allocation.type;
    info.protect = protects_[first];
    limit = end_page(*owner, allocation.size);
  } else {
    const auto next = allocations_.upper_bound(address);
    if (next != allocations_.end()) {
      limit = first_page(next->first);
    }
  }
  std::uint64_t page = first;
  while (page < limit && states_[page] == info.state && protects_[page] == protects_[first]) {
    ++page;
  }
  info.size = static_cast<std::uint32_t>((page - first) * kPageSize);
  return info;
}

std::uint64_t AddressSpace::committed_bytes() const {
  std::uint64_t pages = 0;
  for (const PageState state : states_) {
    pages += state == PageState::Committed ? 1 : 0;
  }
  return pages * kPageSize;
}

std::uint64_t AddressSpace::allocated_bytes() const {
  std::uint64_t bytes = 0;
  for (const auto &[base, allocation] : allocations_) {
    bytes += allocation.size;
  }
  return bytes;
}

bool AddressSpace::write(std::uint32_t address, std::span<const std::uint8_t> bytes) const {
  if (bytes.empty()) {
    return true;
  }
  if (!committed(address, static_cast<std::uint32_t>(bytes.size()))) {
    return false;
  }
  return x86p_mem_write_bytes(&memory_, address, bytes.data(), static_cast<std::uint32_t>(bytes.size())) == 1;
}

// Reads are direct loads from the flat host mapping once the pages are committed, which is the
// whole of the access check. Writes go through x86port, whose write observer drops the translations
// of code they overwrite.
bool AddressSpace::read(std::uint32_t address, std::span<std::uint8_t> bytes) const {
  if (bytes.empty()) {
    return true;
  }
  if (!committed(address, static_cast<std::uint32_t>(bytes.size()))) {
    return false;
  }
  std::memcpy(bytes.data(), host(address), bytes.size());
  return true;
}

std::optional<std::uint32_t> AddressSpace::read32(std::uint32_t address) const {
  std::uint32_t value = 0;
  if (!committed(address, 4)) {
    return std::nullopt;
  }
  std::memcpy(&value, host(address), sizeof value);
  return value;
}

std::atomic_ref<std::uint32_t> AddressSpace::atomic32(std::uint32_t address) const {
  if (!committed(address, 4)) {
    throw std::runtime_error("an interlocked operation on unmapped guest memory");
  }
  return std::atomic_ref(*reinterpret_cast<std::uint32_t *>(host(address)));
}

bool AddressSpace::zero(GuestRange range) const {
  const std::vector<std::uint8_t> zeros(range.size, 0);
  return write(range.address, zeros);
}

std::optional<std::string> AddressSpace::read_string(std::uint32_t address) const {
  std::string text;
  for (std::uint32_t i = 0; i < kStringLimit; ++i) {
    if (!committed(address + i, 1)) {
      return std::nullopt;
    }
    const std::uint8_t byte = *host(address + i);
    if (byte == 0) {
      return text;
    }
    text.push_back(static_cast<char>(byte));
  }
  return std::nullopt;
}

std::optional<std::u16string> AddressSpace::read_wide_string(std::uint32_t address) const {
  std::u16string text;
  for (std::uint32_t i = 0; i < kStringLimit; ++i) {
    if (!committed(address + i * 2, 2)) {
      return std::nullopt;
    }
    std::uint16_t unit = 0;
    std::memcpy(&unit, host(address + i * 2), sizeof unit);
    if (unit == 0) {
      return text;
    }
    text.push_back(static_cast<char16_t>(unit));
  }
  return std::nullopt;
}

bool AddressSpace::write32(std::uint32_t address, std::uint32_t value) const {
  return committed(address, 4) && x86p_mem_write(&memory_, address, 4, value) == 1;
}

bool AddressSpace::write64(std::uint32_t address, std::uint64_t value) const {
  return write32(address, static_cast<std::uint32_t>(value)) &&
         write32(address + 4, static_cast<std::uint32_t>(value >> 32));
}

} // namespace win32guest::memory
