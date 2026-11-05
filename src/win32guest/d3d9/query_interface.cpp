#include "win32guest/d3d9/method_marshal.hpp"

#include <array>
#include <utility>

namespace win32guest::d3d9 {
namespace {

template <typename I> std::pair<GUID, std::span<const imports::Service>> entry() {
  return {__uuidof(I), interface_slots<I>()};
}

} // namespace

std::optional<std::span<const imports::Service>> slots_for(const GUID &iid) {
  const std::array tables{
      entry<IDirect3D9>(),
      entry<IDirect3DDevice9>(),
      entry<IDirect3DSwapChain9>(),
      entry<IDirect3DSurface9>(),
      entry<IDirect3DVolume9>(),
      entry<IDirect3DVertexBuffer9>(),
      entry<IDirect3DIndexBuffer9>(),
      entry<IDirect3DBaseTexture9>(),
      entry<IDirect3DTexture9>(),
      entry<IDirect3DCubeTexture9>(),
      entry<IDirect3DVolumeTexture9>(),
      entry<IDirect3DVertexDeclaration9>(),
      entry<IDirect3DVertexShader9>(),
      entry<IDirect3DPixelShader9>(),
      entry<IDirect3DStateBlock9>(),
      entry<IDirect3DQuery9>(),
  };
  for (const auto &[guid, slots] : tables) {
    if (guid == iid) {
      return slots;
    }
  }
  return std::nullopt;
}

} // namespace win32guest::d3d9
