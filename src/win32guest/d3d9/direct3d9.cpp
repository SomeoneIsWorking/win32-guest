#include "win32guest/d3d9/adapter_modes.hpp"
#include "win32guest/d3d9/device_data.hpp"
#include "win32guest/d3d9/method_marshal.hpp"

#include <lucent/log.h>

#include <array>
#include <string>

namespace win32guest::d3d9 {
namespace {

using abi::GuestCall;
using imports::Service;
using process::Process;

// (SDK version)
void direct3d_create9(GuestCall &call, Process &process) {
  const std::uint32_t sdk = call.arg(0);
  IDirect3D9 *const direct3d = Direct3DCreate9(sdk);
  lucent::info("d3d9", "Direct3DCreate9({}) {}", sdk, direct3d == nullptr ? "failed" : "created");
  call.ret(process.extension<Bridge>().guest(process, direct3d, interface_slots<IDirect3D9>()));
}

// (options)
void perf_set_options(GuestCall &call, Process & /*process*/) {
  D3DPERF_SetOptions(call.arg(0));
  call.ret(0);
}

// (color, name): DXVK's WCHAR is the host wchar_t.
void perf_begin_event(GuestCall &call, Process & /*process*/) {
  std::wstring name;
  if (call.arg(1) != 0) {
    const std::u16string units = call.wide_string_arg(1);
    name.assign(units.begin(), units.end());
  }
  call.ret(static_cast<std::uint32_t>(D3DPERF_BeginEvent(call.arg(0), name.c_str())));
}

void perf_end_event(GuestCall &call, Process & /*process*/) {
  call.ret(static_cast<std::uint32_t>(D3DPERF_EndEvent()));
}

constexpr std::array kExports{
    Service{{"d3d9.dll", "Direct3DCreate9"}, direct3d_create9, 1},
    Service{{"d3d9.dll", "D3DPERF_SetOptions"}, perf_set_options, 1},
    Service{{"d3d9.dll", "D3DPERF_BeginEvent"}, perf_begin_event, 2},
    Service{{"d3d9.dll", "D3DPERF_EndEvent"}, perf_end_event, 0},
};

constexpr std::array kDirect3D9{
    Service{{"d3d9.dll", "IDirect3D9::QueryInterface"}, &query_interface<IDirect3D9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3D9, AddRef),
    Service{{"d3d9.dll", "IDirect3D9::Release"}, &release<IDirect3D9>, 1},
    WIN32GUEST_D3D9_PENDING(IDirect3D9, RegisterSoftwareDevice),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterCount),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterIdentifier),
    Service{{"d3d9.dll", "IDirect3D9::GetAdapterModeCount"}, get_adapter_mode_count, 3},
    Service{{"d3d9.dll", "IDirect3D9::EnumAdapterModes"}, enum_adapter_modes, 5},
    Service{{"d3d9.dll", "IDirect3D9::GetAdapterDisplayMode"}, get_adapter_display_mode, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceType),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceFormat),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceMultiSampleType),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDepthStencilMatch),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceFormatConversion),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetDeviceCaps),
    WIN32GUEST_D3D9_PENDING(IDirect3D9, GetAdapterMonitor),
    Service{{"d3d9.dll", "IDirect3D9::CreateDevice"}, &create_device, 7},
};

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3D9>() {
  return kDirect3D9;
}

void add_d3d9_services(imports::Catalog &catalog) {
  catalog.add(kExports);
  catalog.add_slots(kDirect3D9);
  catalog.add_slots(interface_slots<IDirect3DDevice9>());
  catalog.add_slots(interface_slots<IDirect3DSwapChain9>());
  catalog.add_slots(interface_slots<IDirect3DSurface9>());
  catalog.add_slots(interface_slots<IDirect3DVolume9>());
  catalog.add_slots(interface_slots<IDirect3DVertexBuffer9>());
  catalog.add_slots(interface_slots<IDirect3DIndexBuffer9>());
  catalog.add_slots(interface_slots<IDirect3DBaseTexture9>());
  catalog.add_slots(interface_slots<IDirect3DTexture9>());
  catalog.add_slots(interface_slots<IDirect3DCubeTexture9>());
  catalog.add_slots(interface_slots<IDirect3DVolumeTexture9>());
  catalog.add_slots(interface_slots<IDirect3DVertexDeclaration9>());
  catalog.add_slots(interface_slots<IDirect3DVertexShader9>());
  catalog.add_slots(interface_slots<IDirect3DPixelShader9>());
  catalog.add_slots(interface_slots<IDirect3DStateBlock9>());
  catalog.add_slots(interface_slots<IDirect3DQuery9>());
}

} // namespace win32guest::d3d9
