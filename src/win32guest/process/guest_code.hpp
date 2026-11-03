#pragma once

#include "win32guest/imports/thunk_table.hpp"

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
  GuestCode(const X86pMem &memory, imports::ThunkTable &thunks, bool profile);

  // Runs `thread` from `cpu` for at most `steps` block entries.
  X86pJitRunStatus run(X86pCpu &cpu, GuestThread &thread, std::uint64_t steps, std::string &reason);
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

  imports::ThunkTable &thunks_;
  std::unique_ptr<X86pJitEngine, EngineDeleter> engine_;
};

} // namespace win32guest::process
