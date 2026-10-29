#include "win32guest/abi/guest_call.hpp"

#include <format>
#include <stdexcept>

namespace win32guest::abi {
namespace {

// Longer than any path or symbol a Win32 API accepts in one narrow string.
constexpr std::uint32_t kStringLimit = 0x8000;

} // namespace

std::uint32_t GuestCall::arg(unsigned index) const {
  const std::uint32_t address = cpu_.reg[kX86pEsp] + 4 + index * 4;
  if (auto value = memory_.read32(address)) {
    return *value;
  }
  throw std::runtime_error(std::format("argument {} at {:#010x} is unmapped", index, address));
}

std::string GuestCall::string_arg(unsigned index) const {
  const std::uint32_t pointer = arg(index);
  if (auto text = memory_.read_string(pointer, kStringLimit)) {
    return *text;
  }
  throw std::runtime_error(std::format("string argument {} at {:#010x} is unmapped or unterminated", index, pointer));
}

std::uint32_t GuestCall::return_address() const {
  if (auto value = memory_.read32(cpu_.reg[kX86pEsp])) {
    return *value;
  }
  throw std::runtime_error(std::format("return address at {:#010x} is unmapped", cpu_.reg[kX86pEsp]));
}

void GuestCall::ret_stdcall(std::uint32_t eax, unsigned argument_count) {
  cpu_.eip = return_address();
  cpu_.reg[kX86pEax] = eax;
  cpu_.reg[kX86pEsp] += 4 + argument_count * 4;
}

void GuestCall::ret_cdecl(std::uint32_t eax) {
  ret_stdcall(eax, 0);
}

} // namespace win32guest::abi
