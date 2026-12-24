#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_overrides.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <lucent/log.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

namespace win32guest::process {

// The return addresses up the EBP chain from `frame`, for a report; frame-pointer-less code ends it
// early.
std::string frame_chain(const memory::AddressSpace &memory, std::uint32_t frame);

class Process;

// One guest thread: its CPU, stack and thread environment block (at FS). Guest code runs only
// inside call(), through the process's GuestEngine, while the caller holds the guest lock; a spent
// run budget yields the lock to the other guest threads.
class GuestThread {
public:
  // A thread's stack unless CreateThread asks for more.
  static constexpr std::uint32_t kDefaultStackBytes = 1U << 20U;
  // The x87 control word Windows starts an x86 thread with: 53-bit precision, every exception masked.
  static constexpr std::uint16_t kX87Control = 0x027f;

  // The log channel naming each import call.
  static constexpr const char *kCallsChannel = "imports.calls";

  struct Shape {
    std::uint32_t id;
    std::uint32_t stack_bytes;
  };
  GuestThread(Process &process, Shape shape);
  // Releases the stack and TEB.
  ~GuestThread();
  GuestThread(const GuestThread &) = delete;
  GuestThread &operator=(const GuestThread &) = delete;
  GuestThread(GuestThread &&) = delete;
  GuestThread &operator=(GuestThread &&) = delete;

  // Calls a guest __stdcall function and returns its EAX. A host service may call while the thread
  // is inside another call; the outer call's CPU state is restored on return. Throws std::runtime_error naming the
  // guest address and reason when the run stops for anything but the return, including a call to
  // an unimplemented import; returns early, with EAX unspecified, when the process or the thread
  // asks to exit.
  std::uint32_t call(std::uint32_t address, std::span<const std::uint32_t> args);
  // A guest __thiscall member function: call() with `self` in ECX.
  std::uint32_t call_member(std::uint32_t address, std::uint32_t self, std::span<const std::uint32_t> args);

  // Guest stack below ESP holding a structure a service passes by address to call(); ESP is
  // restored when the block ends, before the service returns.
  class StackBlock {
  public:
    StackBlock(GuestThread &thread, std::span<const std::uint8_t> bytes);
    ~StackBlock();
    StackBlock(const StackBlock &) = delete;
    StackBlock &operator=(const StackBlock &) = delete;
    StackBlock(StackBlock &&) = delete;
    StackBlock &operator=(StackBlock &&) = delete;

    [[nodiscard]] std::uint32_t address() const {
      return address_;
    }

  private:
    GuestThread &thread_;
    std::uint32_t reserved_;
    std::uint32_t address_;
  };

  // Lets the other guest threads run, then waits while this one is suspended; false when the process
  // exits. The caller holds the guest lock.
  bool offer_turn();

  // The thread whose call() runs with `cpu`.
  [[nodiscard]] static GuestThread &running(X86pCpu &cpu) {
    return *reinterpret_cast<Registers &>(cpu).thread;
  }
  [[nodiscard]] Process &process() const {
    return process_;
  }

  [[nodiscard]] std::uint32_t teb() const {
    return teb_;
  }
  [[nodiscard]] std::uint32_t id() const {
    return id_;
  }
  // Where a run of this thread ends: the address call() returns to the host through.
  [[nodiscard]] std::uint32_t return_address() const {
    return thunks_.return_address();
  }
  // ExitThread: every call() on this thread returns, and the thread ends with `code`.
  void request_exit(std::uint32_t code) {
    exit_code_ = code;
  }
  [[nodiscard]] bool exiting() const {
    return exit_code_.has_value();
  }
  // The ExitThread code, cleared so thread detach can still call into the guest.
  std::optional<std::uint32_t> take_exit() {
    return std::exchange(exit_code_, std::nullopt);
  }
  // The engine's dispatch for this thread, called without the guest lock: the host service at a thunk, or the
  // end of a call. It takes the lock for all but unlocked services.
  X86pJitDispatchResult service(X86pCpu &cpu);
  // The dispatch at an overridden address: the handler, then the return unless it transferred.
  X86pJitDispatchResult run_override(const GuestOverride &entry, X86pCpu &cpu);

private:
  // call() and call_member(): ECX holds `self` when there is one.
  std::uint32_t run_call(std::uint32_t address, std::optional<std::uint32_t> self, std::span<const std::uint32_t> args);

  // A leaf is given only the CPU, and finds the thread behind it.
  struct Registers {
    X86pCpu cpu;
    GuestThread *thread;
  };
  static_assert(std::is_standard_layout_v<Registers> && offsetof(Registers, cpu) == 0);

  Registers registers_{.cpu = {}, .thread = this};
  X86pCpu &cpu_ = registers_.cpu;
  Process &process_;
  imports::ThunkTable &thunks_;
  lucent::Channel calls_channel_{kCallsChannel};
  std::string stop_reason_; // set by a dispatch that ends the run for an error
  std::uint32_t stack_base_ = 0;
  std::uint32_t stack_top_ = 0;
  std::uint32_t teb_ = 0;
  std::uint32_t id_;
  std::optional<std::uint32_t> exit_code_;
};

} // namespace win32guest::process
