#include "win32guest/d3d9/method_marshal.hpp"

#include "win32guest/user/host_windows.hpp"

#include <array>
#include <format>

namespace win32guest::d3d9 {
namespace {

using services::load32;
using services::store32;

// D3DPRESENT_PARAMETERS in the guest: 14 dwords, hDeviceWindow the eighth.
constexpr std::uint32_t kPresentDwords = 14;
constexpr std::uint32_t kDeviceWindow = 7;

template <typename T> T as(std::uint32_t raw) {
  return static_cast<T>(raw);
}

} // namespace

HWND host_window(process::Process &process, std::uint32_t window) {
  if (window == 0) {
    return nullptr;
  }
  const std::shared_ptr<user::Window> found = process.windows().get(window);
  if (!found || found->host() == nullptr) {
    throw std::runtime_error(std::format("{:#x} is no window with a host window for Direct3D 9", window));
  }
  return found->host();
}

std::uint32_t guest_window(process::Process &process, HWND window) {
  if (window == nullptr) {
    return 0;
  }
  return process.windows().by_host(user::HostWindows::id(static_cast<SDL_Window *>(window)));
}

Argument<D3DPRESENT_PARAMETERS *>::Argument(Context &context, std::uint32_t raw) : address(raw) {
  if (address == 0) {
    return;
  }
  std::array<std::uint32_t, kPresentDwords> fields{};
  for (std::uint32_t i = 0; i < kPresentDwords; ++i) {
    fields.at(i) = load32(context.call.memory(), address + i * 4);
  }
  value = D3DPRESENT_PARAMETERS{
      .BackBufferWidth = fields[0],
      .BackBufferHeight = fields[1],
      .BackBufferFormat = as<D3DFORMAT>(fields[2]),
      .BackBufferCount = fields[3],
      .MultiSampleType = as<D3DMULTISAMPLE_TYPE>(fields[4]),
      .MultiSampleQuality = fields[5],
      .SwapEffect = as<D3DSWAPEFFECT>(fields[6]),
      .hDeviceWindow = host_window(context.process, fields[kDeviceWindow]),
      .Windowed = as<WINBOOL>(fields[8]),
      .EnableAutoDepthStencil = as<WINBOOL>(fields[9]),
      .AutoDepthStencilFormat = as<D3DFORMAT>(fields[10]),
      .Flags = fields[11],
      .FullScreen_RefreshRateInHz = fields[12],
      .PresentationInterval = fields[13],
  };
  const user::HostWindows &windows = context.process.host_windows();
  if (!windows.display_pixels() || value->hDeviceWindow == nullptr) {
    return;
  }
  windows.fill_display(static_cast<SDL_Window *>(value->hDeviceWindow), value->Windowed == FALSE);
  if (value->Windowed == FALSE) {
    display_refresh = value->FullScreen_RefreshRateInHz;
    value->Windowed = TRUE;
    value->FullScreen_RefreshRateInHz = 0;
  }
}

void Argument<D3DPRESENT_PARAMETERS *>::finish(Context &context) const {
  if (!value) {
    return;
  }
  D3DPRESENT_PARAMETERS parameters = *value;
  if (display_refresh) {
    parameters.Windowed = FALSE;
    parameters.FullScreen_RefreshRateInHz = *display_refresh;
  }
  const std::array<std::uint32_t, kPresentDwords> fields{
      parameters.BackBufferWidth,
      parameters.BackBufferHeight,
      static_cast<std::uint32_t>(parameters.BackBufferFormat),
      parameters.BackBufferCount,
      static_cast<std::uint32_t>(parameters.MultiSampleType),
      parameters.MultiSampleQuality,
      static_cast<std::uint32_t>(parameters.SwapEffect),
      guest_window(context.process, parameters.hDeviceWindow),
      static_cast<std::uint32_t>(parameters.Windowed),
      static_cast<std::uint32_t>(parameters.EnableAutoDepthStencil),
      static_cast<std::uint32_t>(parameters.AutoDepthStencilFormat),
      parameters.Flags,
      parameters.FullScreen_RefreshRateInHz,
      parameters.PresentationInterval,
  };
  for (std::uint32_t i = 0; i < kPresentDwords; ++i) {
    store32(context.call.memory(), address + i * 4, fields.at(i));
  }
}

void Argument<D3DDEVICE_CREATION_PARAMETERS *>::finish(Context &context) const {
  if (address == 0) {
    return;
  }
  store32(context.call.memory(), address, value.AdapterOrdinal);
  store32(context.call.memory(), address + 4, static_cast<std::uint32_t>(value.DeviceType));
  store32(context.call.memory(), address + 8, guest_window(context.process, value.hFocusWindow));
  store32(context.call.memory(), address + 12, value.BehaviorFlags);
}

} // namespace win32guest::d3d9
