#pragma once

#include <d3d9.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

// Reads shaders as Direct3D 9 stores them, from version 2 on, whose instructions tell their length.
namespace win32guest::d3d9 {

struct ShaderInstruction {
  std::uint32_t token;
  std::span<const DWORD> parameters; // within the shader's code
  [[nodiscard]] std::uint32_t opcode() const {
    return token & 0xffffU;
  }
};

// Every instruction in order without the comments; empty for a shader that cannot be read to its end.
[[nodiscard]] std::vector<ShaderInstruction> shader_instructions(std::span<const DWORD> code);

using ShaderVector = std::array<float, 4>;

// Where a vertex shader puts a vertex of `position`, worked out from its moves, sums and products; `constant` gives the
// device's float constants. Nothing when the place depends on anything else.
[[nodiscard]] std::optional<ShaderVector>
shaded_position(std::span<const ShaderInstruction> shader,
                const ShaderVector &position,
                const std::function<std::optional<ShaderVector>(std::uint32_t)> &constant);

} // namespace win32guest::d3d9
