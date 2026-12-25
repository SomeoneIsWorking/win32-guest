#include "win32guest/services/user32_message_box.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kButtonsMask = 0xf;
constexpr std::uint32_t kDefaultMask = 0xf00;
constexpr unsigned kDefaultShift = 8;

// The answers MessageBox returns.
constexpr user::MessageButton kOk{.answer = 1, .label = "OK"};
constexpr user::MessageButton kCancel{.answer = 2, .label = "Cancel"};
constexpr user::MessageButton kAbort{.answer = 3, .label = "Abort"};
constexpr user::MessageButton kRetry{.answer = 4, .label = "Retry"};
constexpr user::MessageButton kIgnore{.answer = 5, .label = "Ignore"};
constexpr user::MessageButton kYes{.answer = 6, .label = "Yes"};
constexpr user::MessageButton kNo{.answer = 7, .label = "No"};

// MB_OK, MB_OKCANCEL, MB_ABORTRETRYIGNORE, MB_YESNOCANCEL, MB_YESNO and MB_RETRYCANCEL.
std::vector<user::MessageButton> buttons_of(std::uint32_t type) {
  switch (type & kButtonsMask) {
  case 0:
    return {kOk};
  case 1:
    return {kOk, kCancel};
  case 2:
    return {kAbort, kRetry, kIgnore};
  case 3:
    return {kYes, kNo, kCancel};
  case 4:
    return {kYes, kNo};
  case 5:
    return {kRetry, kCancel};
  default:
    throw std::runtime_error(std::format("MessageBoxW of type {:#x} is not modelled", type));
  }
}

std::string text_at(const memory::AddressSpace &memory, std::uint32_t address, std::string_view without) {
  if (address == 0) {
    return std::string(without);
  }
  const auto text = memory.read_wide_string(address);
  if (!text) {
    throw std::runtime_error("a message box's text is unmapped");
  }
  return utf8_from_wide(*text);
}

// (owner, text, caption, type)
void message_box_w(abi::GuestCall &call, process::Process &process) {
  const std::string text = text_at(call.memory(), call.arg(1), "");
  const std::string caption = text_at(call.memory(), call.arg(2), "Error");
  const std::vector<user::MessageButton> buttons = buttons_of(call.arg(3));
  const std::size_t preferred =
      std::min<std::size_t>((call.arg(3) & kDefaultMask) >> kDefaultShift, buttons.size() - 1);
  lucent::warn("windows", "message box \"{}\": {}", caption, text);
  std::uint32_t answer = 0;
  {
    const process::GuestLock::Released released(process.guest_lock());
    answer = process.host_windows().ask(caption, text, buttons, preferred);
  }
  call.ret(answer);
}

constexpr std::array kServices{
    imports::Service{{"user32.dll", "MessageBoxW"}, message_box_w, 4},
};

} // namespace

std::span<const imports::Service> user32_message_box() {
  return kServices;
}

} // namespace win32guest::services
