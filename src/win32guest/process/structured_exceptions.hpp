#pragma once

#include "cpu.h"

#include <cstdint>
#include <span>

namespace win32guest::process {

class GuestThread;
class Process;

// x86 structured exception handling over the guest's FS:[0] chain of EXCEPTION_REGISTRATION_RECORDs,
// as ntdll does it. A dispatch keeps its state on the guest stack: each handler is entered with the
// EXCEPTION_RECORD, the frame, the CONTEXT and the thunk table's handler return address, so a
// handler that resumes in an __except block leaves nothing behind on the host.
class StructuredExceptions {
public:
  // EXCEPTION_RECORD.ExceptionFlags.
  static constexpr std::uint32_t kNoncontinuable = 0x1;
  static constexpr std::uint32_t kUnwinding = 0x2;
  static constexpr std::uint32_t kExitUnwind = 0x4;

  struct Exception {
    std::uint32_t code;
    std::uint32_t flags;
    std::uint32_t address;
    std::span<const std::uint32_t> information; // at most 15 words
  };

  explicit StructuredExceptions(Process &process) : process_(process) {}

  // Raises `exception` on `cpu`'s thread; `resume` is the state ExceptionContinueExecution
  // returns to. `cpu` is left entering the first handler.
  void raise(X86pCpu &cpu, const Exception &exception, const X86pCpu &resume);
  // A handler returned to the handler return address: continue the search, resume, or fail.
  void handler_returned(X86pCpu &cpu);
  // RtlUnwind: calls, with the unwinding flag, the handler of every frame above `target_frame`
  // (every frame when it is 0), removing each from the chain. `record` is the caller's
  // EXCEPTION_RECORD, or 0 for one made here.
  void unwind(GuestThread &thread, X86pCpu &cpu, std::uint32_t target_frame, std::uint32_t record);

private:
  // Enters the handler of `frame`, or fails the thread when the chain ends there.
  void dispatch_from(X86pCpu &cpu, std::uint32_t frame, std::uint32_t record, std::uint32_t context);
  [[nodiscard]] bool frame_valid(const X86pCpu &cpu, std::uint32_t frame) const;
  void write_context(std::uint32_t address, const X86pCpu &state) const;
  void read_context(std::uint32_t address, X86pCpu &state) const;
  std::uint32_t write_record(std::uint32_t address, const Exception &exception) const;

  Process &process_;
};

} // namespace win32guest::process
