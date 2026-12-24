#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <cstdint>
#include <memory>
#include <string>

namespace win32guest::process {

class GuestLock;
class GuestThread;

// What executes guest instructions.
enum class Execution : std::uint8_t {
  kTranslated, // x86port's JIT (GuestCode)
  kHostCpu,    // the host processor itself, in 32-bit mode (HostCode); Linux x86-64 only
};

// Runs guest threads: guest code in parallel, as on Windows, and only services and overrides in turns, under the guest
// lock. Whatever executes the instructions, an engine stops at every import thunk and every override and has the
// thread's service() run them.
class GuestEngine {
public:
  GuestEngine() = default;
  virtual ~GuestEngine() = default;
  GuestEngine(const GuestEngine &) = delete;
  GuestEngine &operator=(const GuestEngine &) = delete;
  GuestEngine(GuestEngine &&) = delete;
  GuestEngine &operator=(GuestEngine &&) = delete;

  // Runs `thread` from `cpu` on its host thread, with the guest lock held on entry and return: kX86pRunIntercept when a
  // dispatch unwound the run, kX86pRunBudget when the thread should offer its turn, anything else a stop that `reason`
  // explains.
  virtual X86pJitRunStatus run(X86pCpu &cpu, GuestThread &thread, std::string &reason) = 0;
  // Host code takes over the mapped guest function at `address`, before any guest code runs. Throws
  // std::invalid_argument when this engine cannot stop there.
  virtual void take_over(std::uint32_t address) = 0;
  // Whether a CALL to a native function's address runs it (NativeCode).
  [[nodiscard]] virtual bool takes_native_functions() const {
    return false;
  }
  // Every thread now in guest code soon offers its turn, so one that must end or wait does. The caller
  // holds the guest lock.
  virtual void interrupt() = 0;
  // Run end: what the engine measured, logged.
  virtual void report() const = 0;
};

// The host-CPU engine; `space` must be placed at AddressSpace::Placement::kIdentity. Throws
// std::runtime_error where the host cannot run 32-bit guest code directly.
std::unique_ptr<GuestEngine>
make_host_code(memory::AddressSpace &space, const imports::ThunkTable &thunks, GuestLock &lock);

} // namespace win32guest::process
