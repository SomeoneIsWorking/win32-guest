#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/process/guest_overrides.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <cstdint>
#include <memory>
#include <string>

namespace win32guest::process {

class GuestThread;

// The process's one JIT engine. Every guest thread runs through it, one at a time under the guest
// lock; the running thread is the run's user, so translations are shared and a thread switch keeps
// them.
class GuestCode {
public:
  // `profile` counts each block entry, for report(); it turns block chaining off.
  // The JIT stops at every thunk and every override, and the thread's dispatch runs them.
  GuestCode(const X86pMem &memory, imports::ThunkTable &thunks, const GuestOverrides &overrides, bool profile);

  // Runs `thread` from `cpu` for at most `steps` block entries.
  X86pJitRunStatus run(X86pCpu &cpu, GuestThread &thread, std::uint64_t steps, std::string &reason);
  // Drops any translation holding `address`, so a lookup there asks the intercept again.
  void forget(std::uint32_t address);
  // The most entered guest blocks, logged, when the engine profiles.
  void report() const;

private:
  struct EngineDeleter {
    void operator()(X86pJitEngine *engine) const {
      x86p_jit_engine_destroy(engine);
    }
  };

  static int intercept(const X86pCpu *cpu, void *user, void *run_user);
  static int boundary(std::uint32_t eip, void *user);
  static std::uint32_t run_stop(void *run_user);
  static X86pJitDispatchResult dispatch(X86pCpu *cpu, void *user, void *run_user);
  [[nodiscard]] bool stops_at(std::uint32_t eip) const {
    return thunks_.contains(eip) || overrides_.contains(eip);
  }

  imports::ThunkTable &thunks_;
  const GuestOverrides &overrides_;
  std::unique_ptr<X86pJitEngine, EngineDeleter> engine_;
};

} // namespace win32guest::process
