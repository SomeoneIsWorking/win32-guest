#include "win32guest/d3d9/device_data.hpp"
#include "win32guest/d3d9/method_marshal.hpp"
#include "win32guest/d3d9/present.hpp"

#include <array>

namespace win32guest::d3d9 {
namespace {

using imports::Service;

constexpr std::array kDevice9{
    Service{{"d3d9.dll", "IDirect3DDevice9::QueryInterface"}, &query_interface<IDirect3DDevice9>, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, AddRef),
    Service{{"d3d9.dll", "IDirect3DDevice9::Release"}, &release<IDirect3DDevice9>, 1},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, TestCooperativeLevel),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetAvailableTextureMem),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, EvictManagedResources),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetDirect3D),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetDeviceCaps),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetDisplayMode),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetCreationParameters),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetCursorProperties),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetCursorPosition),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, ShowCursor),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateAdditionalSwapChain),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetSwapChain),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetNumberOfSwapChains),
    Service{{"d3d9.dll", "IDirect3DDevice9::Reset"}, &reset, 2},
    Service{{"d3d9.dll", "IDirect3DDevice9::Present"}, &present, 5},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetBackBuffer),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetRasterStatus),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetDialogBoxMode),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetGammaRamp),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetGammaRamp),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateTexture),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateVolumeTexture),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateCubeTexture),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateVertexBuffer),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateIndexBuffer),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateRenderTarget),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateDepthStencilSurface),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, UpdateSurface),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, UpdateTexture),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetRenderTargetData),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetFrontBufferData),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, StretchRect),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, ColorFill),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateOffscreenPlainSurface),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetRenderTarget),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetRenderTarget),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetDepthStencilSurface),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetDepthStencilSurface),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, BeginScene),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, EndScene),
    process::unlocked_service<&clear, 7>({"d3d9.dll", "IDirect3DDevice9::Clear"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetTransform),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetTransform),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, MultiplyTransform),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetViewport),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetViewport),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetMaterial),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetMaterial),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetLight),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetLight),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, LightEnable),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetLightEnable),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, SetClipPlane),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, GetClipPlane),
    process::unlocked_service<&set_render_state, 3>({"d3d9.dll", "IDirect3DDevice9::SetRenderState"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetRenderState),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateStateBlock),
    process::unlocked_service<&begin_state_block, 1>({"d3d9.dll", "IDirect3DDevice9::BeginStateBlock"}),
    Service{{"d3d9.dll", "IDirect3DDevice9::EndStateBlock"}, &end_state_block, 2},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetClipStatus),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetClipStatus),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetTexture),
    process::unlocked_service<&set_texture, 3>({"d3d9.dll", "IDirect3DDevice9::SetTexture"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetTextureStageState),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetTextureStageState),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetSamplerState),
    process::unlocked_service<&set_sampler_state, 4>({"d3d9.dll", "IDirect3DDevice9::SetSamplerState"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, ValidateDevice),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, SetPaletteEntries),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, GetPaletteEntries),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetCurrentTexturePalette),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetCurrentTexturePalette),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetScissorRect),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetScissorRect),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetSoftwareVertexProcessing),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetSoftwareVertexProcessing),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetNPatchMode),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, GetNPatchMode),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, DrawPrimitive),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, DrawIndexedPrimitive),
    process::unlocked_service<&draw_primitive_up, 5>({"d3d9.dll", "IDirect3DDevice9::DrawPrimitiveUP"}),
    process::unlocked_service<&draw_indexed_primitive_up, 9>({"d3d9.dll", "IDirect3DDevice9::DrawIndexedPrimitiveUP"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, ProcessVertices),
    Service{{"d3d9.dll", "IDirect3DDevice9::CreateVertexDeclaration"}, &create_vertex_declaration, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetVertexDeclaration),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetVertexDeclaration),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetFVF),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetFVF),
    Service{{"d3d9.dll", "IDirect3DDevice9::CreateVertexShader"}, &create_vertex_shader, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetVertexShader),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetVertexShader),
    process::unlocked_service<&set_vertex_shader_constant_f, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetVertexShaderConstantF"}),
    process::unlocked_service<&get_vertex_shader_constant_f, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetVertexShaderConstantF"}),
    process::unlocked_service<&set_vertex_shader_constant_i, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetVertexShaderConstantI"}),
    process::unlocked_service<&get_vertex_shader_constant_i, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetVertexShaderConstantI"}),
    process::unlocked_service<&set_vertex_shader_constant_b, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetVertexShaderConstantB"}),
    process::unlocked_service<&get_vertex_shader_constant_b, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetVertexShaderConstantB"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetStreamSource),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetStreamSource),
    process::unlocked_service<&set_stream_source_freq, 3>({"d3d9.dll", "IDirect3DDevice9::SetStreamSourceFreq"}),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetStreamSourceFreq),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetIndices),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetIndices),
    Service{{"d3d9.dll", "IDirect3DDevice9::CreatePixelShader"}, &create_pixel_shader, 3},
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, SetPixelShader),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, GetPixelShader),
    process::unlocked_service<&set_pixel_shader_constant_f, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetPixelShaderConstantF"}),
    process::unlocked_service<&get_pixel_shader_constant_f, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetPixelShaderConstantF"}),
    process::unlocked_service<&set_pixel_shader_constant_i, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetPixelShaderConstantI"}),
    process::unlocked_service<&get_pixel_shader_constant_i, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetPixelShaderConstantI"}),
    process::unlocked_service<&set_pixel_shader_constant_b, 4>(
        {"d3d9.dll", "IDirect3DDevice9::SetPixelShaderConstantB"}),
    process::unlocked_service<&get_pixel_shader_constant_b, 4>(
        {"d3d9.dll", "IDirect3DDevice9::GetPixelShaderConstantB"}),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, DrawRectPatch),
    WIN32GUEST_D3D9_PENDING(IDirect3DDevice9, DrawTriPatch),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, DeletePatch),
    WIN32GUEST_D3D9_SLOT(IDirect3DDevice9, CreateQuery),
};

} // namespace

template <> std::span<const imports::Service> interface_slots<IDirect3DDevice9>() {
  return kDevice9;
}

} // namespace win32guest::d3d9
