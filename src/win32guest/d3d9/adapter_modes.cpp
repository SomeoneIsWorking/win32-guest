#include "win32guest/d3d9/adapter_modes.hpp"

#include "win32guest/d3d9/method_marshal.hpp"

namespace win32guest::d3d9 {
namespace {

using services::store32;

// The display mode the desktop runs at, for its refresh rate and format.
D3DDISPLAYMODE desktop_mode(abi::GuestCall &call, process::Process &process) {
  D3DDISPLAYMODE mode{.Width = 0, .Height = 0, .RefreshRate = 0, .Format = D3DFMT_X8R8G8B8};
  auto *const direct3d = static_cast<IDirect3D9 *>(process.extension<Bridge>().host(call.arg(0)));
  static_cast<void>(direct3d->GetAdapterDisplayMode(call.arg(1), &mode));
  return mode;
}

void store_mode(abi::GuestCall &call, std::uint32_t address, user::Point size, const D3DDISPLAYMODE &desktop) {
  store32(call.memory(), address, static_cast<std::uint32_t>(size.x));
  store32(call.memory(), address + 4, static_cast<std::uint32_t>(size.y));
  store32(call.memory(), address + 8, desktop.RefreshRate);
  store32(call.memory(), address + 12, static_cast<std::uint32_t>(desktop.Format));
}

} // namespace

// (this, adapter, format)
void get_adapter_mode_count(abi::GuestCall &call, process::Process &process) {
  const auto modes = process.desktop().modes();
  if (modes.empty()) {
    Forward<&IDirect3D9::GetAdapterModeCount>::handle(call, process);
    return;
  }
  call.ret(call.arg(2) == static_cast<std::uint32_t>(D3DFMT_X8R8G8B8) ? static_cast<std::uint32_t>(modes.size()) : 0);
}

// (this, adapter, format, mode, D3DDISPLAYMODE)
void enum_adapter_modes(abi::GuestCall &call, process::Process &process) {
  const auto modes = process.desktop().modes();
  if (modes.empty()) {
    Forward<&IDirect3D9::EnumAdapterModes>::handle(call, process);
    return;
  }
  const std::uint32_t mode = call.arg(3);
  if (call.arg(2) != static_cast<std::uint32_t>(D3DFMT_X8R8G8B8) || mode >= modes.size() || call.arg(4) == 0) {
    call.ret(static_cast<std::uint32_t>(D3DERR_INVALIDCALL));
    return;
  }
  store_mode(call, call.arg(4), modes[mode], desktop_mode(call, process));
  call.ret(static_cast<std::uint32_t>(D3D_OK));
}

// (this, adapter, D3DDISPLAYMODE)
void get_adapter_display_mode(abi::GuestCall &call, process::Process &process) {
  if (process.desktop().modes().empty() || call.arg(2) == 0) {
    Forward<&IDirect3D9::GetAdapterDisplayMode>::handle(call, process);
    return;
  }
  const user::Rect screen = process.desktop().screen();
  store_mode(call, call.arg(2), {screen.width(), screen.height()}, desktop_mode(call, process));
  call.ret(static_cast<std::uint32_t>(D3D_OK));
}

} // namespace win32guest::d3d9
