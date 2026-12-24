#include "win32guest/d3d9/shader_code.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <map>
#include <utility>

namespace win32guest::d3d9 {
namespace {

constexpr std::uint32_t kPredicated = 1U << 28U;
constexpr std::uint32_t kRelative = 1U << 13U;
constexpr std::uint32_t kSaturated = 1U << 20U;
constexpr std::uint32_t kRegisterNumber = 0x7ff;

using Component = std::optional<float>;
using Value = std::array<Component, 4>;

// A register by its D3DSHADER_PARAM_REGISTER_TYPE and number.
using Register = std::pair<std::uint32_t, std::uint32_t>;
Register register_of(std::uint32_t parameter) {
  return {((parameter >> 28U) & 7U) | ((parameter >> 8U) & 0x18U), parameter & kRegisterNumber};
}

bool branches(const ShaderInstruction &instruction) {
  const std::uint32_t opcode = instruction.opcode();
  return (opcode >= D3DSIO_CALL && opcode <= D3DSIO_LABEL) || (opcode >= D3DSIO_REP && opcode <= D3DSIO_BREAKC) ||
         opcode == D3DSIO_BREAKP;
}

Component sum(const Component &a, const Component &b) {
  return a && b ? Component(*a + *b) : std::nullopt;
}
Component product(const Component &a, const Component &b) {
  return a && b ? Component(*a * *b) : std::nullopt;
}
Component dot(const Value &a, const Value &b, std::size_t components) {
  Component total = 0.0F;
  for (std::size_t i = 0; i < components; ++i) {
    total = sum(total, product(a.at(i), b.at(i)));
  }
  return total;
}

class Run {
public:
  Run(const ShaderVector &position, const std::function<std::optional<ShaderVector>(std::uint32_t)> &constant)
      : position_(position), constant_(constant) {}

  // False when what follows can no longer be told.
  bool step(const ShaderInstruction &instruction) {
    const std::span<const DWORD> parameters = instruction.parameters;
    if (branches(instruction) || (instruction.token & kPredicated) != 0) {
      return false;
    }
    if (parameters.empty()) {
      return true;
    }
    if (instruction.opcode() == D3DSIO_DCL) {
      declare(parameters);
      return true;
    }
    if (instruction.opcode() == D3DSIO_DEF) {
      Value value;
      for (std::size_t i = 0; i < value.size() && i + 1 < parameters.size(); ++i) {
        value.at(i) = std::bit_cast<float>(static_cast<std::uint32_t>(parameters[i + 1]));
      }
      registers_[register_of(parameters[0])] = value;
      return true;
    }
    if (instruction.opcode() == D3DSIO_DEFB || instruction.opcode() == D3DSIO_DEFI) {
      return true;
    }
    const std::uint32_t target = parameters[0];
    if ((target & kRelative) != 0) {
      return false;
    }
    const Value value = (target & kSaturated) != 0 ? Value{} : result(instruction);
    Value &written = registers_[register_of(target)];
    for (std::uint32_t i = 0; i < written.size(); ++i) {
      if ((target >> (16U + i) & 1U) != 0) {
        written.at(i) = value.at(i);
      }
    }
    return true;
  }
  [[nodiscard]] std::optional<ShaderVector> placed() const {
    const auto found = registers_.find(output_);
    if (found == registers_.end()) {
      return std::nullopt;
    }
    ShaderVector place{};
    for (std::size_t i = 0; i < place.size(); ++i) {
      const Component &component = found->second.at(i);
      if (!component) {
        return std::nullopt;
      }
      place.at(i) = *component;
    }
    return place;
  }

private:
  void declare(std::span<const DWORD> parameters) {
    constexpr std::uint32_t kUsage = 0xf001f; // with its index
    if (parameters.size() != 2 || (parameters[0] & kUsage) != D3DDECLUSAGE_POSITION) {
      return;
    }
    const Register declared = register_of(parameters[1]);
    if (declared.first == D3DSPR_INPUT) {
      std::ranges::copy(position_, registers_[declared].begin());
    } else if (declared.first == D3DSPR_OUTPUT) {
      output_ = declared;
    }
  }
  [[nodiscard]] Value source(std::uint32_t parameter) const {
    constexpr std::uint32_t kNegated = 1;
    const std::uint32_t modifier = (parameter >> 24U) & 0xfU;
    const Register from = register_of(parameter);
    if (modifier > kNegated || (parameter & kRelative) != 0) {
      return {};
    }
    Value whole;
    if (const auto found = registers_.find(from); found != registers_.end()) {
      whole = found->second;
    } else if (from.first == D3DSPR_CONST) {
      if (const std::optional<ShaderVector> value = constant_(from.second)) {
        std::ranges::copy(*value, whole.begin());
      }
    }
    Value picked;
    for (std::uint32_t i = 0; i < picked.size(); ++i) {
      const Component component = whole.at(parameter >> (16U + 2U * i) & 3U);
      picked.at(i) = modifier == kNegated ? product(component, -1.0F) : component;
    }
    return picked;
  }
  // Unknown in every component for an instruction it does not work out.
  [[nodiscard]] Value result(const ShaderInstruction &instruction) const {
    constexpr std::size_t kMostSources = 3;
    std::array<Value, kMostSources> from;
    const std::span<const DWORD> sources = instruction.parameters.subspan(1);
    // An address register takes a word of its own, after which the sources no longer stand in their places.
    if (sources.size() > from.size() || std::ranges::any_of(sources, [](std::uint32_t parameter) {
          return (parameter & kRelative) != 0;
        })) {
      return {};
    }
    std::ranges::transform(sources, from.begin(), [this](std::uint32_t parameter) {
      return source(parameter);
    });
    const auto &[a, b, c] = from;
    Value value;
    for (std::size_t i = 0; i < value.size(); ++i) {
      switch (instruction.opcode()) {
      case D3DSIO_MOV:
        value.at(i) = a.at(i);
        break;
      case D3DSIO_ADD:
        value.at(i) = sum(a.at(i), b.at(i));
        break;
      case D3DSIO_MUL:
        value.at(i) = product(a.at(i), b.at(i));
        break;
      case D3DSIO_MAD:
        value.at(i) = sum(product(a.at(i), b.at(i)), c.at(i));
        break;
      case D3DSIO_DP3:
        value.at(i) = dot(a, b, 3);
        break;
      case D3DSIO_DP4:
        value.at(i) = dot(a, b, 4);
        break;
      default:
        break;
      }
    }
    return value;
  }

  const ShaderVector &position_;
  const std::function<std::optional<ShaderVector>(std::uint32_t)> &constant_;
  std::map<Register, Value> registers_;
  Register output_{D3DSPR_RASTOUT, 0}; // version 2's position; version 3 declares its own
};

} // namespace

std::vector<ShaderInstruction> shader_instructions(std::span<const DWORD> code) {
  constexpr std::uint32_t kMajorVersion = 0xff00;
  std::vector<ShaderInstruction> all;
  if (code.empty() || (code[0] & kMajorVersion) < 0x200) {
    return all;
  }
  for (std::size_t at = 1; at < code.size();) {
    const ShaderInstruction instruction{.token = static_cast<std::uint32_t>(code[at]), .parameters = {}};
    if (instruction.opcode() == D3DSIO_END) {
      return all;
    }
    const bool comment = instruction.opcode() == D3DSIO_COMMENT;
    const std::size_t length = comment ? (instruction.token >> 16U) & 0x7fffU : (instruction.token >> 24U) & 0xfU;
    if (at + 1 + length > code.size()) {
      break;
    }
    if (!comment) {
      all.push_back({.token = instruction.token, .parameters = code.subspan(at + 1, length)});
    }
    at += 1 + length;
  }
  return {};
}

std::optional<ShaderVector> shaded_position(std::span<const ShaderInstruction> shader,
                                            const ShaderVector &position,
                                            const std::function<std::optional<ShaderVector>(std::uint32_t)> &constant) {
  Run run(position, constant);
  for (const ShaderInstruction &instruction : shader) {
    if (!run.step(instruction)) {
      return std::nullopt;
    }
  }
  return run.placed();
}

} // namespace win32guest::d3d9
