#pragma once

#include <atomic>
#include <cstdint>
#include <optional>

namespace win32guest::process {

// TlsAlloc indices, process-wide, changed under the guest lock and read without it; each thread's values live in its
// TEB.
class TlsIndices {
public:
  static constexpr std::uint32_t kSlots = 64;
  // TEB offset of the TlsSlots array.
  static constexpr std::uint32_t kTebSlots = 0xe10;

  std::optional<std::uint32_t> allocate();
  bool free(std::uint32_t index);
  [[nodiscard]] bool allocated(std::uint32_t index) const {
    return index < kSlots && (used_.load(std::memory_order_relaxed) >> index & 1) != 0;
  }

private:
  std::atomic<std::uint64_t> used_ = 0; // bit i: index i
};

} // namespace win32guest::process
