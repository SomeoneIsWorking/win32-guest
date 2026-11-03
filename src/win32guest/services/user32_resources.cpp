#include "win32guest/services/user32_resources.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/resource_arguments.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint16_t kRtGroupCursor = 12;
constexpr std::uint16_t kRtGroupIcon = 14;
constexpr std::uint32_t kImageIcon = 1;
constexpr std::uint32_t kImageCursor = 2;
constexpr std::uint32_t kLrLoadFromFile = 0x10;

// An icon or cursor from `instance`'s resources, or the system's stock set for instance 0.
void load(abi::GuestCall &call, process::Process &process, user::IconKind kind) {
  const std::uint32_t instance = call.arg(0);
  const image::ResourceKey name = resource_key(call, 1, true);
  if (instance == 0) {
    if (!std::holds_alternative<std::uint16_t>(name)) {
      call.set_last_error(kErrorResourceNameNotFound);
      call.ret(0);
      return;
    }
    call.ret(process.icons().shared(process.user_handles(), kind, 0, name));
    return;
  }
  const image::MappedImage *module = resource_module(process, instance);
  if (module == nullptr) {
    call.set_last_error(kErrorResourceNameNotFound);
    call.ret(0);
    return;
  }
  const std::uint16_t group = kind == user::IconKind::Icon ? kRtGroupIcon : kRtGroupCursor;
  if (!module->find_resource(group, name)) {
    call.set_last_error(kErrorResourceNameNotFound);
    call.ret(0);
    return;
  }
  call.ret(process.icons().shared(process.user_handles(), kind, instance, name));
}

// (instance, name)
void load_icon_w(abi::GuestCall &call, process::Process &process) {
  load(call, process, user::IconKind::Icon);
}

void load_cursor_w(abi::GuestCall &call, process::Process &process) {
  load(call, process, user::IconKind::Cursor);
}

// (instance, name, type, cx, cy, flags): icons and cursors from resources. The size is the
// renderer's concern; one handle stands for every size of a resource.
void load_image_w(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t type = call.arg(2);
  if ((call.arg(5) & kLrLoadFromFile) != 0 || (type != kImageIcon && type != kImageCursor)) {
    throw std::runtime_error(std::format("LoadImageW(type {}, flags {:#x}) is not modelled", type, call.arg(5)));
  }
  load(call, process, type == kImageIcon ? user::IconKind::Icon : user::IconKind::Cursor);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "LoadIconW"}, load_icon_w, 2},
    imports::Service{{"user32.dll", "LoadCursorW"}, load_cursor_w, 2},
    imports::Service{{"user32.dll", "LoadImageW"}, load_image_w, 6},
};

} // namespace

std::span<const imports::Service> user32_resources() {
  return kServices;
}

} // namespace win32guest::services
