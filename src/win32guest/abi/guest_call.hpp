#pragma once

#include "win32guest/memory/address_space.hpp"

#include "cpu.h"

#include <cstdint>
#include <string>

namespace win32guest::abi {

// TEB offset of the thread id.
inline constexpr std::uint32_t kTebThreadId = 0x24;

// One guest call into a host service, entered with ESP on the caller's return address. Argument
// reads throw std::runtime_error when the guest stack or a pointed-to string is unmapped.
class GuestCall {
public:
  GuestCall(X86pCpu &cpu, const memory::AddressSpace &memory) : cpu_(cpu), memory_(memory) {}

  [[nodiscard]] std::uint32_t arg(unsigned index) const {
    if (const auto value = memory_.read32(arg_address(index))) {
      return *value;
    }
    unmapped_arg(index);
  }
  // The NUL-terminated narrow string argument `index` points at.
  [[nodiscard]] std::string string_arg(unsigned index) const;
  [[nodiscard]] std::u16string wide_string_arg(unsigned index) const;
  [[nodiscard]] std::uint32_t return_address() const;

  // The calling thread's GetLastError value, kept in its TEB as Windows does.
  void set_last_error(std::uint32_t code) const;
  [[nodiscard]] std::uint32_t last_error() const;
  // The calling thread's id, from its TEB.
  [[nodiscard]] std::uint32_t thread_id() const;

  // The value the service returns in EAX; the thread returns to the caller after the service.
  void ret(std::uint32_t eax) {
    cpu_.reg[kX86pEax] = eax;
  }
  // A 64-bit value, in EDX:EAX.
  void ret64(std::uint64_t value);
  // The service set EIP and ESP itself, so the thread continues there instead of returning.
  void transfer() {
    transferred_ = true;
  }
  [[nodiscard]] bool transferred() const {
    return transferred_;
  }

  [[nodiscard]] X86pCpu &cpu() {
    return cpu_;
  }
  [[nodiscard]] const memory::AddressSpace &memory() const {
    return memory_;
  }

private:
  [[nodiscard]] std::uint32_t arg_address(unsigned index) const {
    return cpu_.reg[kX86pEsp] + 4 + index * 4;
  }
  [[noreturn]] void unmapped_arg(unsigned index) const;

  X86pCpu &cpu_;
  const memory::AddressSpace &memory_;
  bool transferred_ = false;
};

} // namespace win32guest::abi
