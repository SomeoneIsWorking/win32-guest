#include "win32guest/process/guest_code.hpp"

#include "win32guest/process/guest_thread.hpp"

#include <array>
#include <stdexcept>

namespace win32guest::process {
namespace {

constexpr std::size_t kCodeBytes = std::size_t{512} << 20;
constexpr std::size_t kCacheBlocks = std::size_t{1} << 21;
constexpr std::size_t kReasonBytes = 256;

} // namespace

GuestCode::GuestCode(const X86pMem &memory, imports::ThunkTable &thunks) : thunks_(thunks) {
  std::array<char, kReasonBytes> reason{};
  engine_.reset(x86p_jit_engine_create(&memory, kCodeBytes, kCacheBlocks, reason.data(), reason.size()));
  if (!engine_) {
    throw std::runtime_error(std::string("JIT engine: ") + reason.data());
  }
  x86p_jit_engine_set_intercept(engine_.get(), intercept, &thunks_);
  x86p_jit_engine_set_boundary(engine_.get(), boundary, &thunks_);
  x86p_jit_engine_set_dispatch(engine_.get(), dispatch, nullptr);
  if (x86p_jit_engine_set_run_stop(engine_.get(), run_stop, reason.data(), reason.size()) == 0) {
    throw std::runtime_error(std::string("JIT run stop: ") + reason.data());
  }
}

X86pJitRunStatus GuestCode::run(X86pCpu &cpu, GuestThread &thread, std::uint64_t steps, std::string &reason) {
  std::array<char, kReasonBytes> text{};
  const X86pJitRunStatus status = x86p_jit_engine_run(engine_.get(), &cpu, &thread, steps, text.data(), text.size());
  reason = text.data();
  return status;
}

int GuestCode::intercept(const X86pCpu *cpu, void *user, void * /*run_user*/) {
  return static_cast<imports::ThunkTable *>(user)->contains(cpu->eip) ? 1 : 0;
}

int GuestCode::boundary(std::uint32_t eip, void *user) {
  return static_cast<imports::ThunkTable *>(user)->contains(eip) ? 1 : 0;
}

std::uint32_t GuestCode::run_stop(void *run_user) {
  return static_cast<GuestThread *>(run_user)->return_address();
}

X86pJitDispatchResult GuestCode::dispatch(X86pCpu *cpu, void * /*user*/, void *run_user) {
  return static_cast<GuestThread *>(run_user)->service(*cpu);
}

} // namespace win32guest::process
