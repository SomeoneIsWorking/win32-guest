#include "win32guest/d3d9/method_marshal.hpp"

#include <array>

namespace win32guest::d3d9 {
namespace {

using imports::Service;

constexpr std::array kSwapChain9{
    Service{{"d3d9.dll", "IDirect3DSwapChain9::QueryInterface"}, &query_interface<IDirect3DSwapChain9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, AddRef),
    Service{{"d3d9.dll", "IDirect3DSwapChain9::Release"}, &release<IDirect3DSwapChain9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, Present),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetFrontBufferData),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetBackBuffer),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetRasterStatus),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetDisplayMode),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetDevice),
    WIN32GUEST_D3D9_SLOT(IDirect3DSwapChain9, GetPresentParameters),
};

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3DSwapChain9>() {
  return kSwapChain9;
}

} // namespace win32guest::d3d9
