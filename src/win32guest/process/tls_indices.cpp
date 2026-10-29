#include "win32guest/process/tls_indices.hpp"

namespace win32guest::process {

std::optional<std::uint32_t> TlsIndices::allocate() {
  for (std::uint32_t index = 0; index < kSlots; ++index) {
    if (!used_.test(index)) {
      used_.set(index);
      return index;
    }
  }
  return std::nullopt;
}

bool TlsIndices::free(std::uint32_t index) {
  if (!allocated(index)) {
    return false;
  }
  used_.reset(index);
  return true;
}

} // namespace win32guest::process
