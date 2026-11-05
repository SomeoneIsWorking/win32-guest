#include "win32guest/services/kernel32_version.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace win32guest::services {
namespace {

// Windows 7 SP1, as the PEB says.
constexpr std::uint32_t kMajor = 6;
constexpr std::uint32_t kMinor = 1;
constexpr std::uint32_t kBuild = 7601;
constexpr std::uint32_t kPlatformWin32Nt = 2;
constexpr std::uint32_t kServicePackMajor = 1;
constexpr std::uint32_t kServicePackMinor = 0;
constexpr std::uint32_t kSuiteSingleUser = 0x100;
constexpr std::uint32_t kProductWorkstation = 1;
constexpr std::string_view kServicePack = "Service Pack 1";
constexpr std::uint32_t kVersionInfoExA = 156;
constexpr std::uint32_t kVersionInfoExW = 284;
constexpr std::uint32_t kCsdOffset = 20;
constexpr std::uint32_t kCsdCharacters = 128;
constexpr std::uint32_t kErrorOldWinVersion = 1150;

// VER_* type bits, in the order of their three-bit conditions in the mask.
constexpr std::uint32_t kVerMinor = 0x01;
constexpr std::uint32_t kVerMajor = 0x02;
constexpr std::uint32_t kVerBuild = 0x04;
constexpr std::uint32_t kVerPlatform = 0x08;
constexpr std::uint32_t kVerServicePackMinor = 0x10;
constexpr std::uint32_t kVerServicePackMajor = 0x20;
constexpr std::uint32_t kVerSuite = 0x40;
constexpr std::uint32_t kVerProduct = 0x80;
constexpr std::uint32_t kConditionBits = 3;
constexpr std::uint32_t kConditionMask = 0x7;
constexpr std::array kTypeOrder{
    kVerMinor, kVerMajor, kVerBuild, kVerPlatform, kVerServicePackMinor, kVerServicePackMajor, kVerSuite, kVerProduct};

// VER_EQUAL and on.
constexpr std::uint32_t kEqual = 1;
constexpr std::uint32_t kGreater = 2;
constexpr std::uint32_t kGreaterEqual = 3;
constexpr std::uint32_t kLess = 4;
constexpr std::uint32_t kLessEqual = 5;
constexpr std::uint32_t kAnd = 6;
constexpr std::uint32_t kOr = 7;

void get_version(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret((kBuild << 16) | (kMinor << 8) | kMajor);
}

void fill_version(abi::GuestCall &call, bool wide_strings) {
  const std::uint32_t info = call.arg(0);
  const std::uint32_t size = load32(call.memory(), info);
  const std::array<std::uint32_t, 4> numbers{kMajor, kMinor, kBuild, kPlatformWin32Nt};
  for (std::size_t i = 0; i < numbers.size(); ++i) {
    store32(call.memory(), info + 4 + static_cast<std::uint32_t>(i) * 4, numbers[i]);
  }
  const std::uint32_t csd = info + kCsdOffset;
  if (wide_strings) {
    copy_wide(call.memory(), {csd, kCsdCharacters}, wide(kServicePack));
  } else {
    copy_narrow(call.memory(), {csd, kCsdCharacters}, kServicePack);
  }
  if (size >= (wide_strings ? kVersionInfoExW : kVersionInfoExA)) {
    const std::uint32_t after_csd = csd + kCsdCharacters * (wide_strings ? 2 : 1);
    store32(call.memory(), after_csd, (kServicePackMinor << 16) | kServicePackMajor);
    store32(call.memory(), after_csd + 4, (kProductWorkstation << 16) | kSuiteSingleUser);
  }
  call.ret(1);
}

void get_version_ex_a(abi::GuestCall &call, process::Process & /*process*/) {
  fill_version(call, false);
}

void get_version_ex_w(abi::GuestCall &call, process::Process & /*process*/) {
  fill_version(call, true);
}

// A system value against the one the guest asks about.
struct Check {
  std::uint32_t system;
  std::uint32_t wanted;
};

bool holds(Check check, std::uint32_t condition) {
  switch (condition) {
  case kEqual:
    return check.system == check.wanted;
  case kGreater:
    return check.system > check.wanted;
  case kGreaterEqual:
    return check.system >= check.wanted;
  case kLess:
    return check.system < check.wanted;
  case kLessEqual:
    return check.system <= check.wanted;
  case kAnd:
    return (check.system & check.wanted) == check.wanted;
  case kOr:
    return (check.system & check.wanted) != 0;
  default:
    throw std::runtime_error(std::format("version condition {} is not one", condition));
  }
}

// (mask, type, condition): the condition of the highest type bit given.
void ver_set_condition_mask(abi::GuestCall &call, process::Process & /*process*/) {
  std::uint64_t mask = (std::uint64_t{call.arg(1)} << 32) | call.arg(0);
  const std::uint32_t type = call.arg(2);
  const std::uint64_t condition = call.arg(3) & kConditionMask;
  for (std::size_t slot = kTypeOrder.size(); slot-- != 0;) {
    if (condition != 0 && (type & kTypeOrder.at(slot)) != 0) {
      mask |= condition << (slot * kConditionBits);
      break;
    }
  }
  call.ret64(mask);
}

// A VerifyVersionInfo call's arguments.
struct VersionRequest {
  std::uint32_t info;
  std::uint32_t after_csd;
  std::uint32_t type;
  std::uint64_t mask;

  [[nodiscard]] std::uint32_t condition(std::uint32_t bit) const {
    for (std::size_t slot = 0; slot < kTypeOrder.size(); ++slot) {
      if (kTypeOrder.at(slot) == bit) {
        return static_cast<std::uint32_t>(mask >> (slot * kConditionBits)) & kConditionMask;
      }
    }
    throw std::logic_error("a version check of no VER_ type");
  }
};

// Major, minor and service pack compare as one number, most significant first.
bool version_holds(const memory::AddressSpace &memory, const VersionRequest &request) {
  const std::uint32_t service_pack = load32(memory, request.after_csd);
  const std::array<std::pair<std::uint32_t, Check>, 4> chain{{
      {kVerMajor, {kMajor, load32(memory, request.info + 4)}},
      {kVerMinor, {kMinor, load32(memory, request.info + 8)}},
      {kVerServicePackMajor, {kServicePackMajor, service_pack & 0xffff}},
      {kVerServicePackMinor, {kServicePackMinor, service_pack >> 16}},
  }};
  std::optional<std::uint32_t> last;
  for (const auto &[bit, check] : chain) {
    if ((request.type & bit) == 0) {
      continue;
    }
    last = request.condition(bit);
    if (check.system != check.wanted) {
      return holds(check, *last);
    }
  }
  return !last || holds({0, 0}, *last);
}

// (OSVERSIONINFOEX, type, mask low, mask high)
void verify_version_info(abi::GuestCall &call, bool wide_strings) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t info = call.arg(0);
  const VersionRequest request{.info = info,
                               .after_csd = info + kCsdOffset + kCsdCharacters * (wide_strings ? 2 : 1),
                               .type = call.arg(1),
                               .mask = (std::uint64_t{call.arg(3)} << 32) | call.arg(2)};
  const std::uint32_t suite_and_product = load32(memory, request.after_csd + 4);
  const std::array<std::pair<std::uint32_t, Check>, 4> separate{{
      {kVerBuild, {kBuild, load32(memory, info + 12)}},
      {kVerPlatform, {kPlatformWin32Nt, load32(memory, info + 16)}},
      {kVerSuite, {kSuiteSingleUser, suite_and_product & 0xffff}},
      {kVerProduct, {kProductWorkstation, (suite_and_product >> 16) & 0xff}},
  }};
  bool all = version_holds(memory, request);
  for (const auto &[bit, check] : separate) {
    all = all && ((request.type & bit) == 0 || holds(check, request.condition(bit)));
  }
  if (!all) {
    call.set_last_error(kErrorOldWinVersion);
  }
  call.ret(all ? 1 : 0);
}

void verify_version_info_a(abi::GuestCall &call, process::Process & /*process*/) {
  verify_version_info(call, false);
}

void verify_version_info_w(abi::GuestCall &call, process::Process & /*process*/) {
  verify_version_info(call, true);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetVersion"}, get_version, 0},
    imports::Service{{"kernel32.dll", "GetVersionExA"}, get_version_ex_a, 1},
    imports::Service{{"kernel32.dll", "GetVersionExW"}, get_version_ex_w, 1},
    imports::Service{{"kernel32.dll", "VerSetConditionMask"}, ver_set_condition_mask, 4},
    imports::Service{{"kernel32.dll", "VerifyVersionInfoA"}, verify_version_info_a, 4},
    imports::Service{{"kernel32.dll", "VerifyVersionInfoW"}, verify_version_info_w, 4},
};

} // namespace

std::span<const imports::Service> kernel32_version() {
  return kServices;
}

} // namespace win32guest::services
