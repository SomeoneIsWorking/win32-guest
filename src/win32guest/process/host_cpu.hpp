#pragma once

#include <sys/types.h>

#include <array>
#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace win32guest::process {

class GuestLock;
class GuestThread;

// FXSAVE's image: the x87, MMX and SSE state.
struct alignas(16) FloatingState {
  static constexpr std::size_t kX87Control = 0;
  static constexpr std::size_t kX87Tags = 4;
  static constexpr std::size_t kMxcsr = 24;
  std::array<std::uint8_t, 512> bytes{};
};

// One host thread's guest CPU while the host processor runs guest code: what host_cpu_entry.S loads
// on the way in and stores on the way out, at the offsets that file names. GS holds its address for
// the thread's life, which the host's own code never uses.
struct alignas(64) HostCpuState {
  std::array<std::uint32_t, 8> reg{}; // in X86pReg order
  std::uint32_t eip = 0;
  std::uint32_t eflags = 0;
  std::uint64_t host_stack = 0;
  std::uint64_t host_thread_pointer = 0;
  HostCpuState *self = this;
  FloatingState floating;
  std::uint32_t teb_selector = 0;
  std::uint32_t reserved = 0;
  // The signal stack's first byte: a handler not on it runs on a thread that only inherited GS.
  std::uint64_t signal_stack = 0;

  // The signal that stopped guest code, 0 when it left through a thunk.
  int stop_signal = 0;
  int stop_code = 0;
  std::uint64_t stop_address = 0;
  // The guest thread running, and the lock its host services take.
  GuestThread *thread = nullptr;
  GuestLock *lock = nullptr;
  // Both change only under the guest lock: the host thread while it is in guest code, else 0, and
  // whether it is asked to offer its turn.
  std::atomic<pid_t> running = 0;
  std::atomic<bool> interrupted = false;
  std::vector<std::byte> signal_stack_bytes;
};
static_assert(offsetof(HostCpuState, eip) == 32 && offsetof(HostCpuState, eflags) == 36 &&
              offsetof(HostCpuState, host_stack) == 40 && offsetof(HostCpuState, host_thread_pointer) == 48 &&
              offsetof(HostCpuState, self) == 56 && offsetof(HostCpuState, floating) == 64 &&
              offsetof(HostCpuState, teb_selector) == 576 && offsetof(HostCpuState, signal_stack) == 584);

} // namespace win32guest::process

extern "C" {
// Runs guest code from the state until it reaches the gate, or a signal handler stops it.
void win32guest_host_cpu_enter(win32guest::process::HostCpuState *state);
// Where the gate's far jump lands. Only guest code goes there.
void win32guest_host_cpu_leave();
// Where a signal handler that saved the guest state sends the thread.
void win32guest_host_cpu_resume_host();
// The signal handler to install, and the C++ handler it calls with the host's thread pointer in place.
void win32guest_host_cpu_signal(int signal, siginfo_t *info, void *context);
void win32guest_host_cpu_on_signal(int signal,
                                   siginfo_t *info,
                                   void *context,
                                   win32guest::process::HostCpuState *state);
}
