#include "win32guest/memory/address_space.hpp"

#include <sys/mman.h>

#include <cerrno>
#include <system_error>

namespace win32guest::memory {
namespace {

constexpr std::uint64_t kSpanBytes = 1ULL << 32;
constexpr std::uint64_t kPageCount = kSpanBytes / kPageSize;

std::uint64_t first_page(std::uint32_t address) {
  return address / kPageSize;
}

std::uint64_t end_page(std::uint32_t address, std::uint32_t size) {
  return (static_cast<std::uint64_t>(address) + size + kPageSize - 1) / kPageSize;
}

} // namespace

AddressSpace::AddressSpace() : committed_pages_(kPageCount, false) {
  void *reserved =
      mmap(nullptr, kSpanBytes + kGuardAbove, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (reserved == MAP_FAILED) {
    throw std::system_error(errno, std::generic_category(), "reserve the 4 GiB guest address space");
  }
  host_ = static_cast<std::uint8_t *>(reserved);
  memory_.host = host_;
  memory_.lo = 0;
  memory_.size = UINT32_MAX;
  memory_.guard_above = kGuardAbove;
}

AddressSpace::~AddressSpace() {
  munmap(host_, kSpanBytes + kGuardAbove);
}

bool AddressSpace::is_free(std::uint32_t base, std::uint32_t size) const {
  if (size == 0 || end_page(base, size) > kPageCount) {
    return false;
  }
  for (std::uint64_t page = first_page(base); page < end_page(base, size); ++page) {
    if (committed_pages_[page]) {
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
    if (!committed_pages_[page]) {
      return false;
    }
  }
  return true;
}

bool AddressSpace::commit(std::uint32_t base, std::uint32_t size) {
  if (!is_free(base, size)) {
    return false;
  }
  const std::uint64_t begin = first_page(base);
  const std::uint64_t end = end_page(base, size);
  if (mprotect(host_ + begin * kPageSize, (end - begin) * kPageSize, PROT_READ | PROT_WRITE) != 0) {
    return false;
  }
  for (std::uint64_t page = begin; page < end; ++page) {
    committed_pages_[page] = true;
  }
  return true;
}

std::optional<std::uint32_t> AddressSpace::commit_anywhere(std::uint32_t size) {
  const std::uint64_t pages = end_page(0, size);
  std::uint64_t run = 0;
  for (std::uint64_t page = first_page(kFloatingFloor); page < kPageCount; ++page) {
    run = committed_pages_[page] ? 0 : run + 1;
    if (run == pages) {
      const auto base = static_cast<std::uint32_t>((page + 1 - pages) * kPageSize);
      if (commit(base, size)) {
        return base;
      }
      return std::nullopt;
    }
  }
  return std::nullopt;
}

std::optional<std::uint32_t> AddressSpace::commit_top_down(std::uint32_t size) {
  const std::uint64_t pages = end_page(0, size);
  std::uint64_t run = 0;
  for (std::uint64_t page = first_page(kUserTop); page-- > 0;) {
    run = committed_pages_[page] ? 0 : run + 1;
    if (run == pages) {
      const auto base = static_cast<std::uint32_t>(page * kPageSize);
      if (commit(base, size)) {
        return base;
      }
      return std::nullopt;
    }
  }
  return std::nullopt;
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

bool AddressSpace::read(std::uint32_t address, std::span<std::uint8_t> bytes) const {
  if (bytes.empty()) {
    return true;
  }
  if (!committed(address, static_cast<std::uint32_t>(bytes.size()))) {
    return false;
  }
  return x86p_mem_read_bytes(&memory_, address, bytes.data(), static_cast<std::uint32_t>(bytes.size())) == 1;
}

std::optional<std::uint32_t> AddressSpace::read32(std::uint32_t address) const {
  std::uint32_t value = 0;
  if (!committed(address, 4) || x86p_mem_read(&memory_, address, 4, &value) != 1) {
    return std::nullopt;
  }
  return value;
}

bool AddressSpace::zero(GuestRange range) const {
  const std::vector<std::uint8_t> zeros(range.size, 0);
  return write(range.address, zeros);
}

std::optional<std::string> AddressSpace::read_string(std::uint32_t address) const {
  std::string text;
  for (std::uint32_t i = 0; i < kStringLimit; ++i) {
    std::uint32_t byte = 0;
    if (!committed(address + i, 1) || x86p_mem_read(&memory_, address + i, 1, &byte) != 1) {
      return std::nullopt;
    }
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
    std::uint32_t unit = 0;
    if (!committed(address + i * 2, 2) || x86p_mem_read(&memory_, address + i * 2, 2, &unit) != 1) {
      return std::nullopt;
    }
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
