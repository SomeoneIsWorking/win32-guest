#pragma once

#include <bitset>
#include <cstdint>
#include <optional>

namespace win32guest::process {

// TlsAlloc indices, process-wide; each thread's values live in its TEB.
class TlsIndices {
public:
  static constexpr std::uint32_t kSlots = 64;
  // TEB offset of the TlsSlots array.
  static constexpr std::uint32_t kTebSlots = 0xe10;

  std::optional<std::uint32_t> allocate();
  bool free(std::uint32_t index);
  [[nodiscard]] bool allocated(std::uint32_t index) const {
    return index < kSlots && used_.test(index);
  }

private:
  std::bitset<kSlots> used_;
};

} // namespace win32guest::process
