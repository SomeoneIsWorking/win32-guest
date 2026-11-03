#include "win32guest/com/guid.hpp"

#include <format>

namespace win32guest::com {

std::optional<Guid> load_guid(const memory::AddressSpace &memory, std::uint32_t address) {
  Guid guid{};
  if (!memory.read(address, guid)) {
    return std::nullopt;
  }
  return guid;
}

std::string guid_text(const Guid &guid) {
  const auto word = [&](std::size_t at, std::size_t bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = bytes; i-- > 0;) {
      value = (value << 8) | guid.at(at + i);
    }
    return value;
  };
  std::string text = std::format("{{{:08X}-{:04X}-{:04X}-", word(0, 4), word(4, 2), word(6, 2));
  for (std::size_t i = 8; i < kGuidBytes; ++i) {
    text += std::format("{:02X}", guid.at(i));
    if (i == 9) {
      text += '-';
    }
  }
  text += '}';
  return text;
}

} // namespace win32guest::com
