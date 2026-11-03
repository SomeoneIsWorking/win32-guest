#include "win32guest/services/shell32_command_line.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorNotEnoughMemory = 8;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kPointerBytes = 4;

bool blank(char16_t c) {
  return c == u' ' || c == u'\t';
}

std::size_t skip_blanks(std::u16string_view line, std::size_t at) {
  while (at < line.size() && blank(line[at])) {
    ++at;
  }
  return at;
}

// argv[0]: no escapes, as a path cannot hold a quote.
std::size_t program_name(std::u16string_view line, std::u16string &out) {
  if (!line.empty() && line[0] == u'"') {
    const std::size_t close = line.find(u'"', 1);
    const std::size_t end = close == std::u16string_view::npos ? line.size() : close;
    out = line.substr(1, end - 1);
    return end == line.size() ? end : end + 1;
  }
  std::size_t end = 0;
  while (end < line.size() && !blank(line[end])) {
    ++end;
  }
  out = line.substr(0, end);
  return end;
}

void store(abi::GuestCall &call, std::uint32_t address, std::uint32_t value) {
  if (!call.memory().write32(address, value)) {
    throw std::runtime_error("CommandLineToArgvW result block is unmapped");
  }
}

// CommandLineToArgvW's split: argv[0] up to the first blank or between the first pair of quotes,
// literally; later arguments by the backslash and quote rules of the Microsoft C runtime.
std::vector<std::u16string> split_command_line(std::u16string_view line) {
  std::vector<std::u16string> argv(1);
  std::size_t at = skip_blanks(line, program_name(line, argv[0]));

  while (at < line.size()) {
    std::u16string argument;
    bool quoted = false;
    while (at < line.size() && (quoted || !blank(line[at]))) {
      std::size_t slashes = 0;
      while (at < line.size() && line[at] == u'\\') {
        ++slashes;
        ++at;
      }
      if (at < line.size() && line[at] == u'"') {
        argument.append(slashes / 2, u'\\');
        if (slashes % 2 == 1) {
          argument.push_back(u'"');
          ++at;
          continue;
        }
        ++at;
        if (quoted && at < line.size() && line[at] == u'"') {
          // A doubled quote inside quotes is one literal quote, and the quotes stay open.
          argument.push_back(u'"');
          ++at;
          continue;
        }
        quoted = !quoted;
        continue;
      }
      argument.append(slashes, u'\\');
      if (slashes == 0) {
        argument.push_back(line[at]);
        ++at;
      }
    }
    argv.push_back(std::move(argument));
    at = skip_blanks(line, at);
  }
  return argv;
}

// One LocalAlloc block: the argv pointers, a NULL, then the strings; the caller frees it with
// LocalFree.
void command_line_to_argv_w(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t count_out = call.arg(1);
  if (count_out == 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::u16string line = call.arg(0) == 0 ? std::u16string() : call.wide_string_arg(0);
  const std::vector<std::u16string> argv =
      line.empty() ? std::vector{wide(process.executable_path())} : split_command_line(line);

  const auto pointers = static_cast<std::uint32_t>((argv.size() + 1) * kPointerBytes);
  std::uint32_t bytes = pointers;
  for (const std::u16string &argument : argv) {
    bytes += static_cast<std::uint32_t>((argument.size() + 1) * sizeof(char16_t));
  }
  memory::GuestHeaps &heaps = process.heaps();
  const auto block = heaps.allocate(heaps.process_heap(), bytes, true);
  if (!block) {
    call.set_last_error(kErrorNotEnoughMemory);
    call.ret(0);
    return;
  }
  std::uint32_t text = *block + pointers;
  for (std::size_t index = 0; index < argv.size(); ++index) {
    store(call, *block + static_cast<std::uint32_t>(index * kPointerBytes), text);
    const Copied copied =
        copy_wide(call.memory(), {text, static_cast<std::uint32_t>(argv[index].size() + 1)}, argv[index]);
    if (copied.truncated) {
      throw std::logic_error("CommandLineToArgvW block is too small");
    }
    text += static_cast<std::uint32_t>((argv[index].size() + 1) * sizeof(char16_t));
  }
  store(call, count_out, static_cast<std::uint32_t>(argv.size()));
  call.ret(*block);
}

constexpr std::array kServices{
    imports::Service{{"shell32.dll", "CommandLineToArgvW"}, command_line_to_argv_w, 2},
};

} // namespace

std::span<const imports::Service> shell32_command_line() {
  return kServices;
}

} // namespace win32guest::services
