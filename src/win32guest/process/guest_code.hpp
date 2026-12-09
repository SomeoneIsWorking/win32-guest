#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/process/guest_overrides.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace win32guest::process {

class GuestThread;

// The process's one JIT engine. Every guest thread runs through it, one at a time under the guest
// lock; the running thread is the run's user, so translations are shared and a thread switch keeps
// them.
class GuestCode {
public:
  struct Diagnostics {
    // Counts each block entry, for report(); it turns block chaining off.
    bool profile = false;
    // Writes each translation's host range and guest address to /tmp/perf-<pid>.map, where perf
    // reads symbols for anonymous code: a sample in translated code is charged to its guest block.
    bool perf_map = false;
  };
  // The JIT stops at every thunk and every override, and the thread's dispatch runs them.
  GuestCode(const X86pMem &memory,
            imports::ThunkTable &thunks,
            const GuestOverrides &overrides,
            Diagnostics diagnostics);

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

  static void translated(void *user, std::uint32_t guest_eip, const void *host, std::size_t host_bytes);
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
  struct FileCloser {
    void operator()(std::FILE *file) const {
      static_cast<void>(std::fclose(file));
    }
  };
  std::unique_ptr<std::FILE, FileCloser> perf_map_;
};

} // namespace win32guest::process
