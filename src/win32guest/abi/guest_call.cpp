#include "win32guest/abi/guest_call.hpp"

#include <format>
#include <stdexcept>

namespace win32guest::abi {
namespace {

// Longer than any path or symbol a Win32 API accepts in one narrow string.
constexpr std::uint32_t kTebThreadId = 0x24;
constexpr std::uint32_t kTebLastError = 0x34;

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
  if (auto text = memory_.read_string(pointer)) {
    return *text;
  }
  throw std::runtime_error(std::format("string argument {} at {:#010x} is unmapped or unterminated", index, pointer));
}

std::u16string GuestCall::wide_string_arg(unsigned index) const {
  const std::uint32_t pointer = arg(index);
  if (auto text = memory_.read_wide_string(pointer)) {
    return *text;
  }
  throw std::runtime_error(
      std::format("wide string argument {} at {:#010x} is unmapped or unterminated", index, pointer));
}

std::uint32_t GuestCall::return_address() const {
  if (auto value = memory_.read32(cpu_.reg[kX86pEsp])) {
    return *value;
  }
  throw std::runtime_error(std::format("return address at {:#010x} is unmapped", cpu_.reg[kX86pEsp]));
}

void GuestCall::set_last_error(std::uint32_t code) const {
  if (!memory_.write32(cpu_.fs_base + kTebLastError, code)) {
    throw std::runtime_error("the calling thread's TEB is unmapped");
  }
}

std::uint32_t GuestCall::thread_id() const {
  if (auto value = memory_.read32(cpu_.fs_base + kTebThreadId)) {
    return *value;
  }
  throw std::runtime_error("the calling thread's TEB is unmapped");
}

std::uint32_t GuestCall::last_error() const {
  if (auto value = memory_.read32(cpu_.fs_base + kTebLastError)) {
    return *value;
  }
  throw std::runtime_error("the calling thread's TEB is unmapped");
}

void GuestCall::ret(std::uint32_t eax) {
  cpu_.reg[kX86pEax] = eax;
}

void GuestCall::ret64(std::uint64_t value) {
  cpu_.reg[kX86pEax] = static_cast<std::uint32_t>(value);
  cpu_.reg[kX86pEdx] = static_cast<std::uint32_t>(value >> 32);
}

} // namespace win32guest::abi
