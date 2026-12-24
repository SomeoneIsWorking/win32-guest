#pragma once

#include "cpu.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace win32guest::memory {

inline constexpr std::uint32_t kPageSize = 0x1000;
// Windows places every allocation on this boundary.
inline constexpr std::uint32_t kAllocationGranularity = 0x10000;
// Unmapped host bytes on each side of the 4 GiB span, and guest bytes inside each of its ends that are
// never allocated: the JIT drops the bounds check and leaves small displacements to the host's addressing.
inline constexpr std::uint32_t kEdgeGuard = 0x10000;
// Lowest address an image that lost its preferred base, or any unplaced allocation, is given.
inline constexpr std::uint32_t kFloatingFloor = 0x10000000;
// End of the 2 GiB user range; process structures are placed top-down below it, as Windows does.
inline constexpr std::uint32_t kUserTop = 0x7fff0000;
// The PAGE_* protections; PAGE_READWRITE is the one every page the host services commit gets.
inline constexpr std::uint32_t kPageNoAccess = 0x01;
inline constexpr std::uint32_t kPageReadOnly = 0x02;
inline constexpr std::uint32_t kPageReadWrite = 0x04;
inline constexpr std::uint32_t kPageWriteCopy = 0x08;
inline constexpr std::uint32_t kPageExecuteRead = 0x20;
inline constexpr std::uint32_t kPageExecuteReadWrite = 0x40;
inline constexpr std::uint32_t kPageExecuteWriteCopy = 0x80;

// Bytes from `address`.
struct GuestRange {
  std::uint32_t address;
  std::uint32_t size;
};

// The longest guest string a host service reads, in characters.
inline constexpr std::uint32_t kStringLimit = 0x100000;

// What an allocation holds, as VirtualQuery's Type reports it.
enum class RegionType : std::uint8_t { Private, Image, Mapped };

enum class PageState : std::uint8_t { Free, Reserved, Committed };

// `size` bytes of the host shared memory `descriptor` from `offset`, seen with guest `protect`.
struct SharedView {
  int descriptor;
  std::uint64_t offset;
  std::uint32_t size;
  std::uint32_t protect;
  // Writes reach the section; a private view keeps its own copy of each page it writes.
  bool shared;
};

// One run of pages with the same allocation, state and protection: VirtualQuery's answer.
struct RegionInfo {
  std::uint32_t base;
  std::uint32_t allocation_base; // 0 for free memory
  std::uint32_t allocation_protect;
  std::uint32_t size;
  PageState state;
  std::uint32_t protect; // 0 unless committed
  RegionType type;
};

// The guest's 32-bit address space: one 4 GiB host reservation that x86port addresses as a single
// contiguous X86pMem from guest 0, and the Win32 view of it: allocations on kAllocationGranularity,
// each page free, reserved or committed. Committed pages are host read/write whatever guest
// protection they record; reserved and free pages fault.
class AddressSpace {
public:
  // Where the reservation lies in the host's address space.
  enum class Placement : std::uint8_t {
    kAnywhere,
    // Guest address N is host address N and committed pages are executable, as the host CPU running
    // guest code needs. The host leaves the first 64 KiB unmapped, so a guest null access faults.
    kIdentity,
  };
  // Throws std::system_error when the reservation cannot be made; at kIdentity nothing already mapped
  // is ever replaced.
  explicit AddressSpace(Placement placement);
  ~AddressSpace();
  AddressSpace(const AddressSpace &) = delete;
  AddressSpace &operator=(const AddressSpace &) = delete;
  AddressSpace(AddressSpace &&) = delete;
  AddressSpace &operator=(AddressSpace &&) = delete;

  // Allocates the page-rounded range committed read/write; refuses, changing nothing, unless every
  // page is free.
  [[nodiscard]] bool commit(std::uint32_t base, std::uint32_t size, RegionType type);
  // The same at the lowest free aligned range at or above kFloatingFloor.
  [[nodiscard]] std::optional<std::uint32_t> commit_anywhere(std::uint32_t size, RegionType type);
  // The same at the highest free aligned range that ends at or below kUserTop.
  [[nodiscard]] std::optional<std::uint32_t> commit_top_down(std::uint32_t size);

  // VirtualAlloc's MEM_RESERVE: a private allocation of reserved pages at `base`, or anywhere
  // (lowest or highest first) when `base` is 0.
  [[nodiscard]] std::optional<std::uint32_t> reserve(std::uint32_t base, std::uint32_t size, bool top_down);
  // VirtualAlloc's MEM_COMMIT inside one allocation; pages already committed keep their contents.
  [[nodiscard]] bool commit_pages(GuestRange range, std::uint32_t protect);
  // VirtualFree's MEM_DECOMMIT inside one allocation.
  [[nodiscard]] bool decommit(GuestRange range);
  // MapViewOfFile: the view placed like any unplaced allocation; every view of the same memory sees the
  // same bytes.
  [[nodiscard]] std::optional<std::uint32_t> map_view(const SharedView &view);
  // UnmapViewOfFile of the view based at `base`.
  [[nodiscard]] bool unmap_view(std::uint32_t base);
  // VirtualFree's MEM_RELEASE of the allocation based at `base`; a mapped view is not released this way.
  [[nodiscard]] bool release(std::uint32_t base);
  // VirtualProtect: the protection the first page had, when every page is committed.
  [[nodiscard]] std::optional<std::uint32_t> protect(GuestRange range, std::uint32_t protect);
  // VirtualQuery: the run containing `address`, or empty above the user range.
  [[nodiscard]] std::optional<RegionInfo> query(std::uint32_t address) const;
  // Bytes of committed and of allocated (reserved or committed) memory.
  [[nodiscard]] std::uint64_t committed_bytes() const;
  [[nodiscard]] std::uint64_t allocated_bytes() const;

  // Guest memory access through x86port; false or empty when any byte is outside committed memory.
  [[nodiscard]] bool write(std::uint32_t address, std::span<const std::uint8_t> bytes) const;
  [[nodiscard]] bool read(std::uint32_t address, std::span<std::uint8_t> bytes) const;
  [[nodiscard]] std::optional<std::uint32_t> read32(std::uint32_t address) const {
    if (!committed(address, sizeof(std::uint32_t))) {
      return std::nullopt;
    }
    std::uint32_t value = 0;
    std::memcpy(&value, host(address), sizeof value);
    return value;
  }
  // The bytes themselves, for reading in place while the call lasts; null when any is outside committed memory.
  [[nodiscard]] const std::uint8_t *view(GuestRange range) const {
    return committed(range.address, range.size) ? host(range.address) : nullptr;
  }
  [[nodiscard]] bool write32(std::uint32_t address, std::uint32_t value) const;
  [[nodiscard]] bool write64(std::uint32_t address, std::uint64_t value) const;
  // The word at `address` for an atomic operation: guest code on the host CPU works on the same word at
  // the same time. Throws std::runtime_error when it is not committed.
  [[nodiscard]] std::atomic_ref<std::uint32_t> atomic32(std::uint32_t address) const;
  // The same for a structure of words; null when it is not all committed, or not aligned.
  [[nodiscard]] std::uint32_t *words(GuestRange range) const {
    return committed(range.address, range.size) && range.address % sizeof(std::uint32_t) == 0
               ? reinterpret_cast<std::uint32_t *>(host(range.address))
               : nullptr;
  }
  [[nodiscard]] bool zero(GuestRange range) const;
  // A NUL-terminated byte string of at most kStringLimit bytes; empty when unterminated or unmapped.
  [[nodiscard]] std::optional<std::string> read_string(std::uint32_t address) const;
  // The same for a NUL-terminated UTF-16 string of at most kStringLimit units.
  [[nodiscard]] std::optional<std::u16string> read_wide_string(std::uint32_t address) const;

  [[nodiscard]] const X86pMem &memory() const {
    return memory_;
  }

private:
  struct Allocation {
    std::uint32_t size;
    RegionType type;
    std::uint32_t protect;
  };

  [[nodiscard]] bool is_free(std::uint32_t base, std::uint32_t size) const;
  [[nodiscard]] bool committed(std::uint32_t address, std::uint32_t size) const {
    const std::uint64_t last = static_cast<std::uint64_t>(address) + size - 1;
    if (size == 0 || last / kPageSize >= states_.size()) {
      return false;
    }
    for (std::uint64_t page = address / kPageSize; page <= last / kPageSize; ++page) {
      if (states_[page] != PageState::Committed) {
        return false;
      }
    }
    return true;
  }
  [[nodiscard]] std::optional<std::uint32_t> find_free(std::uint32_t size, bool top_down) const;
  // The allocation holding all of `range`, as its base.
  [[nodiscard]] std::optional<std::uint32_t> allocation_of(GuestRange range) const;
  void allocate(std::uint32_t base, std::uint32_t size, RegionType type, std::uint32_t protect);
  void set_host(GuestRange pages, bool accessible);

  // The host address of guest `address`: at kIdentity the reservation's base is the null pointer, which
  // C++ pointer arithmetic may not start from.
  [[nodiscard]] std::uint8_t *host(std::uint32_t address) const {
    return reinterpret_cast<std::uint8_t *>(base_ + address); // NOLINT(performance-no-int-to-ptr)
  }

  std::uintptr_t base_ = 0;
  void *reservation_ = nullptr;
  std::size_t reservation_bytes_ = 0;
  int access_;
  std::vector<PageState> states_;
  std::vector<std::uint32_t> protects_;
  std::map<std::uint32_t, Allocation> allocations_;
  // No free granule lies between kFloatingFloor and here, so a search from below starts here.
  mutable std::uint64_t lowest_free_ = kFloatingFloor;
  X86pMem memory_{};
};

} // namespace win32guest::memory
