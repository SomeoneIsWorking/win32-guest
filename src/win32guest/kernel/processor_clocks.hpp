#pragma once

#include <cstdint>
#include <vector>

namespace win32guest::kernel {

// One host processor's clock as Windows' PROCESSOR_POWER_INFORMATION reports it, in MHz.
struct ProcessorClock {
  std::uint32_t max_mhz;
  std::uint32_t current_mhz;
  std::uint32_t limit_mhz;
};

// The clocks of the first `count` host processors: Linux cpufreq, else /proc/cpuinfo's "cpu MHz".
// Throws std::runtime_error when the host reports neither.
[[nodiscard]] std::vector<ProcessorClock> processor_clocks(std::uint32_t count);

} // namespace win32guest::kernel
