#include "win32guest/d3d9/overwriting_draw.hpp"

#include "win32guest/d3d9/shader_code.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <optional>
#include <vector>

namespace win32guest::d3d9 {
namespace {

// Lets go of an object the device handed out.
template <typename Object> class Held {
public:
  Held() = default;
  Held(const Held &) = delete;
  Held &operator=(const Held &) = delete;
  Held(Held &&) = delete;
  Held &operator=(Held &&) = delete;
  ~Held() {
    if (object_ != nullptr) {
      object_->Release();
    }
  }
  Object **out() {
    return &object_;
  }
  Object *operator->() const {
    return object_;
  }
  explicit operator bool() const {
    return object_ != nullptr;
  }

private:
  Object *object_ = nullptr;
};

bool state_is(IDirect3DDevice9 &device, D3DRENDERSTATETYPE state, DWORD wanted) {
  DWORD value = 0;
  return device.GetRenderState(state, &value) == D3D_OK && value == wanted;
}

// No test, blend or mask between the pixel shader and the target.
bool writes_all_it_draws(IDirect3DDevice9 &device) {
  constexpr DWORD kEveryChannel = 0xf;
  const auto test_passes = [&device](D3DRENDERSTATETYPE enabled, D3DRENDERSTATETYPE function) {
    return state_is(device, enabled, FALSE) || state_is(device, function, D3DCMP_ALWAYS);
  };
  return state_is(device, D3DRS_ALPHABLENDENABLE, FALSE) && state_is(device, D3DRS_COLORWRITEENABLE, kEveryChannel) &&
         test_passes(D3DRS_ZENABLE, D3DRS_ZFUNC) && test_passes(D3DRS_STENCILENABLE, D3DRS_STENCILFUNC) &&
         test_passes(D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC) && state_is(device, D3DRS_SCISSORTESTENABLE, FALSE) &&
         state_is(device, D3DRS_CULLMODE, D3DCULL_NONE) && state_is(device, D3DRS_FILLMODE, D3DFILL_SOLID) &&
         state_is(device, D3DRS_CLIPPLANEENABLE, 0) && state_is(device, D3DRS_MULTISAMPLEMASK, ~DWORD{0});
}

// The size of the only render target when the viewport is all of it.
std::optional<D3DVIEWPORT9> whole_target(IDirect3DDevice9 &device) {
  constexpr DWORD kTargets = 4;
  for (DWORD i = 1; i < kTargets; ++i) {
    Held<IDirect3DSurface9> other;
    if (device.GetRenderTarget(i, other.out()) == D3D_OK && other) {
      return std::nullopt;
    }
  }
  Held<IDirect3DSurface9> target;
  D3DSURFACE_DESC surface{D3DFMT_UNKNOWN, D3DRTYPE_SURFACE, 0, D3DPOOL_DEFAULT, D3DMULTISAMPLE_NONE, 0, 0, 0};
  D3DVIEWPORT9 viewport{};
  if (device.GetRenderTarget(0, target.out()) != D3D_OK || !target || target->GetDesc(&surface) != D3D_OK ||
      device.GetViewport(&viewport) != D3D_OK || viewport.X != 0 || viewport.Y != 0 ||
      viewport.Width != surface.Width || viewport.Height != surface.Height ||
      surface.MultiSampleType != D3DMULTISAMPLE_NONE) {
    return std::nullopt;
  }
  return viewport;
}

// Where the vertices keep their position, when it is three or four floats of the first stream.
struct PositionElement {
  std::size_t offset;
  bool has_w;
};
std::optional<PositionElement> position_element(IDirect3DDevice9 &device) {
  Held<IDirect3DVertexDeclaration9> declaration;
  std::array<D3DVERTEXELEMENT9, MAXD3DDECLLENGTH + 1> elements{};
  UINT count = 0;
  if (device.GetVertexDeclaration(declaration.out()) != D3D_OK || !declaration ||
      declaration->GetDeclaration(nullptr, &count) != D3D_OK || count > elements.size() ||
      declaration->GetDeclaration(elements.data(), &count) != D3D_OK) {
    return std::nullopt;
  }
  for (const D3DVERTEXELEMENT9 &element : std::span(elements).first(count)) {
    if (element.Usage == D3DDECLUSAGE_POSITION && element.UsageIndex == 0 && element.Stream == 0 &&
        (element.Type == D3DDECLTYPE_FLOAT3 || element.Type == D3DDECLTYPE_FLOAT4)) {
      return PositionElement{.offset = element.Offset, .has_w = element.Type == D3DDECLTYPE_FLOAT4};
    }
  }
  return std::nullopt;
}

// The code of a shader the device has set; empty when it has none.
template <typename Shader> std::vector<DWORD> code_of(const Held<Shader> &shader) {
  UINT bytes = 0;
  if (!shader || shader->GetFunction(nullptr, &bytes) != D3D_OK) {
    return {};
  }
  std::vector<DWORD> code(bytes / sizeof(DWORD));
  if (shader->GetFunction(code.data(), &bytes) != D3D_OK) {
    return {};
  }
  return code;
}

constexpr std::size_t kCorners = 4;
using Corners = std::array<ShaderVector, kCorners>;

// Where the four vertices of a rectangle's two triangles lie before the vertex shader.
std::optional<Corners> corners_of(const DrawnTriangles &triangles, const PositionElement &position) {
  constexpr std::array<std::uint16_t, 6> kRectangle{0, 1, 3, 0, 3, 2};
  const std::size_t bytes = (position.has_w ? 4 : 3) * sizeof(float);
  if (triangles.indices.size() != sizeof kRectangle ||
      std::memcmp(triangles.indices.data(), kRectangle.data(), sizeof kRectangle) != 0 ||
      triangles.vertices.size() < kCorners * triangles.stride || position.offset + bytes > triangles.stride) {
    return std::nullopt;
  }
  Corners corners{};
  for (std::size_t i = 0; i < kCorners; ++i) {
    corners.at(i)[3] = 1.0F;
    std::memcpy(corners.at(i).data(), triangles.vertices.subspan(i * triangles.stride + position.offset).data(), bytes);
  }
  return corners;
}

// Where the vertex shader puts them.
std::optional<Corners> shaded(IDirect3DDevice9 &device, const Corners &corners) {
  Held<IDirect3DVertexShader9> shader;
  if (device.GetVertexShader(shader.out()) != D3D_OK) {
    return std::nullopt;
  }
  const std::vector<DWORD> code = code_of(shader);
  const std::vector<ShaderInstruction> instructions = shader_instructions(code);
  const auto constant = [&device](std::uint32_t number) -> std::optional<ShaderVector> {
    ShaderVector value{};
    if (device.GetVertexShaderConstantF(number, value.data(), 1) != D3D_OK) {
      return std::nullopt;
    }
    return value;
  };
  Corners placed{};
  for (std::size_t i = 0; i < kCorners; ++i) {
    const std::optional<ShaderVector> place = shaded_position(instructions, corners.at(i), constant);
    if (!place) {
      return std::nullopt;
    }
    placed.at(i) = *place;
  }
  return placed;
}

// Whether they are an upright rectangle over the centre of every pixel. In Direct3D 9 the centre of pixel i of n lies
// at -1 + 2i / n, and a rectangle has the pixels on its left and top edges, not those on the others.
bool cover(const Corners &corners, const D3DVIEWPORT9 &viewport) {
  const bool flat = std::ranges::all_of(corners, [](const ShaderVector &corner) {
    return corner[3] == 1.0F && corner[2] >= 0.0F && corner[2] <= 1.0F;
  });
  const float left = corners[0][0];
  const float top = corners[0][1];
  const float right = corners[3][0];
  const float bottom = corners[3][1];
  const bool upright =
      corners[1][0] == right && corners[1][1] == top && corners[2][0] == left && corners[2][1] == bottom;
  const float last_column = 1.0F - 2.0F / static_cast<float>(viewport.Width);
  const float last_row = -1.0F + 2.0F / static_cast<float>(viewport.Height);
  return flat && upright && left <= -1.0F && top >= 1.0F && right > last_column && bottom < last_row;
}

bool drops_no_pixel(IDirect3DDevice9 &device) {
  Held<IDirect3DPixelShader9> shader;
  if (device.GetPixelShader(shader.out()) != D3D_OK) {
    return false;
  }
  const std::vector<DWORD> code = code_of(shader);
  const std::vector<ShaderInstruction> instructions = shader_instructions(code);
  return !instructions.empty() && std::ranges::none_of(instructions, [](const ShaderInstruction &instruction) {
    return instruction.opcode() == D3DSIO_TEXKILL;
  });
}

} // namespace

bool overwrites_target(IDirect3DDevice9 &device, const DrawnTriangles &triangles) {
  if (!writes_all_it_draws(device)) {
    return false;
  }
  const std::optional<D3DVIEWPORT9> viewport = whole_target(device);
  const std::optional<PositionElement> position = viewport ? position_element(device) : std::nullopt;
  const std::optional<Corners> corners = position ? corners_of(triangles, *position) : std::nullopt;
  const std::optional<Corners> placed = corners ? shaded(device, *corners) : std::nullopt;
  return placed && cover(*placed, *viewport) && drops_no_pixel(device);
}

} // namespace win32guest::d3d9
