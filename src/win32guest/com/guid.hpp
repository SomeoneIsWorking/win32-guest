#pragma once

#include "win32guest/memory/address_space.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace win32guest::com {

inline constexpr std::size_t kGuidBytes = 16;

// A GUID in its memory layout: Data1, Data2 and Data3 little-endian, then Data4's eight bytes.
using Guid = std::array<std::uint8_t, kGuidBytes>;

// The GUID written "XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX".
consteval Guid guid(std::string_view text) {
  constexpr std::size_t kTextLength = 36;
  if (text.size() != kTextLength) {
    throw std::invalid_argument("a GUID is 36 characters");
  }
  const auto nibble = [](char c) -> std::uint8_t {
    if (c >= '0' && c <= '9') {
      return static_cast<std::uint8_t>(c - '0');
    }
    if (c >= 'A' && c <= 'F') {
      return static_cast<std::uint8_t>(c - 'A' + 10);
    }
    if (c >= 'a' && c <= 'f') {
      return static_cast<std::uint8_t>(c - 'a' + 10);
    }
    throw std::invalid_argument("a GUID digit is hexadecimal");
  };
  std::array<std::uint8_t, kGuidBytes> big_endian{};
  std::size_t digits = 0;
  for (const char c : text) {
    if (c == '-') {
      continue;
    }
    big_endian.at(digits / 2) = static_cast<std::uint8_t>((big_endian.at(digits / 2) << 4) | nibble(c));
    ++digits;
  }
  Guid value{};
  constexpr std::array<std::size_t, 8> kSwapped{3, 2, 1, 0, 5, 4, 7, 6};
  for (std::size_t i = 0; i < kGuidBytes; ++i) {
    value.at(i) = big_endian.at(i < kSwapped.size() ? kSwapped.at(i) : i);
  }
  return value;
}

// The GUID at `address`; empty when it is unmapped.
std::optional<Guid> load_guid(const memory::AddressSpace &memory, std::uint32_t address);
// "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}", the registry form.
std::string guid_text(const Guid &guid);

} // namespace win32guest::com
