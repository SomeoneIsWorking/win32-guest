#include "win32guest/services/resource_arguments.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <charconv>
#include <string>

namespace win32guest::services {
namespace {

// A name or type argument below this is an integer ID (MAKEINTRESOURCE).
constexpr std::uint32_t kIntegerResourceLimit = 0x10000;

} // namespace

const image::MappedImage *resource_module(process::Process &process, std::uint32_t handle) {
  return handle == 0 ? &process.executable() : process.modules().image_at(handle);
}

image::ResourceKey resource_key(const abi::GuestCall &call, unsigned index, bool wide_strings) {
  if (call.arg(index) < kIntegerResourceLimit) {
    return static_cast<std::uint16_t>(call.arg(index));
  }
  std::u16string name = wide_strings ? call.wide_string_arg(index) : wide(utf8_from_ansi(call.string_arg(index)));
  if (name.size() > 1 && name[0] == u'#') {
    const std::string digits(name.begin() + 1, name.end());
    std::uint16_t id = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
    if (error == std::errc() && end == digits.data() + digits.size()) {
      return id;
    }
  }
  return name;
}

} // namespace win32guest::services
