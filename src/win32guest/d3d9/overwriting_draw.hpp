#pragma once

#include <d3d9.h>

#include <cstdint>
#include <span>

namespace win32guest::d3d9 {

// An indexed triangle list as a draw from the guest's own memory has it.
struct DrawnTriangles {
  std::span<const std::uint8_t> vertices;
  std::uint32_t stride = 0;
  std::span<const std::uint8_t> indices; // 16 bits each
};

// Whether drawing `triangles` with the state `device` has now gives every pixel of its one render target a new colour
// that owes nothing to the old one. Only what can be told for certain is: two triangles that a vertex shader of
// plain arithmetic makes a rectangle over the whole target, a pixel shader that drops none, and no test, blend or mask
// between it and the target. The shader's constants are to be set already.
[[nodiscard]] bool overwrites_target(IDirect3DDevice9 &device, const DrawnTriangles &triangles);

} // namespace win32guest::d3d9
