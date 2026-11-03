#pragma once

#include <cstdint>

namespace win32guest::kernel {

// The processors the guest sees: the host's, at most the 32 an x86 affinity mask can name.
struct Processors {
  std::uint32_t count;
  std::uint32_t mask;
};

[[nodiscard]] Processors guest_processors();

} // namespace win32guest::kernel
