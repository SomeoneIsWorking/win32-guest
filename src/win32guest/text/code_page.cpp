#include "win32guest/text/code_page.hpp"

#include <array>

namespace win32guest::text {
namespace {

constexpr std::uint32_t kCpAcp = 0;
constexpr std::uint32_t kCpOemCp = 1;

// Windows-1252 0x80..0x9f; zero marks the five bytes it leaves undefined.
constexpr std::array<char16_t, 32> kCp1252High{0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
                                               0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017d, 0,
                                               0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
                                               0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};

std::uint32_t resolve(std::uint32_t code_page) {
  if (code_page == kCpAcp) {
    return kAnsiCodePage;
  }
  return code_page == kCpOemCp ? kOemCodePage : code_page;
}

char16_t from_1252(unsigned char byte) {
  if (byte >= 0x80 && byte < 0xa0 && kCp1252High[byte - 0x80] != 0) {
    return kCp1252High[byte - 0x80];
  }
  return byte;
}

char to_1252(char32_t code) {
  if (code < 0x80 || (code >= 0xa0 && code < 0x100)) {
    return static_cast<char>(code);
  }
  for (std::size_t i = 0; i < kCp1252High.size(); ++i) {
    if (kCp1252High[i] != 0 && static_cast<char32_t>(kCp1252High[i]) == code) {
      return static_cast<char>(0x80 + i);
    }
  }
  return '?';
}

std::optional<std::u16string> utf8_to_utf16(std::string_view bytes) {
  std::u16string out;
  for (std::size_t i = 0; i < bytes.size();) {
    const auto lead = static_cast<unsigned char>(bytes[i]);
    const std::size_t length = lead < 0x80           ? 1
                               : (lead >> 5) == 0x6  ? 2
                               : (lead >> 4) == 0xe  ? 3
                               : (lead >> 3) == 0x1e ? 4
                                                     : 0;
    if (length == 0 || i + length > bytes.size()) {
      return std::nullopt;
    }
    char32_t code = length == 1 ? lead : lead & (0x7f >> length);
    for (std::size_t k = 1; k < length; ++k) {
      const auto next = static_cast<unsigned char>(bytes[i + k]);
      if ((next & 0xc0) != 0x80) {
        return std::nullopt;
      }
      code = (code << 6) | (next & 0x3f);
    }
    if (code >= 0x10000) {
      code -= 0x10000;
      out.push_back(static_cast<char16_t>(0xd800 + (code >> 10)));
      out.push_back(static_cast<char16_t>(0xdc00 + (code & 0x3ff)));
    } else {
      out.push_back(static_cast<char16_t>(code));
    }
    i += length;
  }
  return out;
}

void append_utf8(std::string &out, char32_t code) {
  if (code < 0x80) {
    out.push_back(static_cast<char>(code));
  } else if (code < 0x800) {
    out.push_back(static_cast<char>(0xc0 | (code >> 6)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
  } else if (code < 0x10000) {
    out.push_back(static_cast<char>(0xe0 | (code >> 12)));
    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
  } else {
    out.push_back(static_cast<char>(0xf0 | (code >> 18)));
    out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3f)));
  }
}

} // namespace

bool supported(std::uint32_t code_page) {
  const std::uint32_t resolved = resolve(code_page);
  return resolved == kAnsiCodePage || resolved == kOemCodePage || resolved == kUtf8CodePage;
}

std::optional<std::u16string> to_utf16(std::string_view bytes, std::uint32_t code_page) {
  const std::uint32_t resolved = resolve(code_page);
  if (resolved == kUtf8CodePage) {
    return utf8_to_utf16(bytes);
  }
  if (!supported(resolved)) {
    return std::nullopt;
  }
  // Code page 437's upper half is read as 1252: only paths and log text cross it, all ASCII.
  std::u16string out;
  out.reserve(bytes.size());
  for (const char byte : bytes) {
    out.push_back(from_1252(static_cast<unsigned char>(byte)));
  }
  return out;
}

std::optional<std::string> from_utf16(std::u16string_view units, std::uint32_t code_page) {
  const std::uint32_t resolved = resolve(code_page);
  if (!supported(resolved)) {
    return std::nullopt;
  }
  std::string out;
  for (std::size_t i = 0; i < units.size(); ++i) {
    char32_t code = units[i];
    if (code >= 0xd800 && code < 0xdc00 && i + 1 < units.size() && units[i + 1] >= 0xdc00 && units[i + 1] < 0xe000) {
      code = 0x10000 + ((code - 0xd800) << 10) + (units[i + 1] - 0xdc00);
      ++i;
    }
    if (resolved == kUtf8CodePage) {
      append_utf8(out, code);
    } else {
      out.push_back(to_1252(code));
    }
  }
  return out;
}

} // namespace win32guest::text
