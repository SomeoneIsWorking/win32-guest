#include "win32guest/services/user32_classes.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/window_messages.hpp"

#include <lucent/log.h>

#include <array>

namespace win32guest::services {
namespace {

// WNDCLASSEXW and WNDCLASSW lay out the same fields; WNDCLASSW lacks cbSize and hIconSm.
struct ClassLayout {
  std::uint32_t first; // the offset of `style`
  bool has_small_icon;
};

void register_class(abi::GuestCall &call, process::Process &process, ClassLayout layout) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t fields = call.arg(0) + layout.first;
  const auto field = [&](unsigned index) {
    return load32(memory, fields + index * 4);
  };
  const user::ClassKey key = class_key(memory, field(9));
  const auto *name = std::get_if<std::string>(&key);
  if (name == nullptr) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  user::WindowClass window_class{
      .name = *name,
      .style = field(0),
      .procedure = field(1),
      .class_extra = field(2),
      .window_extra = field(3),
      .instance = field(4),
      .icon = field(5),
      .cursor = field(6),
      .background = field(7),
      .small_icon = layout.has_small_icon ? field(10) : 0,
  };
  const std::optional<std::uint16_t> atom = process.window_classes().add(std::move(window_class));
  lucent::debug("windows", "register class \"{}\": {}", *name, atom ? "registered" : "exists");
  if (!atom) {
    call.set_last_error(kErrorClassAlreadyExists);
    call.ret(0);
    return;
  }
  call.ret(*atom);
}

// (WNDCLASSEXW*)
void register_class_ex_w(abi::GuestCall &call, process::Process &process) {
  register_class(call, process, {.first = 4, .has_small_icon = true});
}

// (WNDCLASSW*)
void register_class_w(abi::GuestCall &call, process::Process &process) {
  register_class(call, process, {.first = 0, .has_small_icon = false});
}

// (class, instance)
void unregister_class_w(abi::GuestCall &call, process::Process &process) {
  if (!process.window_classes().remove(class_key(call.memory(), call.arg(0)))) {
    call.set_last_error(kErrorClassDoesNotExist);
    call.ret(0);
    return;
  }
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "RegisterClassExW"}, register_class_ex_w, 1},
    imports::Service{{"user32.dll", "RegisterClassW"}, register_class_w, 1},
    imports::Service{{"user32.dll", "UnregisterClassW"}, unregister_class_w, 2},
};

} // namespace

std::span<const imports::Service> user32_classes() {
  return kServices;
}

} // namespace win32guest::services
