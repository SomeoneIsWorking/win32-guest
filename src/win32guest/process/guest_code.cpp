#include "win32guest/process/guest_code.hpp"

#include "win32guest/process/guest_lock.hpp"
#include "win32guest/process/guest_thread.hpp"

#if defined(WIN32GUEST_SLICES)
#include "win32guest/process/slice_recording.hpp"

#include "slice_recorder.h"
#endif

#include <lucent/log.h>

#include <csignal>
#include <ucontext.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace win32guest::process {
namespace {

// Each engine's ceilings; memory follows what its threads translate.
constexpr std::size_t kCodeBytes = std::size_t{256} << 20;
constexpr std::size_t kCacheBlocks = std::size_t{1} << 19;
constexpr std::size_t kReasonBytes = 256;
// Block entries a thread runs before it looks for an interrupt().
constexpr std::uint64_t kStepsPerRun = 1u << 16;
constexpr std::uint32_t kProfiledBlocks = std::uint32_t{1} << 20;
constexpr std::uint32_t kReportedBlocks = 40;

#if defined(__aarch64__)
// The engine whose translations the calling host thread runs.
thread_local X86pJitEngine *running_engine = nullptr;
struct sigaction previous_bus_error;

// ARM64 orders an access only where its bytes lie in one 16-byte line; x86 code may cross it. The
// engine makes the instruction a plain access, which runs again on return.
void on_bus_error(int signal, siginfo_t *info, void *context) {
  const auto address = static_cast<std::uintptr_t>(static_cast<ucontext_t *>(context)->uc_mcontext.pc);
  if (x86p_jit_engine_fix_misaligned(running_engine, reinterpret_cast<const void *>(address)) != 0) {
    return;
  }
  if ((previous_bus_error.sa_flags & SA_SIGINFO) != 0) {
    previous_bus_error.sa_sigaction(signal, info, context);
    return;
  }
  ::sigaction(signal, &previous_bus_error, nullptr); // and the access faults again
}

void handle_misaligned_accesses() {
  static const bool installed = [] {
    struct sigaction action{};
    action.sa_sigaction = on_bus_error;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    ::sigemptyset(&action.sa_mask);
    if (::sigaction(SIGBUS, &action, &previous_bus_error) != 0) {
      throw std::system_error(errno, std::generic_category(), "sigaction for misaligned guest accesses");
    }
    return true;
  }();
  static_cast<void>(installed);
}
#endif

} // namespace

class GuestCode::Lease {
public:
  Lease(std::shared_ptr<Pool> pool, X86pJitEngine *engine) : pool_(std::move(pool)), engine_(engine) {}
  ~Lease() {
    const std::lock_guard guard(pool_->mutex);
    pool_->free.push_back(engine_);
  }
  Lease(const Lease &) = delete;
  Lease &operator=(const Lease &) = delete;
  Lease(Lease &&) = delete;
  Lease &operator=(Lease &&) = delete;

  [[nodiscard]] X86pJitEngine *engine() const {
    return engine_;
  }
  [[nodiscard]] bool from(const std::shared_ptr<Pool> &pool) const {
    return pool_ == pool;
  }
  // The recording child's own engine: the code memory of the one it had is shared with the game.
  void replace(X86pJitEngine *engine) {
    engine_ = engine;
  }
  // Whether interrupt() has asked, by its `count`, since this last said so.
  bool take_interrupt(std::uint64_t count) {
    return std::exchange(interrupts_seen_, count) != count;
  }

private:
  std::shared_ptr<Pool> pool_;
  X86pJitEngine *engine_;
  std::uint64_t interrupts_seen_ = 0;
};

GuestCode::GuestCode(const memory::AddressSpace &space,
                     imports::ThunkTable &thunks,
                     const GuestOverrides &overrides,
                     GuestLock &lock,
                     Diagnostics diagnostics)
    : space_(space), thunks_(thunks), overrides_(overrides), lock_(lock), diagnostics_(diagnostics) {
#if defined(__aarch64__)
  handle_misaligned_accesses();
#endif
#if defined(WIN32GUEST_SLICES)
  slices_ = SliceRecording::from_environment(space_);
#endif
  if (diagnostics_.perf_map) {
    // perf looks in /tmp; TMPDIR moves the map where that directory does not exist, as on Android.
    const std::string path = (std::filesystem::temp_directory_path() / std::format("perf-{}.map", ::getpid())).string();
    perf_map_.reset(std::fopen(path.c_str(), "w"));
    if (!perf_map_) {
      throw std::runtime_error("cannot write " + path);
    }
    lucent::info("jit", "perf map {}", path);
  }
}

GuestCode::~GuestCode() = default;

GuestCode::Engine GuestCode::make_engine() {
  std::array<char, kReasonBytes> reason{};
  const auto refuse = [&reason](const char *what) {
    throw std::runtime_error(std::format("{}: {}", what, reason.data()));
  };
  Engine engine(x86p_jit_engine_create(&space_.memory(), kCodeBytes, kCacheBlocks, reason.data(), reason.size()));
  if (!engine) {
    refuse("JIT engine");
  }
  if (x86p_jit_engine_set_parallel(engine.get(), 1, reason.data(), reason.size()) == 0) {
    refuse("JIT for parallel threads");
  }
  const X86pJitFlagFlow flag_flow{.readable = readable, .user = this};
  if (x86p_jit_engine_set_flag_flow(engine.get(), &flag_flow, reason.data(), reason.size()) == 0) {
    refuse("JIT flag flow");
  }
  // Translations run with the host x87 at a Windows thread's control word, so the JIT's inline x87
  // forms (exact only while the guest's word equals the host's) apply to the guest's threads.
  if (x86p_jit_engine_set_host_state(engine.get(), GuestThread::kX87Control, reason.data(), reason.size()) == 0) {
    refuse("JIT host state");
  }
  x86p_jit_engine_set_intercept(engine.get(), intercept, this);
  x86p_jit_engine_set_boundary(engine.get(), boundary, this);
  x86p_jit_engine_set_dispatch(engine.get(), dispatch, this);
  if (x86p_jit_engine_set_leaves(engine.get(), leaf, this, reason.data(), reason.size()) == 0) {
    refuse("JIT leaves");
  }
  if (x86p_jit_engine_set_run_stop(engine.get(), run_stop, reason.data(), reason.size()) == 0) {
    refuse("JIT run stop");
  }
  if (diagnostics_.profile &&
      x86p_jit_engine_set_profile(engine.get(), 1, kProfiledBlocks, reason.data(), reason.size()) == 0) {
    refuse("JIT profile");
  }
  if (perf_map_) {
    x86p_jit_engine_set_translate_watch(engine.get(), translated, this);
  }
  return engine;
}

GuestCode::Lease &GuestCode::lease() {
  thread_local std::optional<Lease> current;
  if (!current || !current->from(pool_)) {
    current.reset();
    const std::lock_guard guard(pool_->mutex);
    if (pool_->free.empty()) {
      pool_->all.push_back(make_engine());
      pool_->free.push_back(pool_->all.back().get());
    }
    current.emplace(pool_, pool_->free.back());
    pool_->free.pop_back();
  }
  return *current;
}

// One line per translation; perf keeps the last range at an address, as a reused range needs.
void GuestCode::translated(void *user, std::uint32_t guest_eip, const void *host, std::size_t host_bytes) {
  // Whole lines: stdio locks the file for each write.
  std::FILE *file = static_cast<GuestCode *>(user)->perf_map_.get();
  const std::string line =
      std::format("{:x} {:x} guest_{:08x}\n", reinterpret_cast<std::uintptr_t>(host), host_bytes, guest_eip);
  static_cast<void>(std::fputs(line.c_str(), file));
  static_cast<void>(std::fflush(file));
}

X86pJitRunStatus GuestCode::run(X86pCpu &cpu, GuestThread &thread, std::string &reason) {
  Lease &held = lease();
  std::array<char, kReasonBytes> text{};
  X86pJitRunStatus status = kX86pRunBudget;
#if defined(__aarch64__)
  running_engine = held.engine();
#endif
  lock_.unlock();
  do {
    status = x86p_jit_engine_run(held.engine(), &cpu, &thread, kStepsPerRun, text.data(), text.size());
  } while (status == kX86pRunBudget && !held.take_interrupt(interrupts_));
  lock_.lock();
  reason = text.data();
  return status;
}

void GuestCode::report() const {
  const std::lock_guard guard(pool_->mutex);
  for (const Engine &engine : pool_->all) {
    X86pJitEngineStats stats{};
    x86p_jit_engine_stats(engine.get(), &stats);
    lucent::info("jit",
                 "an engine translated {} blocks, {} KB of code, {} flushes",
                 stats.blocks_translated,
                 stats.code_bytes_used / 1024,
                 stats.cache_flushes);
    if (const X86pJitProfile *profile = x86p_jit_engine_profile(engine.get())) {
      report_profile(*profile);
    }
  }
}

void GuestCode::report_profile(const X86pJitProfile &profile) {
  std::array<X86pJitProfileEntry, kReportedBlocks> top{};
  const std::uint32_t count = x86p_jit_profile_top(&profile, top.data(), kReportedBlocks);
  const std::uint64_t total = x86p_jit_profile_total_hits(&profile);
  lucent::info("jit",
               "{} block entries over {} blocks, {} keys dropped",
               total,
               x86p_jit_profile_distinct(&profile),
               x86p_jit_profile_dropped_keys(&profile));
  for (std::uint32_t i = 0; i < count; ++i) {
    const X86pJitProfileEntry &entry = top.at(i);
    lucent::info("jit",
                 "block {:#010x}: {} entries, {:.2f}%",
                 entry.guest_eip,
                 entry.entries,
                 total == 0 ? 0.0 : 100.0 * static_cast<double>(entry.entries) / static_cast<double>(total));
  }
}

void GuestCode::take_over(std::uint32_t address) {
  const std::lock_guard guard(pool_->mutex);
  for (const Engine &engine : pool_->all) {
    x86p_jit_engine_invalidate(engine.get(), address, address + 1);
  }
}

bool GuestCode::takes_native_functions() const {
#if defined(WIN32GUEST_SLICES)
  if (slices_) {
    return false;
  }
#endif
  return !calls_channel_;
}

int GuestCode::intercept(const X86pCpu *cpu, void *user, void * /*run_user*/) {
  return static_cast<const GuestCode *>(user)->stops_at(cpu->eip) ? 1 : 0;
}

int GuestCode::readable(std::uint32_t eip, std::uint32_t bytes, void *user) {
  return static_cast<const GuestCode *>(user)->space_.view({eip, bytes}) != nullptr ? 1 : 0;
}

int GuestCode::boundary(std::uint32_t eip, void *user) {
  return static_cast<const GuestCode *>(user)->stops_at(eip) ? 1 : 0;
}

// With the import log on every call goes through the dispatch, which writes it.
X86pJitLeafFn GuestCode::leaf(std::uint32_t target, void *user) {
  const GuestCode &code = *static_cast<const GuestCode *>(user);
#if defined(WIN32GUEST_SLICES)
  if (code.slices_) {
    return nullptr;
  }
#endif
  if (const NativeFunction::Leaf native = code.overrides_.native(target)) {
    return native;
  }
  const imports::Thunk *const thunk = code.thunks_.at(target);
  return thunk == nullptr || thunk->service == nullptr || code.calls_channel_ ? nullptr : thunk->service->leaf;
}

std::uint32_t GuestCode::run_stop(void *run_user) {
  return static_cast<GuestThread *>(run_user)->return_address();
}

#if defined(WIN32GUEST_SLICES)
X86pJitDispatchResult GuestCode::record_call(X86pCpu &cpu, GuestThread &thread) {
  bool started = false;
  if (!slices_->begin_call(cpu, thread.id(), started)) {
    return thread.service(cpu);
  }
  if (started) {
    pool_->all.push_back(make_engine());
    lease().replace(pool_->all.back().get());
  }
  const imports::Thunk *const thunk = thunks_.at(cpu.eip);
  const bool leaf = thunk != nullptr && thunk->service != nullptr && thunk->service->leaf != nullptr;
  if (leaf && SliceRecording::answers(*thunk)) {
    const std::optional<std::uint32_t> caller = space_.read32(cpu.reg[kX86pEsp]);
    cpu.reg[kX86pEax] = 0;
    cpu.reg[kX86pEsp] += 4 + std::uint32_t{thunk->service->stdcall_arguments} * 4;
    cpu.eip = caller.value_or(0);
  } else if (thread.service(cpu) != kX86pDispatchContinue) {
    x86p_slice_stop();
  }
  x86p_slice_call_end(&cpu, leaf ? 1 : 0);
  // The unwind ends the old engine's run, and the thread goes on in the new one.
  return started ? kX86pDispatchUnwind : kX86pDispatchContinue;
}
#endif

// The engine calls it, in this order (X86pJitDispatchFn).
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
X86pJitDispatchResult GuestCode::dispatch(X86pCpu *cpu, void *user, void *run_user) {
#if defined(WIN32GUEST_SLICES)
  if (GuestCode &code = *static_cast<GuestCode *>(user); code.slices_) {
    return code.record_call(*cpu, *static_cast<GuestThread *>(run_user));
  }
#else
  static_cast<void>(user);
#endif
  return static_cast<GuestThread *>(run_user)->service(*cpu);
}

} // namespace win32guest::process
