#include "win32guest/d3d9/device_data.hpp"
#include "win32guest/d3d9/method_marshal.hpp"

#include <array>

namespace win32guest::d3d9 {
namespace {

using imports::Service;

constexpr std::array kVertexDeclaration9{
    Service{
        {"d3d9.dll", "IDirect3DVertexDeclaration9::QueryInterface"}, &query_interface<IDirect3DVertexDeclaration9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexDeclaration9, AddRef),
    Service{{"d3d9.dll", "IDirect3DVertexDeclaration9::Release"}, &release<IDirect3DVertexDeclaration9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexDeclaration9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DVertexDeclaration9, GetDeclaration),
};

constexpr std::array kVertexShader9{
    Service{{"d3d9.dll", "IDirect3DVertexShader9::QueryInterface"}, &query_interface<IDirect3DVertexShader9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexShader9, AddRef),
    Service{{"d3d9.dll", "IDirect3DVertexShader9::Release"}, &release<IDirect3DVertexShader9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexShader9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DVertexShader9, GetFunction),
};

constexpr std::array kPixelShader9{
    Service{{"d3d9.dll", "IDirect3DPixelShader9::QueryInterface"}, &query_interface<IDirect3DPixelShader9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DPixelShader9, AddRef),
    Service{{"d3d9.dll", "IDirect3DPixelShader9::Release"}, &release<IDirect3DPixelShader9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DPixelShader9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DPixelShader9, GetFunction),
};

constexpr std::array kStateBlock9{
    Service{{"d3d9.dll", "IDirect3DStateBlock9::QueryInterface"}, &query_interface<IDirect3DStateBlock9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DStateBlock9, AddRef),
    Service{{"d3d9.dll", "IDirect3DStateBlock9::Release"}, &release<IDirect3DStateBlock9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DStateBlock9, GetDevice),
    WIN32GUEST_D3D9_SLOT(IDirect3DStateBlock9, Capture),
    process::unlocked_service<&apply_state_block, 1>({"d3d9.dll", "IDirect3DStateBlock9::Apply"}),
};

constexpr std::array kQuery9{
    Service{{"d3d9.dll", "IDirect3DQuery9::QueryInterface"}, &query_interface<IDirect3DQuery9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DQuery9, AddRef),
    Service{{"d3d9.dll", "IDirect3DQuery9::Release"}, &release<IDirect3DQuery9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DQuery9, GetDevice),
    WIN32GUEST_D3D9_SLOT(IDirect3DQuery9, GetType),
    WIN32GUEST_D3D9_SLOT(IDirect3DQuery9, GetDataSize),
    WIN32GUEST_D3D9_SLOT(IDirect3DQuery9, Issue),
    process::unlocked_service<&query_get_data, 4>({"d3d9.dll", "IDirect3DQuery9::GetData"}),
};

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3DVertexDeclaration9>() {
  return kVertexDeclaration9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DVertexShader9>() {
  return kVertexShader9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DPixelShader9>() {
  return kPixelShader9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DStateBlock9>() {
  return kStateBlock9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DQuery9>() {
  return kQuery9;
}

} // namespace win32guest::d3d9
