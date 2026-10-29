#include "win32guest/services/guest_buffers.hpp"

#include "win32guest/text/code_page.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>
#include <vector>

namespace win32guest::services {

Copied copy_narrow(const memory::AddressSpace &memory, CharacterBuffer buffer, std::string_view text) {
  if (buffer.capacity == 0) {
    return {0, !text.empty()};
  }
  const auto length = static_cast<std::uint32_t>(std::min<std::size_t>(text.size(), buffer.capacity - 1));
  std::vector<std::uint8_t> bytes(text.begin(), text.begin() + length);
  bytes.push_back(0);
  if (!memory.write(buffer.address, bytes)) {
    throw std::runtime_error("output buffer is unmapped");
  }
  return {length, length < text.size()};
}

Copied copy_wide(const memory::AddressSpace &memory, CharacterBuffer buffer, std::u16string_view text) {
  if (buffer.capacity == 0) {
    return {0, !text.empty()};
  }
  const auto length = static_cast<std::uint32_t>(std::min<std::size_t>(text.size(), buffer.capacity - 1));
  std::vector<std::uint8_t> bytes;
  bytes.reserve((std::size_t{length} + 1) * 2);
  for (std::uint32_t i = 0; i <= length; ++i) {
    const char16_t unit = i < length ? text[i] : u'\0';
    bytes.push_back(static_cast<std::uint8_t>(unit));
    bytes.push_back(static_cast<std::uint8_t>(unit >> 8));
  }
  if (!memory.write(buffer.address, bytes)) {
    throw std::runtime_error("output buffer is unmapped");
  }
  return {length, length < text.size()};
}

std::u16string wide(std::string_view utf8) {
  if (auto units = text::to_utf16(utf8, text::kUtf8CodePage)) {
    return *units;
  }
  throw std::invalid_argument("host text is not UTF-8");
}

namespace {

template <class Text> Text converted(std::optional<Text> text, std::string_view what) {
  if (!text) {
    throw std::invalid_argument(std::string(what) + " cannot be converted");
  }
  return *std::move(text);
}

} // namespace

std::string ansi(std::string_view utf8) {
  return converted(text::from_utf16(wide(utf8), text::kAnsiCodePage), "host text for the ANSI code page");
}

std::string utf8_from_ansi(std::string_view ansi) {
  const auto units = converted(text::to_utf16(ansi, text::kAnsiCodePage), "guest ANSI text");
  return converted(text::from_utf16(units, text::kUtf8CodePage), "guest ANSI text");
}

std::string utf8_from_wide(std::u16string_view wide) {
  return converted(text::from_utf16(wide, text::kUtf8CodePage), "guest UTF-16 text");
}

std::uint32_t load32(const memory::AddressSpace &memory, std::uint32_t address) {
  if (auto value = memory.read32(address)) {
    return *value;
  }
  throw std::runtime_error(std::format("guest pointer {:#010x} is unmapped", address));
}

void store64(const memory::AddressSpace &memory, std::uint32_t address, std::uint64_t value) {
  if (!memory.write64(address, value)) {
    throw std::runtime_error(std::format("output pointer {:#010x} is unmapped", address));
  }
}

void store32(const memory::AddressSpace &memory, std::uint32_t address, std::uint32_t value) {
  if (!memory.write32(address, value)) {
    throw std::runtime_error(std::format("output pointer {:#010x} is unmapped", address));
  }
}

} // namespace win32guest::services
