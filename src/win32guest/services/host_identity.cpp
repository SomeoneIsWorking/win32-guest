#include "win32guest/services/host_identity.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <pwd.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::size_t kNetBiosNameUnits = 15;
constexpr std::size_t kHostNameBytes = 256;

// The first label, upper case and cut to a NetBIOS name.
std::optional<std::string> computer_name() {
  std::array<char, kHostNameBytes> name{};
  if (::gethostname(name.data(), name.size() - 1) != 0) {
    return std::nullopt;
  }
  std::string text(name.data());
  text.resize(std::min({text.find('.'), text.size(), kNetBiosNameUnits}));
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  return text;
}

// Whether the text fits the caller's buffer, whose size in characters is at argument 1; a short
// buffer gets the size needed.
bool store_name(abi::GuestCall &call, const std::u16string &text) {
  const memory::AddressSpace &memory = call.memory();
  const auto needed = static_cast<std::uint32_t>(text.size()) + 1;
  const std::uint32_t capacity = load32(memory, call.arg(1));
  if (capacity < needed) {
    store32(memory, call.arg(1), needed);
    return false;
  }
  copy_wide(memory, {.address = call.arg(0), .capacity = capacity}, text);
  return true;
}

// (buffer, size in out): the out size leaves out the terminator.
void get_computer_name_w(abi::GuestCall &call, Process & /*process*/) {
  const std::optional<std::string> name = computer_name();
  if (!name) {
    call.set_last_error(kErrorGenFailure);
    call.ret(0);
    return;
  }
  const std::u16string text = wide(*name);
  if (!store_name(call, text)) {
    call.set_last_error(kErrorBufferOverflow);
    call.ret(0);
    return;
  }
  store32(call.memory(), call.arg(1), static_cast<std::uint32_t>(text.size()));
  call.ret(1);
}

// (buffer, size in out): the out size counts the terminator.
void get_user_name_w(abi::GuestCall &call, Process & /*process*/) {
  const passwd *const user = ::getpwuid(::getuid());
  if (user == nullptr) {
    call.set_last_error(kErrorNoSuchUser);
    call.ret(0);
    return;
  }
  const std::u16string text = wide(user->pw_name);
  if (!store_name(call, text)) {
    call.set_last_error(kErrorInsufficientBuffer);
    call.ret(0);
    return;
  }
  store32(call.memory(), call.arg(1), static_cast<std::uint32_t>(text.size()) + 1);
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetComputerNameW"}, get_computer_name_w, 2},
    imports::Service{{"advapi32.dll", "GetUserNameW"}, get_user_name_w, 2},
};

} // namespace

std::span<const imports::Service> host_identity() {
  return kServices;
}

} // namespace win32guest::services
