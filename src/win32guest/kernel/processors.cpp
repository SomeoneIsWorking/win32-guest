#include "win32guest/kernel/processors.hpp"

#include <algorithm>
#include <thread>

namespace win32guest::kernel {
namespace {

constexpr std::uint32_t kMaskBits = 32;

} // namespace

Processors guest_processors() {
  const std::uint32_t count = std::clamp<std::uint32_t>(std::thread::hardware_concurrency(), 1, kMaskBits);
  return {count, count == kMaskBits ? 0xffffffffU : (1U << count) - 1};
}

} // namespace win32guest::kernel
