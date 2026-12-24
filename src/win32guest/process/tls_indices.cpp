#include "win32guest/process/tls_indices.hpp"

namespace win32guest::process {

std::optional<std::uint32_t> TlsIndices::allocate() {
  for (std::uint32_t index = 0; index < kSlots; ++index) {
    if (!allocated(index)) {
      used_ |= std::uint64_t{1} << index;
      return index;
    }
  }
  return std::nullopt;
}

bool TlsIndices::free(std::uint32_t index) {
  if (!allocated(index)) {
    return false;
  }
  used_ &= ~(std::uint64_t{1} << index);
  return true;
}

} // namespace win32guest::process
