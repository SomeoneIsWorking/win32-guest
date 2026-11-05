#include "win32guest/services/user32_rects.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>

namespace win32guest::services {
namespace {

void store_rect(abi::GuestCall &call, std::array<std::uint32_t, 4> sides) {
  for (std::uint32_t index = 0; index < sides.size(); ++index) {
    store32(call.memory(), call.arg(0) + index * 4, sides.at(index));
  }
  call.ret(1);
}

// (rect, left, top, right, bottom)
void set_rect(abi::GuestCall &call, process::Process & /*process*/) {
  store_rect(call, {call.arg(1), call.arg(2), call.arg(3), call.arg(4)});
}

// (rect)
void set_rect_empty(abi::GuestCall &call, process::Process & /*process*/) {
  store_rect(call, {0, 0, 0, 0});
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "SetRect"}, set_rect, 5},
    imports::Service{{"user32.dll", "SetRectEmpty"}, set_rect_empty, 1},
};

} // namespace

std::span<const imports::Service> user32_rects() {
  return kServices;
}

} // namespace win32guest::services
