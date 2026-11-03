#include "win32guest/services/oleaut32_strings.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <vector>

namespace win32guest::services {
namespace {

// A BSTR points past a 4-byte byte count and is followed by a UTF-16 NUL.
constexpr std::uint32_t kPrefixBytes = 4;

// #2 SysAllocString(text): a copy, or null for a null argument.
void sys_alloc_string(abi::GuestCall &call, process::Process &process) {
  if (call.arg(0) == 0) {
    call.ret(0);
    return;
  }
  const std::u16string text = call.wide_string_arg(0);
  const auto bytes = static_cast<std::uint32_t>(text.size() * 2);
  const auto block = process.heaps().allocate(process.heaps().process_heap(), kPrefixBytes + bytes + 2, false);
  if (!block) {
    call.ret(0);
    return;
  }
  store32(call.memory(), *block, bytes);
  copy_wide(call.memory(), {*block + kPrefixBytes, static_cast<std::uint32_t>(text.size() + 1)}, text);
  call.ret(*block + kPrefixBytes);
}

// #6 SysFreeString(bstr); null is allowed.
void sys_free_string(abi::GuestCall &call, process::Process &process) {
  if (call.arg(0) != 0) {
    static_cast<void>(process.heaps().free(process.heaps().process_heap(), call.arg(0) - kPrefixBytes));
  }
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"oleaut32.dll", "#2"}, sys_alloc_string, 1},
    imports::Service{{"oleaut32.dll", "#6"}, sys_free_string, 1},
};

} // namespace

std::span<const imports::Service> oleaut32_strings() {
  return kServices;
}

} // namespace win32guest::services
