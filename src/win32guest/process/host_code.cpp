#include "win32guest/process/guest_engine.hpp"
#include "win32guest/process/guest_lock.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/host_cpu.hpp"

#include <asm/ldt.h>
#include <asm/prctl.h>
#include <csignal>
#include <pthread.h>
#include <sys/auxv.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace win32guest::process {
namespace {

constexpr std::size_t kSignalStackBytes = 0x40000; // host_cpu_entry.S's SIGNAL_STACK_BYTES
// The kernel's flat selectors: 32-bit user code, and 64-bit user code.
constexpr std::uint16_t kGuestCode = 0x23;
constexpr std::uint16_t kHostCode = 0x33;
// AT_HWCAP2's FSGSBASE bit: user code may set the FS and GS bases.
constexpr unsigned long kFsGsBase = 2;
constexpr int kWriteLdt = 0x11;
constexpr std::size_t kLdtEntries = 8192;
// The EFLAGS guest code may carry in (the arithmetic flags, DF, AC and ID), and the bits always set.
constexpr std::uint32_t kGuestFlags = 0x00240cd5;
constexpr std::uint32_t kFixedFlags = 0x202;
constexpr std::uint32_t kDefaultMxcsr = 0x1f80;
// `call rel32`, and `jmp short` back over it from the byte after.
constexpr std::uint8_t kCall = 0xe8;
constexpr std::uint32_t kCallBytes = 5;
constexpr std::array<std::uint8_t, 2> kJumpToPadding = {0xeb, 0xf9};
constexpr std::uint8_t kInt3 = 0xcc;
// Between two signals to a thread that was not yet in guest code for the last one.
constexpr auto kRetry = std::chrono::milliseconds(1);

constexpr std::array kStopSignals = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP};

int interrupt_signal() {
  return SIGRTMIN + 4;
}

// The register each X86pReg is in a signal's saved context.
constexpr std::array<int, 8> kContextRegisters = {
    REG_RAX, REG_RCX, REG_RDX, REG_RBX, REG_RSP, REG_RBP, REG_RSI, REG_RDI};

[[noreturn]] void refuse(int error, const std::string &what) {
  throw std::system_error(error, std::generic_category(), what);
}

// The host threads' states. One is reused after its thread ends and never freed: a thread created by
// a guest thread keeps its creator's GS, which the signal entry reads.
class HostCpus {
public:
  static HostCpus &instance() {
    static HostCpus cpus;
    return cpus;
  }

  HostCpuState &take() {
    const std::lock_guard guard(mutex_);
    if (!free_.empty()) {
      HostCpuState *state = free_.back();
      free_.pop_back();
      return *state;
    }
    if (all_.size() == kLdtEntries) {
      throw std::runtime_error("no descriptor left for another guest thread");
    }
    auto *state = new HostCpuState; // NOLINT(cppcoreguidelines-owning-memory): lives as long as the host process
    state->signal_stack_bytes.resize(kSignalStackBytes);
    state->signal_stack = reinterpret_cast<std::uintptr_t>(state->signal_stack_bytes.data());
    // Table indicator 1 (the LDT), privilege 3.
    state->teb_selector = static_cast<std::uint32_t>(all_.size()) << 3 | 7;
    all_.push_back(state);
    return *state;
  }

  template <class Visit> void each(const Visit &visit) {
    const std::lock_guard guard(mutex_);
    for (HostCpuState *state : all_) {
      visit(*state);
    }
  }

  void give_back(HostCpuState &state) {
    const std::lock_guard guard(mutex_);
    free_.push_back(&state);
  }

private:
  std::mutex mutex_;
  std::vector<HostCpuState *> free_;
  std::vector<HostCpuState *> all_;
};

// The calling host thread made ready to run guest code whose TEB is at `teb`, until the thread ends.
class HostThread {
public:
  explicit HostThread(std::uint32_t teb) : teb_(teb), state_(HostCpus::instance().take()) {
    user_desc segment{};
    segment.entry_number = state_.teb_selector >> 3;
    segment.base_addr = teb;
    segment.limit = 0xfffff;
    segment.limit_in_pages = 1;
    segment.seg_32bit = 1;
    segment.useable = 1;
    if (::syscall(SYS_modify_ldt, kWriteLdt, &segment, sizeof segment) != 0) {
      refuse(errno, "modify_ldt for a guest thread's TEB");
    }
    // Signals meant for the whole process go to a thread that is never in guest code (HostCode's
    // interrupter): their handlers may be anyone's and expect the host's thread pointer in FS.
    sigset_t blocked;
    ::sigfillset(&blocked);
    for (const int signal : kStopSignals) {
      ::sigdelset(&blocked, signal);
    }
    ::sigdelset(&blocked, SIGABRT);
    ::sigdelset(&blocked, interrupt_signal());
    ::pthread_sigmask(SIG_SETMASK, &blocked, nullptr);
    stack_t stack{};
    stack.ss_sp = state_.signal_stack_bytes.data();
    stack.ss_size = kSignalStackBytes;
    if (::sigaltstack(&stack, nullptr) != 0) {
      refuse(errno, "sigaltstack for a guest thread");
    }
    if (::syscall(SYS_arch_prctl, ARCH_SET_GS, &state_) != 0) {
      refuse(errno, "set GS for a guest thread");
    }
    state_.floating = {};
    store(FloatingState::kX87Control, GuestThread::kX87Control);
    store(FloatingState::kMxcsr, kDefaultMxcsr);
  }

  ~HostThread() {
    ::syscall(SYS_arch_prctl, ARCH_SET_GS, 0);
    stack_t none{};
    none.ss_flags = SS_DISABLE;
    ::sigaltstack(&none, nullptr);
    HostCpus::instance().give_back(state_);
  }
  HostThread(const HostThread &) = delete;
  HostThread &operator=(const HostThread &) = delete;
  HostThread(HostThread &&) = delete;
  HostThread &operator=(HostThread &&) = delete;

  [[nodiscard]] std::uint32_t teb() const {
    return teb_;
  }
  [[nodiscard]] HostCpuState &state() {
    return state_;
  }

private:
  template <class T> void store(std::size_t offset, T value) {
    std::memcpy(&state_.floating.bytes.at(offset), &value, sizeof value);
  }

  std::uint32_t teb_;
  HostCpuState &state_;
};

HostCpuState &host_cpu(std::uint32_t teb) {
  thread_local std::optional<HostThread> current;
  if (!current || current->teb() != teb) {
    current.reset();
    current.emplace(teb);
  }
  return current->state();
}

// Guest code runs on the host processor: a far return into a 32-bit code segment, with the guest at
// host address 0 and FS on the TEB's own segment. Thunks and overridden functions call a gate, a far
// jump back to 64-bit code, whose pushed return address says which one was reached. Guest code runs
// without the guest lock, so guest threads run in parallel; a signal interrupts it when a thread must
// end or wait.
class HostCode final : public GuestEngine {
public:
  HostCode(memory::AddressSpace &space, const imports::ThunkTable &thunks, GuestLock &lock)
      : space_(space), thunks_(thunks), lock_(lock), gate_(make_gate(space)) {
    if ((::getauxval(AT_HWCAP2) & kFsGsBase) == 0) {
      throw std::runtime_error("running guest code on the host CPU needs a processor and kernel with FSGSBASE");
    }
    for (std::uint32_t slot = thunks.begin(); slot != thunks.end(); slot += imports::ThunkTable::kStride) {
      call_gate(slot);
    }
    struct sigaction action{};
    action.sa_sigaction = win32guest_host_cpu_signal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
    ::sigemptyset(&action.sa_mask);
    for (const int signal : kStopSignals) {
      install(signal, action);
    }
    install(interrupt_signal(), action);
    interrupter_ = std::jthread([this](const std::stop_token &stop) {
      signal_interrupted(stop);
    });
  }

  X86pJitRunStatus run(X86pCpu &cpu, GuestThread &thread, std::string &reason) override {
    HostCpuState &state = host_cpu(cpu.fs_base);
    state.thread = &thread;
    state.lock = &lock_;
    const pid_t host_thread = ::gettid();
    lock_.unlock();
    for (;;) {
      std::copy_n(std::begin(cpu.reg), state.reg.size(), state.reg.begin());
      state.eip = cpu.eip;
      state.eflags = (x86p_cpu_eflags(&cpu) & kGuestFlags) | kFixedFlags;
      state.stop_signal = 0;
      state.running = host_thread;
      win32guest_host_cpu_enter(&state);
      state.running = 0;
      const bool interrupted = state.interrupted.exchange(false);
      std::ranges::copy(state.reg, std::begin(cpu.reg));
      cpu.eip = state.eip;
      x86p_cpu_set_eflags(&cpu, state.eflags);
      if (state.stop_signal != 0 || interrupted) {
        lock_.lock();
        if (state.stop_signal == interrupt_signal()) {
          return kX86pRunBudget;
        }
        if (state.stop_signal != 0) {
          return stopped(state, reason);
        }
        if (!thread.offer_turn()) {
          return kX86pRunBudget;
        }
        lock_.unlock();
      }
      if (!thunks_.contains(cpu.eip)) {
        cpu.eip += kCallBytes; // the call sits in the padding before the function
      }
      // A service may run guest code on this thread; the caller's floating-point state outlives it.
      const FloatingState floating = state.floating;
      const X86pJitDispatchResult result = thread.service(cpu);
      state.floating = floating;
      if (result == kX86pDispatchUnwind) {
        lock_.lock();
        return kX86pRunIntercept;
      }
    }
  }

  void take_over(std::uint32_t address) override {
    const std::uint32_t padding = address - kCallBytes;
    std::array<std::uint8_t, kCallBytes> bytes{};
    if (!space_.read(padding, bytes) || std::ranges::any_of(bytes, [](std::uint8_t byte) {
          return byte != kInt3;
        })) {
      throw std::invalid_argument(
          std::format("the function at {:#010x} has no padding before it for a jump to host code", address));
    }
    call_gate(padding);
    write(address, kJumpToPadding);
  }

  void interrupt() override {
    HostCpus::instance().each([](HostCpuState &state) {
      state.interrupted = state.running != 0;
    });
    {
      const std::lock_guard guard(mutex_);
      interrupts_ = true;
    }
    wake_.notify_one();
  }

  void report() const override {}

private:
  // ljmp to 64-bit code in the gate itself, which jumps on to host_cpu_entry.S.
  static std::uint32_t make_gate(memory::AddressSpace &space) {
    constexpr std::uint32_t kFarJumpBytes = 7;
    std::array<std::uint8_t, 21> code = {0xea, 0, 0, 0, 0, kHostCode, 0, 0xff, 0x25};
    const auto gate = space.commit_top_down(memory::kPageSize);
    if (!gate) {
      throw std::runtime_error("no guest room for the gate to host code");
    }
    const std::uint32_t inside = *gate + kFarJumpBytes;
    const auto leave = reinterpret_cast<std::uint64_t>(&win32guest_host_cpu_leave);
    std::memcpy(&code.at(1), &inside, sizeof inside);
    std::memcpy(&code.at(13), &leave, sizeof leave);
    if (!space.write(*gate, code)) {
      throw std::runtime_error("cannot write the gate to host code");
    }
    return *gate;
  }

  static void install(int signal, const struct sigaction &action) {
    if (::sigaction(signal, &action, nullptr) != 0) {
      refuse(errno, "sigaction for guest code");
    }
  }

  void write(std::uint32_t address, std::span<const std::uint8_t> bytes) const {
    if (!space_.write(address, bytes)) {
      throw std::runtime_error(std::format("cannot write guest code at {:#010x}", address));
    }
  }

  void call_gate(std::uint32_t at) const {
    std::array<std::uint8_t, kCallBytes> code = {kCall};
    const std::uint32_t offset = gate_ - at - kCallBytes;
    std::memcpy(&code.at(1), &offset, sizeof offset);
    write(at, code);
  }

  static X86pJitRunStatus stopped(const HostCpuState &state, std::string &reason) {
    reason = std::format("{} (code {}) at {:#x}", ::strsignal(state.stop_signal), state.stop_code, state.stop_address);
    switch (state.stop_signal) {
    case SIGFPE:
      return kX86pRunDivideError;
    case SIGTRAP:
      return kX86pRunInterrupt;
    case SIGILL:
      return kX86pRunUnsupported;
    default:
      return kX86pRunMemoryFault;
    }
  }

  // Signals each interrupted thread until it has answered: a signal that finds it still on its way into
  // guest code is lost.
  void signal_interrupted(const std::stop_token &stop) {
    std::unique_lock guard(mutex_);
    while (wake_.wait(guard, stop, [this] {
      return interrupts_;
    })) {
      interrupts_ = false;
      bool unanswered = true;
      while (unanswered && !stop.stop_requested()) {
        unanswered = false;
        HostCpus::instance().each([&](const HostCpuState &state) {
          const pid_t thread = state.running;
          if (thread != 0 && state.interrupted) {
            unanswered = true;
            static_cast<void>(::syscall(SYS_tgkill, ::getpid(), thread, interrupt_signal()));
          }
        });
        wake_.wait_for(guard, stop, kRetry, [] {
          return false;
        });
      }
    }
  }

  memory::AddressSpace &space_;
  const imports::ThunkTable &thunks_;
  GuestLock &lock_;
  std::uint32_t gate_;
  std::mutex mutex_; // guards interrupts_
  std::condition_variable_any wake_;
  bool interrupts_ = false;
  std::jthread interrupter_; // last: it uses the rest
};

} // namespace

std::unique_ptr<GuestEngine>
make_host_code(memory::AddressSpace &space, const imports::ThunkTable &thunks, GuestLock &lock) {
  return std::make_unique<HostCode>(space, thunks, lock);
}

} // namespace win32guest::process

using win32guest::process::HostCpuState;

void win32guest_host_cpu_on_signal(int signal, siginfo_t *info, void *context, HostCpuState *state) {
  using namespace win32guest::process;
  mcontext_t &machine = static_cast<ucontext_t *>(context)->uc_mcontext;
  greg_t &segments = machine.gregs[REG_CSGSFS]; // CS in the low 16 bits
  const bool in_guest = state != nullptr && (segments & 0xffff) == kGuestCode;
  if (signal == interrupt_signal()) {
    if (!in_guest) {
      return;
    }
    // Guest code holds no host lock, so this handler may block like any other code on the thread.
    state->lock->lock();
    const pid_t host_thread = state->running.exchange(0);
    state->interrupted = false;
    const bool go_on = state->thread->offer_turn();
    state->running = host_thread;
    state->lock->unlock();
    if (go_on) {
      return;
    }
  } else if (!in_guest) {
    // The host's own fault: it happens again with the default action.
    ::signal(signal, SIG_DFL);
    return;
  }
  for (std::size_t i = 0; i < kContextRegisters.size(); ++i) {
    state->reg.at(i) = static_cast<std::uint32_t>(machine.gregs[kContextRegisters.at(i)]);
  }
  state->eip = static_cast<std::uint32_t>(machine.gregs[REG_RIP]);
  state->eflags = static_cast<std::uint32_t>(machine.gregs[REG_EFL]);
  std::memcpy(state->floating.bytes.data(), machine.fpregs, state->floating.bytes.size());
  state->stop_signal = signal;
  state->stop_code = info->si_code;
  state->stop_address = reinterpret_cast<std::uintptr_t>(info->si_addr);
  machine.gregs[REG_RIP] = reinterpret_cast<greg_t>(&win32guest_host_cpu_resume_host);
  machine.gregs[REG_RSP] = static_cast<greg_t>(state->host_stack);
  machine.gregs[REG_RDI] = reinterpret_cast<greg_t>(state);
  machine.gregs[REG_EFL] = kFixedFlags;
  segments = (segments & ~greg_t{0xffff}) | kHostCode;
}
