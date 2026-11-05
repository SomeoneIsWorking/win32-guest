#include "win32guest/services/advapi32_random.hpp"

#include "win32guest/process/process.hpp"

#include <sys/random.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>

namespace win32guest::services {
namespace {

constexpr std::size_t kEntropyChunk = 256; // getentropy's limit

// (buffer, length): RtlGenRandom, exported as SystemFunction036.
void system_function_036(abi::GuestCall &call, process::Process & /*process*/) {
  std::uint32_t address = call.arg(0);
  std::uint32_t remaining = call.arg(1);
  std::array<std::uint8_t, kEntropyChunk> chunk{};
  while (remaining != 0) {
    const std::uint32_t bytes = std::min<std::uint32_t>(remaining, kEntropyChunk);
    if (getentropy(chunk.data(), bytes) != 0 || !call.memory().write(address, std::span(chunk).first(bytes))) {
      call.ret(0);
      return;
    }
    address += bytes;
    remaining -= bytes;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"advapi32.dll", "SystemFunction036"}, system_function_036, 2},
};

} // namespace

std::span<const imports::Service> advapi32_random() {
  return kServices;
}

} // namespace win32guest::services
