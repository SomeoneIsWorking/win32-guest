#include "win32guest/services/kernel32_text.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/text/code_page.hpp"

#include <array>
#include <format>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorInsufficientBuffer = 122;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kErrorNoUnicodeTranslation = 1113;
constexpr std::uint32_t kAllCharacters = 0xffffffff; // a length of -1: up to and including the NUL
constexpr std::uint32_t kEnglishUs = 0x0409;
constexpr std::uint32_t kCtType1 = 1;
constexpr std::uint32_t kLcmapLowercase = 0x100;
constexpr std::uint32_t kLcmapUppercase = 0x200;
constexpr std::uint32_t kNormIgnoreCase = 1;
constexpr std::uint32_t kCstrLessThan = 1;
constexpr std::uint32_t kCstrEqual = 2;
constexpr std::uint32_t kCstrGreaterThan = 3;
// C1 character type bits.
constexpr std::uint16_t kC1Upper = 0x001;
constexpr std::uint16_t kC1Lower = 0x002;
constexpr std::uint16_t kC1Digit = 0x004;
constexpr std::uint16_t kC1Space = 0x008;
constexpr std::uint16_t kC1Punct = 0x010;
constexpr std::uint16_t kC1Cntrl = 0x020;
constexpr std::uint16_t kC1Blank = 0x040;
constexpr std::uint16_t kC1Xdigit = 0x080;
constexpr std::uint16_t kC1Alpha = 0x100;
constexpr std::uint16_t kC1Defined = 0x200;

std::vector<std::uint8_t> read_bytes(abi::GuestCall &call, memory::GuestRange source) {
  std::vector<std::uint8_t> bytes(source.size);
  if (!call.memory().read(source.address, bytes)) {
    throw std::runtime_error(std::format("source string at {:#010x} is unmapped", source.address));
  }
  return bytes;
}

std::string narrow_source(abi::GuestCall &call, std::uint32_t address, std::uint32_t length) {
  if (length == kAllCharacters) {
    auto text = call.memory().read_string(address);
    if (!text) {
      throw std::runtime_error(std::format("source string at {:#010x} is unterminated", address));
    }
    return *text + '\0';
  }
  const auto bytes = read_bytes(call, {address, length});
  return {bytes.begin(), bytes.end()};
}

std::u16string wide_source(abi::GuestCall &call, std::uint32_t address, std::uint32_t length) {
  if (length == kAllCharacters) {
    auto text = call.memory().read_wide_string(address);
    if (!text) {
      throw std::runtime_error(std::format("source string at {:#010x} is unterminated", address));
    }
    return *text + u'\0';
  }
  const auto bytes = read_bytes(call, {address, length * 2});
  std::u16string out;
  for (std::size_t i = 0; i + 1 < bytes.size(); i += 2) {
    out.push_back(static_cast<char16_t>(bytes[i] | (bytes[i + 1] << 8)));
  }
  return out;
}

void store_wide(abi::GuestCall &call, std::uint32_t address, std::u16string_view units) {
  std::vector<std::uint8_t> bytes;
  for (const char16_t unit : units) {
    bytes.push_back(static_cast<std::uint8_t>(unit));
    bytes.push_back(static_cast<std::uint8_t>(unit >> 8));
  }
  if (!call.memory().write(address, bytes)) {
    throw std::runtime_error(std::format("output buffer at {:#010x} is unmapped", address));
  }
}

void store_narrow(abi::GuestCall &call, std::uint32_t address, std::string_view text) {
  const std::vector<std::uint8_t> bytes(text.begin(), text.end());
  if (!call.memory().write(address, bytes)) {
    throw std::runtime_error(std::format("output buffer at {:#010x} is unmapped", address));
  }
}

void multi_byte_to_wide_char(abi::GuestCall &call, process::Process & /*process*/) {
  const auto units = text::to_utf16(narrow_source(call, call.arg(2), call.arg(3)), call.arg(0));
  if (!units) {
    call.set_last_error(text::supported(call.arg(0)) ? kErrorNoUnicodeTranslation : kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t capacity = call.arg(5);
  if (capacity != 0 && capacity < units->size()) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  if (capacity != 0) {
    store_wide(call, call.arg(4), *units);
  }
  call.ret(static_cast<std::uint32_t>(units->size()));
}

void wide_char_to_multi_byte(abi::GuestCall &call, process::Process & /*process*/) {
  const auto bytes = text::from_utf16(wide_source(call, call.arg(2), call.arg(3)), call.arg(0));
  if (!bytes) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t capacity = call.arg(5);
  if (capacity != 0 && capacity < bytes->size()) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  if (capacity != 0) {
    store_narrow(call, call.arg(4), *bytes);
  }
  if (call.arg(7) != 0) {
    store32(call.memory(), call.arg(7), 0);
  }
  call.ret(static_cast<std::uint32_t>(bytes->size()));
}

void get_acp(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(text::kAnsiCodePage);
}

void get_oemcp(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(text::kOemCodePage);
}

void is_valid_code_page(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(text::supported(call.arg(0)) && call.arg(0) > 1 ? 1 : 0);
}

void get_cp_info(abi::GuestCall &call, process::Process & /*process*/) {
  if (!text::supported(call.arg(0))) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  // CPINFO: MaxCharSize, DefaultChar[2], LeadByte[12]; single-byte pages have no lead bytes.
  std::vector<std::uint8_t> info(18, 0);
  info[0] = call.arg(0) == text::kUtf8CodePage ? 4 : 1;
  info[4] = '?';
  if (!call.memory().write(call.arg(1), info)) {
    throw std::runtime_error("CPINFO is unmapped");
  }
  call.ret(1);
}

std::uint16_t character_type(char16_t c) {
  if (c < 0x20 || (c >= 0x7f && c < 0xa0)) {
    std::uint16_t type = kC1Cntrl | kC1Defined;
    if (c >= 0x09 && c <= 0x0d) {
      type |= kC1Space;
    }
    if (c == 0x09) {
      type |= kC1Blank;
    }
    return type;
  }
  if (c == 0x20 || c == 0xa0) {
    return kC1Space | kC1Blank | kC1Defined;
  }
  if (c >= '0' && c <= '9') {
    return kC1Digit | kC1Xdigit | kC1Defined;
  }
  if ((c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7)) {
    return kC1Upper | kC1Alpha | kC1Defined | (c <= 'F' && c >= 'A' ? kC1Xdigit : 0);
  }
  if ((c >= 'a' && c <= 'z') || (c >= 0xdf && c <= 0xff && c != 0xf7) || c == 0xaa || c == 0xb5 || c == 0xba) {
    return kC1Lower | kC1Alpha | kC1Defined | (c <= 'f' && c >= 'a' ? kC1Xdigit : 0);
  }
  if (c < 0x100 || (c >= 0x2000 && c < 0x2070) || (c >= 0x20a0 && c < 0x20d0) || c == 0x2122) {
    return kC1Punct | kC1Defined;
  }
  return kC1Alpha | kC1Defined;
}

void get_string_type_w(abi::GuestCall &call, process::Process & /*process*/) {
  if (call.arg(0) != kCtType1) {
    throw std::runtime_error(std::format("GetStringTypeW info type {} is not implemented", call.arg(0)));
  }
  const std::u16string source = wide_source(call, call.arg(1), call.arg(2));
  std::vector<std::uint8_t> types;
  for (const char16_t c : source) {
    const std::uint16_t type = c == 0 && call.arg(2) == kAllCharacters ? 0 : character_type(c);
    types.push_back(static_cast<std::uint8_t>(type));
    types.push_back(static_cast<std::uint8_t>(type >> 8));
  }
  if (!call.memory().write(call.arg(3), types)) {
    throw std::runtime_error("character type buffer is unmapped");
  }
  call.ret(1);
}

char16_t to_lower(char16_t c) {
  if ((c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7)) {
    return static_cast<char16_t>(c + 0x20);
  }
  return c == 0x178 ? char16_t{0xff} : c;
}

char16_t to_upper(char16_t c) {
  if ((c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7)) {
    return static_cast<char16_t>(c - 0x20);
  }
  return c == 0xff ? char16_t{0x178} : c;
}

std::u16string map_case(std::u16string text, std::uint32_t flags) {
  if ((flags & ~(kLcmapLowercase | kLcmapUppercase)) != 0) {
    throw std::runtime_error(std::format("LCMapString flags {:#x} are not implemented", flags));
  }
  for (char16_t &c : text) {
    c = (flags & kLcmapLowercase) != 0 ? to_lower(c) : (flags & kLcmapUppercase) != 0 ? to_upper(c) : c;
  }
  return text;
}

void lc_map_string_w(abi::GuestCall &call, process::Process & /*process*/) {
  const std::u16string mapped = map_case(wide_source(call, call.arg(2), call.arg(3)), call.arg(1));
  const std::uint32_t capacity = call.arg(5);
  if (capacity != 0 && capacity < mapped.size()) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  if (capacity != 0) {
    store_wide(call, call.arg(4), mapped);
  }
  call.ret(static_cast<std::uint32_t>(mapped.size()));
}

void compare_string_w(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t flags = call.arg(1);
  if ((flags & ~kNormIgnoreCase) != 0) {
    throw std::runtime_error(std::format("CompareStringW flags {:#x} are not implemented", flags));
  }
  std::u16string left = wide_source(call, call.arg(2), call.arg(3));
  std::u16string right = wide_source(call, call.arg(4), call.arg(5));
  for (std::u16string *side : {&left, &right}) {
    if (!side->empty() && side->back() == u'\0') {
      side->pop_back();
    }
    if ((flags & kNormIgnoreCase) != 0) {
      *side = map_case(std::move(*side), kLcmapLowercase);
    }
  }
  const int order = left.compare(right);
  call.ret(order < 0 ? kCstrLessThan : order == 0 ? kCstrEqual : kCstrGreaterThan);
}

void default_locale(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(kEnglishUs);
}

void is_dbcs_lead_byte(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

// lstrlenA and lstrlenW: 0 for a null pointer, as on Windows.
void lstrlen_a(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0) == 0 ? 0 : static_cast<std::uint32_t>(call.string_arg(0).size()));
}

void lstrlen_w(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0) == 0 ? 0 : static_cast<std::uint32_t>(call.wide_string_arg(0).size()));
}

// MulDiv: number * numerator / denominator through 64 bits, rounded half away from zero; -1 when
// the denominator is 0 or the result does not fit.
void mul_div(abi::GuestCall &call, process::Process & /*process*/) {
  const auto number = static_cast<std::int64_t>(static_cast<std::int32_t>(call.arg(0)));
  const auto numerator = static_cast<std::int64_t>(static_cast<std::int32_t>(call.arg(1)));
  const auto denominator = static_cast<std::int64_t>(static_cast<std::int32_t>(call.arg(2)));
  if (denominator == 0) {
    call.ret(0xffffffff);
    return;
  }
  const std::int64_t product = number * numerator;
  const std::int64_t magnitude = product < 0 ? -product : product;
  const std::int64_t divisor = denominator < 0 ? -denominator : denominator;
  const std::int64_t quotient = (magnitude + divisor / 2) / divisor;
  const std::int64_t rounded = (product < 0) != (denominator < 0) ? -quotient : quotient;
  if (rounded > INT32_MAX || rounded < INT32_MIN) {
    call.ret(0xffffffff);
    return;
  }
  call.ret(static_cast<std::uint32_t>(static_cast<std::int32_t>(rounded)));
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "MultiByteToWideChar"}, multi_byte_to_wide_char, 6},
    imports::Service{{"kernel32.dll", "WideCharToMultiByte"}, wide_char_to_multi_byte, 8},
    imports::Service{{"kernel32.dll", "GetACP"}, get_acp, 0},
    imports::Service{{"kernel32.dll", "GetOEMCP"}, get_oemcp, 0},
    imports::Service{{"kernel32.dll", "IsValidCodePage"}, is_valid_code_page, 1},
    imports::Service{{"kernel32.dll", "GetCPInfo"}, get_cp_info, 2},
    imports::Service{{"kernel32.dll", "GetStringTypeW"}, get_string_type_w, 4},
    imports::Service{{"kernel32.dll", "LCMapStringW"}, lc_map_string_w, 6},
    imports::Service{{"kernel32.dll", "CompareStringW"}, compare_string_w, 6},
    imports::Service{{"kernel32.dll", "GetUserDefaultLCID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetSystemDefaultLCID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetUserDefaultLangID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetSystemDefaultLangID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetThreadLocale"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "IsDBCSLeadByte"}, is_dbcs_lead_byte, 1},
    imports::Service{{"kernel32.dll", "lstrlenA"}, lstrlen_a, 1},
    imports::Service{{"kernel32.dll", "lstrlenW"}, lstrlen_w, 1},
    imports::Service{{"kernel32.dll", "MulDiv"}, mul_div, 3},
};

} // namespace

std::span<const imports::Service> kernel32_text() {
  return kServices;
}

} // namespace win32guest::services
