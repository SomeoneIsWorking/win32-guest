#include "win32guest/d3d9/method_marshal.hpp"

#include <lucent/log.h>

#include <array>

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

constexpr std::array kExports{
    Service{{"d3d9.dll", "Direct3DCreate9"}, direct3d_create9, 1},
};

constexpr std::array kDirect3D9{
    WIN32GUEST_D3D9_PENDING(IDirect3D9, QueryInterface),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, AddRef),
    Service{{"d3d9.dll", "IDirect3D9::Release"}, &release<IDirect3D9>, 1},
    WIN32GUEST_D3D9_PENDING(IDirect3D9, RegisterSoftwareDevice),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterCount),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterIdentifier),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterModeCount),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, EnumAdapterModes),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetAdapterDisplayMode),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceType),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceFormat),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceMultiSampleType),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDepthStencilMatch),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, CheckDeviceFormatConversion),
    WIN32GUEST_D3D9_SLOT(IDirect3D9, GetDeviceCaps),
    WIN32GUEST_D3D9_PENDING(IDirect3D9, GetAdapterMonitor),
    WIN32GUEST_D3D9_PENDING(IDirect3D9, CreateDevice),
};

void add_slots(imports::Catalog &catalog, std::span<const Service> slots) {
  for (const Service &slot : slots) {
    if (slot.handler != nullptr) {
      catalog.add(std::span(&slot, 1));
    }
  }
}

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3D9>() {
  return kDirect3D9;
}

void add_d3d9_services(imports::Catalog &catalog) {
  catalog.add(kExports);
  add_slots(catalog, kDirect3D9);
}

} // namespace win32guest::d3d9
