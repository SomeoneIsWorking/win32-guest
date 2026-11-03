#pragma once

#include "win32guest/memory/address_space.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace win32guest::dinput {

// The system mouse's objects in DirectInput's instance order: the X, Y and wheel axes, then the
// buttons in raw input's numbering.
inline constexpr std::uint32_t kMouseAxes = 3;
inline constexpr std::uint32_t kMouseButtons = 5;

enum class MouseAxis : std::uint8_t { X, Y, Wheel };

// Where a DIDATAFORMAT places each mouse object in the application's data; empty for an object the
// format leaves out.
struct MouseFormat {
  std::array<std::optional<std::uint32_t>, kMouseAxes> axes;
  std::array<std::optional<std::uint32_t>, kMouseButtons> buttons;
  bool absolute_axes = false; // DIDF_ABSAXIS; the mouse reports relative axes otherwise
  std::uint32_t data_size = 0;
};

// The guest DIDATAFORMAT at `address` matched against the mouse's objects as DirectInput matches
// them; empty when it is malformed or names an object the mouse lacks without DIDFT_OPTIONAL.
std::optional<MouseFormat> load_mouse_format(const memory::AddressSpace &memory, std::uint32_t address);

} // namespace win32guest::dinput
