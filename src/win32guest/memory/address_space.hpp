#pragma once

#include "cpu.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace win32guest::memory {

inline constexpr std::uint32_t kPageSize = 0x1000;
// Unmapped bytes past the 4 GiB span, so the JIT may drop the bounds check on the last access.
inline constexpr std::uint32_t kGuardAbove = 0x10000;
// Lowest address an image that lost its preferred base, or any unplaced allocation, is given.
inline constexpr std::uint32_t kFloatingFloor = 0x10000000;
// End of the 2 GiB user range; process structures are placed top-down below it, as Windows does.
inline constexpr std::uint32_t kUserTop = 0x7fff0000;

// Bytes from `address`.
struct GuestRange {
  std::uint32_t address;
  std::uint32_t size;
};

// The longest guest string a host service reads, in characters.
inline constexpr std::uint32_t kStringLimit = 0x100000;

// The guest's 32-bit address space: one 4 GiB host reservation that x86port addresses as a single
// contiguous X86pMem from guest 0. Pages are committed read/write; the host VM faults on the rest.
class AddressSpace {
public:
  AddressSpace();
  ~AddressSpace();
  AddressSpace(const AddressSpace &) = delete;
  AddressSpace &operator=(const AddressSpace &) = delete;
  AddressSpace(AddressSpace &&) = delete;
  AddressSpace &operator=(AddressSpace &&) = delete;

  // Commits the page-rounded range; refuses, changing nothing, if any page is already committed.
  [[nodiscard]] bool commit(std::uint32_t base, std::uint32_t size);
  // Commits the lowest free page-aligned range of `size` bytes at or above kFloatingFloor.
  [[nodiscard]] std::optional<std::uint32_t> commit_anywhere(std::uint32_t size);
  // Commits the highest free page-aligned range of `size` bytes that ends at or below kUserTop.
  [[nodiscard]] std::optional<std::uint32_t> commit_top_down(std::uint32_t size);

  // Guest memory access through x86port; false or empty when any byte is outside committed memory.
  [[nodiscard]] bool write(std::uint32_t address, std::span<const std::uint8_t> bytes) const;
  [[nodiscard]] bool read(std::uint32_t address, std::span<std::uint8_t> bytes) const;
  [[nodiscard]] std::optional<std::uint32_t> read32(std::uint32_t address) const;
  [[nodiscard]] bool write32(std::uint32_t address, std::uint32_t value) const;
  [[nodiscard]] bool write64(std::uint32_t address, std::uint64_t value) const;
  [[nodiscard]] bool zero(GuestRange range) const;
  // A NUL-terminated byte string of at most kStringLimit bytes; empty when unterminated or unmapped.
  [[nodiscard]] std::optional<std::string> read_string(std::uint32_t address) const;
  // The same for a NUL-terminated UTF-16 string of at most kStringLimit units.
  [[nodiscard]] std::optional<std::u16string> read_wide_string(std::uint32_t address) const;

  [[nodiscard]] const X86pMem &memory() const {
    return memory_;
  }

private:
  [[nodiscard]] bool is_free(std::uint32_t base, std::uint32_t size) const;
  [[nodiscard]] bool committed(std::uint32_t address, std::uint32_t size) const;

  std::uint8_t *host_ = nullptr;
  std::vector<bool> committed_pages_;
  X86pMem memory_{};
};

} // namespace win32guest::memory
