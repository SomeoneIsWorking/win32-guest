#include "win32guest/process/guest_thread.hpp"

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include <array>
#include <format>
#include <stdexcept>
#include <utility>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kStackBytes = 1u << 20;
constexpr std::size_t kCodeBytes = std::size_t{512} << 20;
constexpr std::size_t kCacheBlocks = std::size_t{1} << 21;
constexpr std::uint64_t kStepsPerRun = 1u << 20;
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
// The FPU state Windows starts an x86 thread with: 53-bit x87 precision, every exception masked.
constexpr std::uint16_t kThreadX87Control = 0x027f;
constexpr std::uint32_t kThreadMxcsr = 0x1f80;

} // namespace

GuestThread::GuestThread(Process &process, std::uint32_t thread_id) : process_(process), thunks_(process.thunks()) {
  memory::AddressSpace &space = process.memory();
  const auto stack = space.commit_top_down(kStackBytes);
  const auto teb = space.commit_top_down(memory::kPageSize);
  if (!stack || !teb) {
    throw std::runtime_error("no guest room for a thread stack and TEB");
  }
  stack_top_ = *stack + kStackBytes;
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
  cpu_.x87.control = kThreadX87Control;
  cpu_.mxcsr = kThreadMxcsr;
  cpu_.seg[kX86pSegFs] = kTebSelector;
  cpu_.fs_base = teb_;
  cpu_.reg[kX86pEsp] = stack_top_;

  char reason[256] = {};
  engine_.reset(x86p_jit_engine_create(&space.memory(), kCodeBytes, kCacheBlocks, reason, sizeof reason));
  if (!engine_) {
    throw std::runtime_error(std::string("JIT engine: ") + reason);
  }
  x86p_jit_engine_set_intercept(engine_.get(), intercept, this);
  x86p_jit_engine_set_boundary(engine_.get(), boundary, this);
  x86p_jit_engine_set_dispatch(engine_.get(), dispatch, this);
  if (x86p_jit_engine_set_run_stop(engine_.get(), run_stop, reason, sizeof reason) == 0) {
    throw std::runtime_error(std::string("JIT run stop: ") + reason);
  }
}

int GuestThread::intercept(const X86pCpu *cpu, void *user, void * /*run_user*/) {
  return static_cast<GuestThread *>(user)->thunks_.contains(cpu->eip) ? 1 : 0;
}

int GuestThread::boundary(std::uint32_t eip, void *user) {
  return static_cast<GuestThread *>(user)->thunks_.contains(eip) ? 1 : 0;
}

std::uint32_t GuestThread::run_stop(void *run_user) {
  return static_cast<GuestThread *>(run_user)->thunks_.return_address();
}

X86pJitDispatchResult GuestThread::dispatch(X86pCpu *cpu, void *user, void * /*run_user*/) {
  return static_cast<GuestThread *>(user)->service(*cpu);
}

X86pJitDispatchResult GuestThread::service(X86pCpu &cpu) {
  if (cpu.eip == thunks_.return_address()) {
    return kX86pDispatchUnwind;
  }
  imports::Thunk *thunk = thunks_.at(cpu.eip);
  abi::GuestCall call(cpu, process_.memory());
  try {
    if (thunk == nullptr) {
      throw std::runtime_error(std::format("jump into the thunk range at {:#010x}", cpu.eip));
    }
    if (thunk->service == nullptr) {
      throw std::runtime_error(std::format(
          "unimplemented import {}!{} called from {:#010x}", thunk->dll, thunk->symbol, call.return_address()));
    }
    const std::uint32_t return_address = call.return_address();
    lucent::debug(calls_channel_, "{}!{} from {:#010x}", thunk->dll, thunk->symbol, return_address);
    ++thunk->calls;
    thunk->service->handler(call, process_);
    cpu.eip = return_address;
    cpu.reg[kX86pEsp] += 4 + std::uint32_t{thunk->service->stdcall_arguments} * 4;
  } catch (const std::exception &failure) {
    stop_reason_ = thunk == nullptr || thunk->service == nullptr
                       ? failure.what()
                       : std::format("{}!{}: {}", thunk->dll, thunk->symbol, failure.what());
    return kX86pDispatchUnwind;
  }
  return process_.exit_requested() ? kX86pDispatchUnwind : kX86pDispatchContinue;
}

std::uint32_t GuestThread::call(std::uint32_t address, std::span<const std::uint32_t> args) {
  memory::AddressSpace &space = process_.memory();
  const X86pCpu caller = cpu_;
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
    char reason[256] = {};
    const X86pJitRunStatus status =
        x86p_jit_engine_run(engine_.get(), &cpu_, this, kStepsPerRun, reason, sizeof reason);
    if (status == kX86pRunBudget) {
      continue;
    }
    if (status != kX86pRunIntercept) {
      throw std::runtime_error(
          std::format("guest stopped at {:#010x}: {} {}", cpu_.eip, x86p_jit_run_status_name(status), reason));
    }
    if (!stop_reason_.empty()) {
      throw std::runtime_error(std::exchange(stop_reason_, {}));
    }
    if (process_.exit_requested() || cpu_.eip == thunks_.return_address()) {
      break;
    }
  }
  const std::uint32_t result = cpu_.reg[kX86pEax];
  cpu_ = caller;
  return result;
}

} // namespace win32guest::process
