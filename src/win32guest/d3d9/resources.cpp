#include "win32guest/d3d9/locks.hpp"
#include "win32guest/d3d9/method_marshal.hpp"

#include <array>

namespace win32guest::d3d9 {
namespace {

using imports::Service;

constexpr std::array kSurface9{
    Service{{"d3d9.dll", "IDirect3DSurface9::QueryInterface"}, &query_interface<IDirect3DSurface9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, AddRef),
    Service{{"d3d9.dll", "IDirect3DSurface9::Release"}, &release<IDirect3DSurface9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, GetType),
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, GetContainer),
    WIN32GUEST_D3D9_SLOT(IDirect3DSurface9, GetDesc),
    Service{{"d3d9.dll", "IDirect3DSurface9::LockRect"}, &lock_surface, 4},
    Service{{"d3d9.dll", "IDirect3DSurface9::UnlockRect"}, &unlock_surface, 1},
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, GetDC),
    WIN32GUEST_D3D9_PENDING(IDirect3DSurface9, ReleaseDC),
};

constexpr std::array kVolume9{
    Service{{"d3d9.dll", "IDirect3DVolume9::QueryInterface"}, &query_interface<IDirect3DVolume9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DVolume9, AddRef),
    Service{{"d3d9.dll", "IDirect3DVolume9::Release"}, &release<IDirect3DVolume9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVolume9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolume9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolume9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolume9, FreePrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolume9, GetContainer),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolume9, GetDesc),
    Service{{"d3d9.dll", "IDirect3DVolume9::LockBox"}, &lock_volume, 4},
    Service{{"d3d9.dll", "IDirect3DVolume9::UnlockBox"}, &unlock_volume, 1},
};

constexpr std::array kVertexBuffer9{
    Service{{"d3d9.dll", "IDirect3DVertexBuffer9::QueryInterface"}, &query_interface<IDirect3DVertexBuffer9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, AddRef),
    Service{{"d3d9.dll", "IDirect3DVertexBuffer9::Release"}, &release<IDirect3DVertexBuffer9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DVertexBuffer9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVertexBuffer9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVertexBuffer9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, GetType),
    Service{{"d3d9.dll", "IDirect3DVertexBuffer9::Lock"}, &lock_vertex_buffer, 5},
    Service{{"d3d9.dll", "IDirect3DVertexBuffer9::Unlock"}, &unlock_vertex_buffer, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVertexBuffer9, GetDesc),
};

constexpr std::array kIndexBuffer9{
    Service{{"d3d9.dll", "IDirect3DIndexBuffer9::QueryInterface"}, &query_interface<IDirect3DIndexBuffer9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, AddRef),
    Service{{"d3d9.dll", "IDirect3DIndexBuffer9::Release"}, &release<IDirect3DIndexBuffer9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DIndexBuffer9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DIndexBuffer9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DIndexBuffer9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, GetType),
    Service{{"d3d9.dll", "IDirect3DIndexBuffer9::Lock"}, &lock_index_buffer, 5},
    Service{{"d3d9.dll", "IDirect3DIndexBuffer9::Unlock"}, &unlock_index_buffer, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DIndexBuffer9, GetDesc),
};

constexpr std::array kBaseTexture9{
    Service{{"d3d9.dll", "IDirect3DBaseTexture9::QueryInterface"}, &query_interface<IDirect3DBaseTexture9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, AddRef),
    Service{{"d3d9.dll", "IDirect3DBaseTexture9::Release"}, &release<IDirect3DBaseTexture9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DBaseTexture9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DBaseTexture9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DBaseTexture9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetType),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, SetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetLevelCount),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, SetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DBaseTexture9, GenerateMipSubLevels),
};

constexpr std::array kTexture9{
    Service{{"d3d9.dll", "IDirect3DTexture9::QueryInterface"}, &query_interface<IDirect3DTexture9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, AddRef),
    Service{{"d3d9.dll", "IDirect3DTexture9::Release"}, &release<IDirect3DTexture9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DTexture9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DTexture9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DTexture9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetType),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, SetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetLevelCount),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, SetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GenerateMipSubLevels),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetLevelDesc),
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, GetSurfaceLevel),
    Service{{"d3d9.dll", "IDirect3DTexture9::LockRect"}, &lock_texture, 5},
    Service{{"d3d9.dll", "IDirect3DTexture9::UnlockRect"}, &unlock_texture, 2},
    WIN32GUEST_D3D9_SLOT(IDirect3DTexture9, AddDirtyRect),
};

constexpr std::array kCubeTexture9{
    Service{{"d3d9.dll", "IDirect3DCubeTexture9::QueryInterface"}, &query_interface<IDirect3DCubeTexture9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, AddRef),
    Service{{"d3d9.dll", "IDirect3DCubeTexture9::Release"}, &release<IDirect3DCubeTexture9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DCubeTexture9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DCubeTexture9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DCubeTexture9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetType),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, SetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetLevelCount),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, SetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GenerateMipSubLevels),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetLevelDesc),
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, GetCubeMapSurface),
    Service{{"d3d9.dll", "IDirect3DCubeTexture9::LockRect"}, &lock_cube_texture, 6},
    Service{{"d3d9.dll", "IDirect3DCubeTexture9::UnlockRect"}, &unlock_cube_texture, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DCubeTexture9, AddDirtyRect),
};

constexpr std::array kVolumeTexture9{
    Service{{"d3d9.dll", "IDirect3DVolumeTexture9::QueryInterface"}, &query_interface<IDirect3DVolumeTexture9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, AddRef),
    Service{{"d3d9.dll", "IDirect3DVolumeTexture9::Release"}, &release<IDirect3DVolumeTexture9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolumeTexture9, SetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolumeTexture9, GetPrivateData),
    WIN32GUEST_D3D9_PENDING(IDirect3DVolumeTexture9, FreePrivateData),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, SetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetPriority),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, PreLoad),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetType),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, SetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetLOD),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetLevelCount),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, SetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetAutoGenFilterType),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GenerateMipSubLevels),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetLevelDesc),
    WIN32GUEST_D3D9_SLOT(IDirect3DVolumeTexture9, GetVolumeLevel),
    Service{{"d3d9.dll", "IDirect3DVolumeTexture9::LockBox"}, &lock_volume_texture, 5},
    Service{{"d3d9.dll", "IDirect3DVolumeTexture9::UnlockBox"}, &unlock_volume_texture, 2},
    WIN32GUEST_D3D9_PENDING(IDirect3DVolumeTexture9, AddDirtyBox),
};

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3DSurface9>() {
  return kSurface9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DVolume9>() {
  return kVolume9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DVertexBuffer9>() {
  return kVertexBuffer9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DIndexBuffer9>() {
  return kIndexBuffer9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DBaseTexture9>() {
  return kBaseTexture9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DTexture9>() {
  return kTexture9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DCubeTexture9>() {
  return kCubeTexture9;
}

template <> std::span<const imports::Service> interface_slots<IDirect3DVolumeTexture9>() {
  return kVolumeTexture9;
}

} // namespace win32guest::d3d9
