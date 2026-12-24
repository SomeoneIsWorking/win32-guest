#include "win32guest/process/slice_recording.hpp"

#include "slice_recorder.h"

#include <lucent/log.h>

#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdlib>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace win32guest::process {
namespace {

std::atomic<std::uint32_t> requests = 0;

void on_request(int /*signal*/) {
  ++requests;
}

std::uint32_t number(std::string_view text, int base) {
  std::uint32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
  if (error != std::errc{} || end != text.data() + text.size()) {
    throw std::runtime_error(std::format("WIN32GUEST_SLICES: `{}` is not a number", text));
  }
  return value;
}

int accessible(std::uint32_t address, void *space) {
  return static_cast<const memory::AddressSpace *>(space)->view({address, 1}) != nullptr ? 1 : 0;
}

} // namespace

std::unique_ptr<SliceRecording> SliceRecording::from_environment(const memory::AddressSpace &space) {
  const char *const value = std::getenv("WIN32GUEST_SLICES");
  if (value == nullptr) {
    return nullptr;
  }
  const std::string_view text = value;
  const std::size_t threads_at = text.rfind(':');
  const std::size_t calls_at = threads_at == std::string_view::npos ? threads_at : text.rfind(':', threads_at - 1);
  if (calls_at == std::string_view::npos) {
    throw std::runtime_error("WIN32GUEST_SLICES is not DIRECTORY:CALLS:ID[,ID...]");
  }
  std::unique_ptr<SliceRecording> recording(new SliceRecording(
      space, text.substr(0, calls_at), number(text.substr(calls_at + 1, threads_at - calls_at - 1), 10)));
  std::string_view ids = text.substr(threads_at + 1);
  while (!ids.empty()) {
    const std::size_t comma = ids.find(',');
    recording->targets_.push_back(std::make_unique<Target>(number(ids.substr(0, comma), 16)));
    ids = comma == std::string_view::npos ? std::string_view{} : ids.substr(comma + 1);
  }
  struct sigaction action{};
  action.sa_handler = on_request;
  action.sa_flags = SA_RESTART;
  if (::sigaction(SIGUSR2, &action, nullptr) != 0) {
    throw std::system_error(errno, std::generic_category(), "sigaction for slice requests");
  }
  lucent::info("slices", "SIGUSR2 records {} host calls of {} threads", recording->calls_, recording->targets_.size());
  return recording;
}

bool SliceRecording::begin_call(const X86pCpu &cpu, std::uint32_t thread, bool &started) {
  started = false;
  if (!recording_) {
    const std::uint32_t asked = requests;
    for (const std::unique_ptr<Target> &target : targets_) {
      if (target->thread != thread || target->requests_seen.exchange(asked) == asked) {
        continue;
      }
      const std::string path = (directory_ / std::format("{:x}-{}.slice", thread, asked)).string();
      const X86pSliceRequest request{.mem = &space_.memory(),
                                     .path = path.c_str(),
                                     .thread = thread,
                                     .calls = calls_,
                                     .accessible = accessible,
                                     .user = const_cast<memory::AddressSpace *>(&space_)};
      const int side = x86p_slice_begin(&request, &cpu);
      if (side < 0) {
        lucent::error("slices", "cannot fork: {}", std::generic_category().message(errno));
      } else if (side == 0) {
        lucent::info("slices", "recording {}", path);
      } else {
        recording_ = true;
        started = true;
      }
    }
  }
  if (recording_) {
    x86p_slice_call_begin(&cpu);
  }
  return recording_;
}

bool SliceRecording::answers(const imports::Thunk &thunk) {
  constexpr std::array<std::string_view, 7> kDrawing = {
      "::Set", "::Draw", "::Clear", "::BeginScene", "::EndScene", "::Issue", "::TestCooperativeLevel"};
  const std::string_view symbol = thunk.symbol;
  if (!symbol.starts_with("IDirect3D")) {
    return false;
  }
  for (const std::string_view method : kDrawing) {
    if (symbol.find(method) != std::string_view::npos) {
      return true;
    }
  }
  return false;
}

} // namespace win32guest::process
