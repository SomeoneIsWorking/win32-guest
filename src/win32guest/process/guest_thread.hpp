#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <lucent/log.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace win32guest::process {

class Process;

// One guest thread: its CPU, stack, thread environment block (at FS) and JIT engine. Guest code
// runs only inside call(), which returns when the called function returns to the host.
class GuestThread {
public:
  GuestThread(Process &process, std::uint32_t thread_id);

  // Calls a guest __stdcall function and returns its EAX. A host service may call while the thread
  // is inside another call; the outer call's CPU state is restored on return. Throws std::runtime_error naming the
  // guest address and reason when the run stops for anything but the return, including a call to
  // an unimplemented import; returns early, with EAX unspecified, when the process asks to exit.
  std::uint32_t call(std::uint32_t address, std::span<const std::uint32_t> args);

  [[nodiscard]] std::uint32_t teb() const {
    return teb_;
  }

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
  X86pJitDispatchResult service(X86pCpu &cpu);

  X86pCpu cpu_{};
  Process &process_;
  imports::ThunkTable &thunks_;
  std::unique_ptr<X86pJitEngine, EngineDeleter> engine_;
  lucent::Channel calls_channel_{"imports.calls"};
  std::string stop_reason_; // set by a dispatch that ends the run for an error
  std::uint32_t stack_top_ = 0;
  std::uint32_t teb_ = 0;
};

} // namespace win32guest::process
