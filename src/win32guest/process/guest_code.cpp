#include "win32guest/process/guest_code.hpp"

#include "win32guest/process/guest_thread.hpp"

#include <lucent/log.h>

#include <array>
#include <stdexcept>

namespace win32guest::process {
namespace {

constexpr std::size_t kCodeBytes = std::size_t{512} << 20;
constexpr std::size_t kCacheBlocks = std::size_t{1} << 21;
constexpr std::size_t kReasonBytes = 256;
constexpr std::uint32_t kProfiledBlocks = std::uint32_t{1} << 20;
constexpr std::uint32_t kReportedBlocks = 40;

} // namespace

GuestCode::GuestCode(const X86pMem &memory, imports::ThunkTable &thunks, const GuestOverrides &overrides, bool profile)
    : thunks_(thunks), overrides_(overrides) {
  std::array<char, kReasonBytes> reason{};
  engine_.reset(x86p_jit_engine_create(&memory, kCodeBytes, kCacheBlocks, reason.data(), reason.size()));
  if (!engine_) {
    throw std::runtime_error(std::string("JIT engine: ") + reason.data());
  }
  // Translations run with the host x87 at a Windows thread's control word, so the JIT's inline x87
  // forms (exact only while the guest's word equals the host's) apply to the guest's threads.
  if (x86p_jit_engine_set_host_state(engine_.get(), GuestThread::kX87Control, reason.data(), reason.size()) == 0) {
    throw std::runtime_error(std::string("JIT host state: ") + reason.data());
  }
  x86p_jit_engine_set_intercept(engine_.get(), intercept, this);
  x86p_jit_engine_set_boundary(engine_.get(), boundary, this);
  x86p_jit_engine_set_dispatch(engine_.get(), dispatch, nullptr);
  if (x86p_jit_engine_set_run_stop(engine_.get(), run_stop, reason.data(), reason.size()) == 0) {
    throw std::runtime_error(std::string("JIT run stop: ") + reason.data());
  }
  if (profile && x86p_jit_engine_set_profile(engine_.get(), 1, kProfiledBlocks, reason.data(), reason.size()) == 0) {
    throw std::runtime_error(std::string("JIT profile: ") + reason.data());
  }
}

X86pJitRunStatus GuestCode::run(X86pCpu &cpu, GuestThread &thread, std::uint64_t steps, std::string &reason) {
  std::array<char, kReasonBytes> text{};
  const X86pJitRunStatus status = x86p_jit_engine_run(engine_.get(), &cpu, &thread, steps, text.data(), text.size());
  reason = text.data();
  return status;
}

void GuestCode::report() const {
  const X86pJitProfile *profile = x86p_jit_engine_profile(engine_.get());
  if (profile == nullptr) {
    return;
  }
  std::array<X86pJitProfileEntry, kReportedBlocks> top{};
  const std::uint32_t count = x86p_jit_profile_top(profile, top.data(), kReportedBlocks);
  const std::uint64_t total = x86p_jit_profile_total_hits(profile);
  lucent::info("jit",
               "{} block entries over {} blocks, {} keys dropped",
               total,
               x86p_jit_profile_distinct(profile),
               x86p_jit_profile_dropped_keys(profile));
  for (std::uint32_t i = 0; i < count; ++i) {
    const X86pJitProfileEntry &entry = top.at(i);
    lucent::info("jit",
                 "block {:#010x}: {} entries, {:.2f}%",
                 entry.guest_eip,
                 entry.entries,
                 total == 0 ? 0.0 : 100.0 * static_cast<double>(entry.entries) / static_cast<double>(total));
  }
}

void GuestCode::forget(std::uint32_t address) {
  x86p_jit_engine_invalidate(engine_.get(), address, address + 1);
}

int GuestCode::intercept(const X86pCpu *cpu, void *user, void * /*run_user*/) {
  return static_cast<const GuestCode *>(user)->stops_at(cpu->eip) ? 1 : 0;
}

int GuestCode::boundary(std::uint32_t eip, void *user) {
  return static_cast<const GuestCode *>(user)->stops_at(eip) ? 1 : 0;
}

std::uint32_t GuestCode::run_stop(void *run_user) {
  return static_cast<GuestThread *>(run_user)->return_address();
}

X86pJitDispatchResult GuestCode::dispatch(X86pCpu *cpu, void * /*user*/, void *run_user) {
  return static_cast<GuestThread *>(run_user)->service(*cpu);
}

} // namespace win32guest::process
