#include "win32guest/process/guest_thread.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include <array>
#include <format>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace win32guest::process {
namespace {

constexpr int kStopFrames = 12;
// User-mode FS selector of a 32-bit Windows thread.
constexpr std::uint16_t kTebSelector = 0x3b;
// NT_TIB fields the guest CRT reads at start-up.
constexpr std::uint32_t kTebExceptionList = 0x00;
constexpr std::uint32_t kTebStackBase = 0x04;
constexpr std::uint32_t kTebStackLimit = 0x08;
constexpr std::uint32_t kTebSelf = 0x18;
constexpr std::uint32_t kTebProcessId = 0x20;
constexpr std::uint32_t kTebThreadId = 0x24;
constexpr std::uint32_t kTebPeb = 0x30;
constexpr std::uint32_t kEndOfExceptionChain = 0xffffffff;
// The SSE state Windows starts an x86 thread with: every exception masked (x87: GuestThread::kX87Control).
constexpr std::uint32_t kThreadMxcsr = 0x1f80;

} // namespace

std::string frame_chain(const memory::AddressSpace &memory, std::uint32_t frame) {
  std::string chain;
  for (int depth = 0; depth < kStopFrames; ++depth) {
    const std::optional<std::uint32_t> caller = memory.read32(frame);
    const std::optional<std::uint32_t> return_address = memory.read32(frame + 4);
    if (!caller || !return_address || *caller <= frame) {
      break;
    }
    chain += std::format(" {:#010x}", *return_address);
    frame = *caller;
  }
  return chain;
}

GuestThread::GuestThread(Process &process, Shape shape) : process_(process), thunks_(process.thunks()), id_(shape.id) {
  const std::uint32_t thread_id = shape.id;
  const std::uint32_t stack_bytes = shape.stack_bytes;
  memory::AddressSpace &space = process.memory();
  const std::uint32_t stack_size = (stack_bytes + memory::kPageSize - 1) / memory::kPageSize * memory::kPageSize;
  const auto stack = space.commit_top_down(stack_size);
  const auto teb = space.commit_top_down(memory::kPageSize);
  if (!stack || !teb) {
    throw std::runtime_error("no guest room for a thread stack and TEB");
  }
  stack_base_ = *stack;
  stack_top_ = *stack + stack_size;
  teb_ = *teb;
  const std::array<std::pair<std::uint32_t, std::uint32_t>, 8> fields{{
      {kTebExceptionList, kEndOfExceptionChain},
      {kTebStackBase, stack_top_},
      {kTebStackLimit, *stack},
      {kTebSelf, teb_},
      {kTebProcessId, Process::kProcessId},
      {kTebThreadId, thread_id},
      {kTebPeb, process.peb()},
      {StaticTls::kTebPointer, process.static_tls().make_thread_array(process.heaps())},
  }};
  for (const auto &[offset, value] : fields) {
    if (!space.write32(teb_ + offset, value)) {
      throw std::runtime_error("cannot write the TEB");
    }
  }
  x86p_cpu_reset(&cpu_);
  cpu_.x87.control = kX87Control;
  // Windows threads compute at 53 bits, which a software x87 does as binary64, exactly. A host
  // with an x87 of its own declines.
  static_cast<void>(x86p_x87_set_double_arith(&cpu_.x87, 1));
  cpu_.mxcsr = kThreadMxcsr;
  cpu_.seg[kX86pSegFs] = kTebSelector;
  cpu_.fs_base = teb_;
  cpu_.reg[kX86pEsp] = stack_top_;
}

GuestThread::~GuestThread() {
  memory::AddressSpace &space = process_.memory();
  static_cast<void>(space.release(stack_base_));
  static_cast<void>(space.release(teb_));
}

X86pJitDispatchResult GuestThread::service(X86pCpu &cpu) {
  if (cpu.eip == thunks_.return_address()) {
    return kX86pDispatchUnwind;
  }
  // An override is never in the thunk range, so an import call (nearly every dispatch) skips the
  // override lookup.
  if (!thunks_.contains(cpu.eip)) {
    const std::lock_guard running(process_.guest_lock());
    if (const GuestOverride *entry = process_.overrides().enter(cpu.eip)) {
      return run_override(*entry, cpu);
    }
  }
  imports::Thunk *thunk = thunks_.at(cpu.eip);
  std::unique_lock running(process_.guest_lock(), std::defer_lock);
  if (thunk == nullptr || thunk->service == nullptr || !thunk->service->unlocked) {
    running.lock();
  }
  abi::GuestCall call(cpu, process_.memory());
  try {
    if (cpu.eip == thunks_.handler_return_address()) {
      process_.exceptions().handler_returned(cpu);
      return process_.exit_requested() || exiting() ? kX86pDispatchUnwind : kX86pDispatchContinue;
    }
    if (thunk == nullptr) {
      throw std::runtime_error(std::format("jump into the thunk range at {:#010x}", cpu.eip));
    }
    if (thunk->service == nullptr) {
      throw std::runtime_error(std::format(
          "unimplemented import {}!{} called from {:#010x}", thunk->dll, thunk->symbol, call.return_address()));
    }
    const std::uint32_t return_address = call.return_address();
    if (calls_channel_) {
      lucent::debug(calls_channel_, "{}!{} from {:#010x}", thunk->dll, thunk->symbol, return_address);
    }
    if (running.owns_lock() && process_.guest_lock().turns().on()) {
      TurnLog::note_release(thunk->symbol, return_address);
    }
    thunk->service->handler(call, process_);
    if (!call.transferred()) {
      cpu.eip = return_address;
      cpu.reg[kX86pEsp] += 4 + std::uint32_t{thunk->service->stdcall_arguments} * 4;
    }
  } catch (const std::exception &failure) {
    stop_reason_ = thunk == nullptr || thunk->service == nullptr
                       ? failure.what()
                       : std::format("{}!{}: {}", thunk->dll, thunk->symbol, failure.what());
    return kX86pDispatchUnwind;
  }
  return process_.exit_requested() || exiting() ? kX86pDispatchUnwind : kX86pDispatchContinue;
}

X86pJitDispatchResult GuestThread::run_override(const GuestOverride &entry, X86pCpu &cpu) {
  abi::GuestCall call(cpu, process_.memory());
  try {
    const std::uint32_t return_address = call.return_address();
    entry.handler(call, process_);
    if (!call.transferred()) {
      cpu.eip = return_address;
      cpu.reg[kX86pEsp] += 4 + std::uint32_t{entry.stdcall_arguments} * 4;
    }
  } catch (const std::exception &failure) {
    stop_reason_ = std::format("{}!{}: {}", entry.module, entry.name, failure.what());
    return kX86pDispatchUnwind;
  }
  return process_.exit_requested() || exiting() ? kX86pDispatchUnwind : kX86pDispatchContinue;
}

GuestThread::StackBlock::StackBlock(GuestThread &thread, std::span<const std::uint8_t> bytes)
    : thread_(thread), reserved_((static_cast<std::uint32_t>(bytes.size()) + 3U) & ~3U),
      address_(thread.cpu_.reg[kX86pEsp] - reserved_) {
  if (address_ < thread.stack_base_ || !thread.process_.memory().write(address_, bytes)) {
    throw std::runtime_error("guest stack overflow passing a structure to a guest call");
  }
  thread.cpu_.reg[kX86pEsp] = address_;
}

GuestThread::StackBlock::~StackBlock() {
  thread_.cpu_.reg[kX86pEsp] += reserved_;
}

bool GuestThread::offer_turn() {
  if (process_.guest_lock().turns().on()) {
    TurnLog::note_release(TurnLog::kRunBudget, 0);
  }
  process_.guest_lock().yield();
  process_.threads().wait_runnable(*this);
  return !process_.exit_requested();
}

std::uint32_t GuestThread::call(std::uint32_t address, std::span<const std::uint32_t> args) {
  return run_call(address, std::nullopt, args);
}

std::uint32_t GuestThread::call_member(std::uint32_t address, std::uint32_t self, std::span<const std::uint32_t> args) {
  return run_call(address, self, args);
}

std::uint32_t
GuestThread::run_call(std::uint32_t address, std::optional<std::uint32_t> self, std::span<const std::uint32_t> args) {
  memory::AddressSpace &space = process_.memory();
  const X86pCpu caller = cpu_;
  if (self) {
    cpu_.reg[kX86pEcx] = *self;
  }
  for (auto arg = args.rbegin(); arg != args.rend(); ++arg) {
    cpu_.reg[kX86pEsp] -= 4;
    if (!space.write32(cpu_.reg[kX86pEsp], *arg)) {
      throw std::runtime_error("guest stack overflow pushing call arguments");
    }
  }
  cpu_.reg[kX86pEsp] -= 4;
  if (!space.write32(cpu_.reg[kX86pEsp], thunks_.return_address())) {
    throw std::runtime_error("guest stack overflow pushing the return address");
  }
  cpu_.eip = address;
  for (;;) {
    std::string reason;
    const X86pJitRunStatus status = process_.code().run(cpu_, *this, reason);
    if (status == kX86pRunBudget) {
      if (!offer_turn()) {
        break;
      }
      continue;
    }
    if (status != kX86pRunIntercept) {
      throw std::runtime_error(std::format("guest stopped at {:#010x}: {} {}; frames{}",
                                           cpu_.eip,
                                           x86p_jit_run_status_name(status),
                                           reason,
                                           frame_chain(process_.memory(), cpu_.reg[kX86pEbp])));
    }
    if (!stop_reason_.empty()) {
      throw std::runtime_error(std::exchange(stop_reason_, {}));
    }
    if (process_.exit_requested() || exiting() || cpu_.eip == thunks_.return_address()) {
      break;
    }
  }
  const std::uint32_t result = cpu_.reg[kX86pEax];
  cpu_ = caller;
  return result;
}

} // namespace win32guest::process
