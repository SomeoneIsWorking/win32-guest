#pragma once

#include "win32guest/memory/address_space.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace win32guest::services {

// What a Win32 call that fills a caller's character buffer reports.
struct Copied {
  std::uint32_t length; // characters stored, excluding the terminator
  bool truncated;
};

// A caller's buffer of `capacity` characters.
struct CharacterBuffer {
  std::uint32_t address;
  std::uint32_t capacity;
};

// Store `text` with a terminator into `buffer`, truncating to fit. Throws std::runtime_error when the
// buffer is unmapped.
Copied copy_narrow(const memory::AddressSpace &memory, CharacterBuffer buffer, std::string_view text);
Copied copy_wide(const memory::AddressSpace &memory, CharacterBuffer buffer, std::u16string_view text);

// Host UTF-8 text in the guest's ANSI code page, and as UTF-16.
std::string ansi(std::string_view utf8);
std::u16string wide(std::string_view utf8);
// Guest ANSI or UTF-16 text as host UTF-8.
std::string utf8_from_ansi(std::string_view ansi);
std::string utf8_from_wide(std::u16string_view wide);

// Guest scalars a service must have; throw std::runtime_error when the address is unmapped.
std::uint32_t load32(const memory::AddressSpace &memory, std::uint32_t address);
void store32(const memory::AddressSpace &memory, std::uint32_t address, std::uint32_t value);
void store64(const memory::AddressSpace &memory, std::uint32_t address, std::uint64_t value);

} // namespace win32guest::services
