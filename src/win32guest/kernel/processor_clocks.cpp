#include "win32guest/kernel/processor_clocks.hpp"

#include <charconv>
#include <format>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace win32guest::kernel {
namespace {

constexpr std::uint32_t kKhzPerMhz = 1000;

// A cpufreq value of processor `index`, in MHz.
std::optional<std::uint32_t> cpufreq_mhz(std::uint32_t index, std::string_view file) {
  std::ifstream in(std::format("/sys/devices/system/cpu/cpu{}/cpufreq/{}", index, file));
  std::uint64_t khz = 0;
  if (!(in >> khz) || khz == 0) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(khz / kKhzPerMhz);
}

// /proc/cpuinfo's "cpu MHz" lines, one per processor in order.
std::vector<std::uint32_t> cpuinfo_mhz() {
  std::vector<std::uint32_t> values;
  std::ifstream in("/proc/cpuinfo");
  std::string line;
  constexpr std::string_view kKey = "cpu MHz";
  while (std::getline(in, line)) {
    const std::size_t colon = line.find(':');
    if (!line.starts_with(kKey) || colon == std::string::npos) {
      continue;
    }
    const std::string_view text = std::string_view(line).substr(colon + 1);
    const std::size_t first = text.find_first_not_of(' ');
    double mhz = 0;
    if (first != std::string_view::npos &&
        std::from_chars(text.data() + first, text.data() + text.size(), mhz).ec == std::errc()) {
      values.push_back(static_cast<std::uint32_t>(mhz));
    }
  }
  return values;
}

} // namespace

std::vector<ProcessorClock> processor_clocks(std::uint32_t count) {
  std::vector<ProcessorClock> clocks;
  const std::vector<std::uint32_t> listed = cpuinfo_mhz();
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto max = cpufreq_mhz(i, "cpuinfo_max_freq");
    const auto current = cpufreq_mhz(i, "scaling_cur_freq");
    const auto limit = cpufreq_mhz(i, "scaling_max_freq");
    if (max && current) {
      clocks.push_back({*max, *current, limit.value_or(*max)});
    } else if (i < listed.size()) {
      clocks.push_back({listed[i], listed[i], listed[i]});
    } else {
      throw std::runtime_error(std::format("the host reports no clock for processor {}", i));
    }
  }
  return clocks;
}

} // namespace win32guest::kernel
