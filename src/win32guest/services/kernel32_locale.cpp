#include "win32guest/services/kernel32_locale.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <stdexcept>
#include <string_view>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kEnglishUs = 0x0409;
constexpr std::uint32_t kLocaleUserDefault = 0x0400;
constexpr std::uint32_t kLocaleSystemDefault = 0x0800;
constexpr std::uint32_t kLocaleInvariant = 0x007f;
constexpr std::uint32_t kNoUserOverride = 0x80000000;
constexpr std::uint32_t kReturnNumber = 0x20000000;

struct LocaleValue {
  std::uint32_t type;
  std::string_view text;
};

// LCTYPEs of en-US.
constexpr std::array kValues{
    LocaleValue{0x000b, "437"},                // IDEFAULTCODEPAGE
    LocaleValue{0x000e, "."},                  // SDECIMAL
    LocaleValue{0x000f, ","},                  // STHOUSAND
    LocaleValue{0x0010, "3;0"},                // SGROUPING
    LocaleValue{0x0014, "$"},                  // SCURRENCY
    LocaleValue{0x0015, "USD"},                // SINTLSYMBOL
    LocaleValue{0x0016, "."},                  // SMONDECIMALSEP
    LocaleValue{0x0017, ","},                  // SMONTHOUSANDSEP
    LocaleValue{0x0018, "3;0"},                // SMONGROUPING
    LocaleValue{0x0019, "2"},                  // ICURRDIGITS
    LocaleValue{0x001a, "2"},                  // IINTLCURRDIGITS
    LocaleValue{0x001b, "0"},                  // ICURRENCY
    LocaleValue{0x001c, "0"},                  // INEGCURR
    LocaleValue{0x001d, "/"},                  // SDATE
    LocaleValue{0x001e, ":"},                  // STIME
    LocaleValue{0x001f, "M/d/yyyy"},           // SSHORTDATE
    LocaleValue{0x0020, "dddd, MMMM d, yyyy"}, // SLONGDATE
    LocaleValue{0x0021, "0"},                  // IDATE, month day year
    LocaleValue{0x0022, "0"},                  // ILDATE
    LocaleValue{0x0023, "0"},                  // ITIME, twelve hours
    LocaleValue{0x0028, "AM"},                 // S1159
    LocaleValue{0x0029, "PM"},                 // S2359
    LocaleValue{0x002a, "Monday"},             // SDAYNAME1
    LocaleValue{0x002b, "Tuesday"},
    LocaleValue{0x002c, "Wednesday"},
    LocaleValue{0x002d, "Thursday"},
    LocaleValue{0x002e, "Friday"},
    LocaleValue{0x002f, "Saturday"},
    LocaleValue{0x0030, "Sunday"},
    LocaleValue{0x0031, "Mon"}, // SABBREVDAYNAME1
    LocaleValue{0x0032, "Tue"},
    LocaleValue{0x0033, "Wed"},
    LocaleValue{0x0034, "Thu"},
    LocaleValue{0x0035, "Fri"},
    LocaleValue{0x0036, "Sat"},
    LocaleValue{0x0037, "Sun"},
    LocaleValue{0x0038, "January"}, // SMONTHNAME1
    LocaleValue{0x0039, "February"},
    LocaleValue{0x003a, "March"},
    LocaleValue{0x003b, "April"},
    LocaleValue{0x003c, "May"},
    LocaleValue{0x003d, "June"},
    LocaleValue{0x003e, "July"},
    LocaleValue{0x003f, "August"},
    LocaleValue{0x0040, "September"},
    LocaleValue{0x0041, "October"},
    LocaleValue{0x0042, "November"},
    LocaleValue{0x0043, "December"},
    LocaleValue{0x0044, "Jan"}, // SABBREVMONTHNAME1
    LocaleValue{0x0045, "Feb"},
    LocaleValue{0x0046, "Mar"},
    LocaleValue{0x0047, "Apr"},
    LocaleValue{0x0048, "May"},
    LocaleValue{0x0049, "Jun"},
    LocaleValue{0x004a, "Jul"},
    LocaleValue{0x004b, "Aug"},
    LocaleValue{0x004c, "Sep"},
    LocaleValue{0x004d, "Oct"},
    LocaleValue{0x004e, "Nov"},
    LocaleValue{0x004f, "Dec"},
    LocaleValue{0x0050, ""},              // SPOSITIVESIGN
    LocaleValue{0x0051, "-"},             // SNEGATIVESIGN
    LocaleValue{0x0052, "3"},             // IPOSSIGNPOSN
    LocaleValue{0x0053, "0"},             // INEGSIGNPOSN
    LocaleValue{0x0054, "1"},             // IPOSSYMPRECEDES
    LocaleValue{0x0055, "0"},             // IPOSSEPBYSPACE
    LocaleValue{0x0056, "1"},             // INEGSYMPRECEDES
    LocaleValue{0x0057, "0"},             // INEGSEPBYSPACE
    LocaleValue{0x0059, "en"},            // SISO639LANGNAME
    LocaleValue{0x005a, "US"},            // SISO3166CTRYNAME
    LocaleValue{0x1001, "English"},       // SENGLANGUAGE
    LocaleValue{0x1002, "United States"}, // SENGCOUNTRY
    LocaleValue{0x1003, "h:mm:ss tt"},    // STIMEFORMAT
    LocaleValue{0x1004, "1252"},          // IDEFAULTANSICODEPAGE
    LocaleValue{0x100e, ""},              // SMONTHNAME13
    LocaleValue{0x100f, ""},              // SABBREVMONTHNAME13
};

[[nodiscard]] bool serves(std::uint32_t lcid) {
  return lcid == 0 || lcid == kEnglishUs || lcid == kLocaleUserDefault || lcid == kLocaleSystemDefault ||
         lcid == kLocaleInvariant;
}

std::string_view value_of(std::uint32_t type) {
  const auto found = std::ranges::find(kValues, type, &LocaleValue::type);
  if (found == kValues.end()) {
    throw std::runtime_error(std::format("GetLocaleInfo type {:#x} is not modelled", type));
  }
  return found->text;
}

// LOCALE_RETURN_NUMBER: the value as one DWORD, in the buffer's first characters.
void answer_number(abi::GuestCall &call, std::string_view text, std::uint32_t units_per_dword) {
  std::uint32_t number = 0;
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
  if (parsed.ec != std::errc{}) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  if (call.arg(3) == 0) {
    call.ret(units_per_dword);
    return;
  }
  if (call.arg(3) < units_per_dword) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  store32(call.memory(), call.arg(2), number);
  call.ret(units_per_dword);
}

// (locale, type, buffer, characters): the characters stored or needed, the terminator counted.
template <class Copy> void get_locale_info(abi::GuestCall &call, std::uint32_t units_per_dword, Copy copy) {
  if (!serves(call.arg(0))) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t flags = call.arg(1);
  const std::string_view text = value_of(flags & ~(kNoUserOverride | kReturnNumber));
  if ((flags & kReturnNumber) != 0) {
    answer_number(call, text, units_per_dword);
    return;
  }
  const auto needed = static_cast<std::uint32_t>(text.size()) + 1;
  if (call.arg(3) == 0) {
    call.ret(needed);
    return;
  }
  if (call.arg(3) < needed) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  copy(CharacterBuffer{.address = call.arg(2), .capacity = call.arg(3)}, text);
  call.ret(needed);
}

void get_locale_info_a(abi::GuestCall &call, process::Process & /*process*/) {
  const memory::AddressSpace &memory = call.memory();
  get_locale_info(call, 4, [&](CharacterBuffer buffer, std::string_view text) {
    copy_narrow(memory, buffer, text);
  });
}

void get_locale_info_w(abi::GuestCall &call, process::Process & /*process*/) {
  const memory::AddressSpace &memory = call.memory();
  get_locale_info(call, 2, [&](CharacterBuffer buffer, std::string_view text) {
    copy_wide(memory, buffer, wide(text));
  });
}

void default_locale(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(kEnglishUs);
}

// (locale, flags)
void is_valid_locale(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0) == kEnglishUs ? 1 : 0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetLocaleInfoA"}, get_locale_info_a, 4},
    imports::Service{{"kernel32.dll", "GetLocaleInfoW"}, get_locale_info_w, 4},
    imports::Service{{"kernel32.dll", "IsValidLocale"}, is_valid_locale, 2},
    imports::Service{{"kernel32.dll", "GetUserDefaultLCID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetSystemDefaultLCID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetUserDefaultLangID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetSystemDefaultLangID"}, default_locale, 0},
    imports::Service{{"kernel32.dll", "GetThreadLocale"}, default_locale, 0},
};

} // namespace

std::span<const imports::Service> kernel32_locale() {
  return kServices;
}

} // namespace win32guest::services
