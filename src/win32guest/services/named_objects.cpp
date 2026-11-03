#include "win32guest/services/named_objects.hpp"

#include "win32guest/services/guest_buffers.hpp"

namespace win32guest::services {

std::optional<std::u16string> object_name(abi::GuestCall &call, unsigned index, bool wide_strings) {
  if (call.arg(index) == 0) {
    return std::nullopt;
  }
  if (wide_strings) {
    return call.wide_string_arg(index);
  }
  return wide(utf8_from_ansi(call.string_arg(index)));
}

} // namespace win32guest::services
