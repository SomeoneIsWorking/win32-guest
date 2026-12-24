#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_engine.hpp"
#include "win32guest/process/guest_overrides.hpp"
#include "win32guest/process/guest_thread.hpp"

#include "cpu.h"
#include "jit_engine.h"

#include <lucent/log.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace win32guest::process {

class GuestLock;
class SliceRecording;

// Translated execution. Guest threads run in parallel, so each host thread has a JIT engine of its own
// while it runs guest code; one a finished thread leaves goes to the next, with its translations. The
// running guest thread is the run's user.
class GuestCode final : public GuestEngine {
public:
  struct Diagnostics {
    // Counts each block entry, for report(); it turns block chaining off.
    bool profile = false;
    // Writes each translation's host range and guest address to /tmp/perf-<pid>.map, where perf
    // reads symbols for anonymous code: a sample in translated code is charged to its guest block.
    bool perf_map = false;
  };
  // The JIT stops at every thunk and every override, and the thread's dispatch runs them.
  GuestCode(const memory::AddressSpace &space,
            imports::ThunkTable &thunks,
            const GuestOverrides &overrides,
            GuestLock &lock,
            Diagnostics diagnostics);

  ~GuestCode() override;
  GuestCode(const GuestCode &) = delete;
  GuestCode &operator=(const GuestCode &) = delete;
  GuestCode(GuestCode &&) = delete;
  GuestCode &operator=(GuestCode &&) = delete;

  // A spent run budget is a fixed count of block entries, after which the thread offers its turn only if
  // interrupt() asked since it last did.
  X86pJitRunStatus run(X86pCpu &cpu, GuestThread &thread, std::string &reason) override;
  // Drops any translation holding `address`, so a lookup there asks the intercept again.
  void take_over(std::uint32_t address) override;
  [[nodiscard]] bool takes_native_functions() const override;
  void interrupt() override {
    ++interrupts_;
  }
  // The most entered guest blocks, logged, when the engine profiles.
  void report() const override;

private:
  struct EngineDeleter {
    void operator()(X86pJitEngine *engine) const {
      x86p_jit_engine_destroy(engine);
    }
  };
  using Engine = std::unique_ptr<X86pJitEngine, EngineDeleter>;
  // Every engine made, and those no thread holds.
  struct Pool {
    std::mutex mutex;
    std::vector<Engine> all;
    std::vector<X86pJitEngine *> free;
  };
  class Lease;

  [[nodiscard]] Engine make_engine();
  // The calling host thread's engine, held until the thread ends.
  Lease &lease();

  static void report_profile(const X86pJitProfile &profile);
  static void translated(void *user, std::uint32_t guest_eip, const void *host, std::size_t host_bytes);
  static int intercept(const X86pCpu *cpu, void *user, void *run_user);
  static int boundary(std::uint32_t eip, void *user);
  static int readable(std::uint32_t eip, std::uint32_t bytes, void *user);
  static std::uint32_t run_stop(void *run_user);
  static X86pJitLeafFn leaf(std::uint32_t target, void *user);
  static X86pJitDispatchResult dispatch(X86pCpu *cpu, void *user, void *run_user);
  [[nodiscard]] bool stops_at(std::uint32_t eip) const {
    return thunks_.contains(eip) || overrides_.contains(eip);
  }

  const memory::AddressSpace &space_;
  imports::ThunkTable &thunks_;
  const GuestOverrides &overrides_;
  GuestLock &lock_;
  Diagnostics diagnostics_;
  lucent::Channel calls_channel_{GuestThread::kCallsChannel};
  std::shared_ptr<Pool> pool_ = std::make_shared<Pool>();
  std::atomic<std::uint64_t> interrupts_ = 0;
#if defined(WIN32GUEST_SLICES)
  X86pJitDispatchResult record_call(X86pCpu &cpu, GuestThread &thread);
  std::unique_ptr<SliceRecording> slices_;
#endif
  struct FileCloser {
    void operator()(std::FILE *file) const {
      static_cast<void>(std::fclose(file));
    }
  };
  std::unique_ptr<std::FILE, FileCloser> perf_map_;
};

} // namespace win32guest::process
