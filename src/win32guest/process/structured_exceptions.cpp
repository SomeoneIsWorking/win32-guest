#include "win32guest/process/structured_exceptions.hpp"

#include "win32guest/process/process.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <vector>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kEndOfChain = 0xffffffff;
constexpr std::uint32_t kStatusUnwind = 0xc0000027;
// EXCEPTION_DISPOSITION.
constexpr std::uint32_t kContinueExecution = 0;
constexpr std::uint32_t kContinueSearch = 1;
// EXCEPTION_RECORD: code, flags, nested record, address, parameter count, 15 parameters.
constexpr std::uint32_t kRecordBytes = 0x50;
constexpr std::uint32_t kRecordFlags = 0x04;
constexpr std::uint32_t kRecordAddress = 0x0c;
constexpr std::uint32_t kRecordParameterCount = 0x10;
constexpr std::uint32_t kRecordParameters = 0x14;
constexpr std::size_t kMaximumParameters = 15;
// CONTEXT, CONTEXT_FULL (control, integer and segment registers).
constexpr std::uint32_t kContextBytes = 0x2cc;
constexpr std::uint32_t kContextFull = 0x00010007;
constexpr std::uint32_t kContextFlags = 0x00;
constexpr std::uint32_t kContextSegGs = 0x8c;
constexpr std::uint32_t kContextSegFs = 0x90;
constexpr std::uint32_t kContextSegEs = 0x94;
constexpr std::uint32_t kContextSegDs = 0x98;
constexpr std::uint32_t kContextEdi = 0x9c;
constexpr std::uint32_t kContextEbp = 0xb4;
constexpr std::uint32_t kContextEip = 0xb8;
constexpr std::uint32_t kContextSegCs = 0xbc;
constexpr std::uint32_t kContextEflags = 0xc0;
constexpr std::uint32_t kContextEsp = 0xc4;
constexpr std::uint32_t kContextSegSs = 0xc8;
// CONTEXT stores Edi, Esi, Ebx, Edx, Ecx, Eax from kContextEdi upward.
constexpr std::array<X86pReg, 6> kContextIntegers{kX86pEdi, kX86pEsi, kX86pEbx, kX86pEdx, kX86pEcx, kX86pEax};
// Handler arguments: record, frame, context, dispatcher context; the return address below them.
constexpr std::uint32_t kHandlerFrameBytes = 20;
// TEB: the exception chain head and the stack bounds.
constexpr std::uint32_t kTebExceptionList = 0x00;
constexpr std::uint32_t kTebStackBase = 0x04;
constexpr std::uint32_t kTebStackLimit = 0x08;
constexpr std::uint32_t kStackAlignment = 16;

std::uint32_t align_down(std::uint32_t address) {
  return address / kStackAlignment * kStackAlignment;
}

} // namespace

void StructuredExceptions::raise(X86pCpu &cpu, const Exception &exception, const X86pCpu &resume) {
  const std::uint32_t context = align_down(cpu.reg[kX86pEsp] - kContextBytes);
  const std::uint32_t record = write_record(context - kRecordBytes, exception);
  write_context(context, resume);
  const auto head = process_.memory().read32(cpu.fs_base + kTebExceptionList);
  if (!head) {
    throw std::runtime_error("the TEB is unmapped");
  }
  dispatch_from(cpu, *head, record, context);
}

void StructuredExceptions::handler_returned(X86pCpu &cpu) {
  const memory::AddressSpace &space = process_.memory();
  const std::uint32_t args = cpu.reg[kX86pEsp];
  const auto record = space.read32(args);
  const auto frame = space.read32(args + 4);
  const auto context = space.read32(args + 8);
  if (!record || !frame || !context) {
    throw std::runtime_error("an exception handler returned with its arguments unmapped");
  }
  const std::uint32_t disposition = cpu.reg[kX86pEax];
  if (disposition == kContinueSearch) {
    const auto next = space.read32(*frame);
    if (!next) {
      throw std::runtime_error(std::format("exception frame {:#010x} is unmapped", *frame));
    }
    dispatch_from(cpu, *next, *record, *context);
    return;
  }
  if (disposition != kContinueExecution) {
    throw std::runtime_error(std::format("exception disposition {} is not implemented", disposition));
  }
  const auto flags = space.read32(*record + kRecordFlags);
  if (!flags || (*flags & kNoncontinuable) != 0) {
    throw std::runtime_error("a handler continued a noncontinuable exception");
  }
  read_context(*context, cpu);
}

void StructuredExceptions::unwind(GuestThread &thread, X86pCpu &cpu, std::uint32_t target_frame, std::uint32_t record) {
  const memory::AddressSpace &space = process_.memory();
  const std::uint32_t caller_esp = cpu.reg[kX86pEsp];
  const std::uint32_t context = align_down(caller_esp - kContextBytes);
  write_context(context, cpu);
  std::uint32_t scratch = context;
  if (record == 0) {
    record = write_record(context - kRecordBytes, {kStatusUnwind, 0, cpu.eip, {}});
    scratch = record;
  }
  const auto flags = space.read32(record + kRecordFlags);
  if (!flags || !space.write32(record + kRecordFlags, *flags | kUnwinding | (target_frame == 0 ? kExitUnwind : 0))) {
    throw std::runtime_error(std::format("RtlUnwind exception record {:#010x} is unmapped", record));
  }
  cpu.reg[kX86pEsp] = scratch;
  for (;;) {
    const auto frame = space.read32(cpu.fs_base + kTebExceptionList);
    if (!frame) {
      throw std::runtime_error("the TEB is unmapped");
    }
    if (*frame == kEndOfChain || *frame == target_frame) {
      break;
    }
    if ((target_frame != 0 && target_frame < *frame) || !frame_valid(cpu, *frame)) {
      throw std::runtime_error(std::format("RtlUnwind to {:#010x} met frame {:#010x}", target_frame, *frame));
    }
    const auto next = space.read32(*frame);
    const auto handler = space.read32(*frame + 4);
    if (!next || !handler) {
      throw std::runtime_error(std::format("exception frame {:#010x} is unmapped", *frame));
    }
    const std::array<std::uint32_t, 4> args{record, *frame, context, 0};
    const std::uint32_t disposition = thread.call(*handler, args);
    if (process_.exit_requested() || thread.exiting()) {
      break;
    }
    if (disposition != kContinueSearch) {
      throw std::runtime_error(std::format("unwind disposition {} is not implemented", disposition));
    }
    if (!space.write32(cpu.fs_base + kTebExceptionList, *next)) {
      throw std::runtime_error("the TEB is unmapped");
    }
  }
  cpu.reg[kX86pEsp] = caller_esp;
}

void StructuredExceptions::dispatch_from(X86pCpu &cpu,
                                         std::uint32_t frame,
                                         std::uint32_t record,
                                         std::uint32_t context) {
  const memory::AddressSpace &space = process_.memory();
  if (frame == kEndOfChain || !frame_valid(cpu, frame)) {
    const auto code = space.read32(record);
    const auto address = space.read32(record + kRecordAddress);
    throw std::runtime_error(std::format(
        "unhandled exception {:#010x} at {:#010x} (frame {:#010x})", code.value_or(0), address.value_or(0), frame));
  }
  const auto handler = space.read32(frame + 4);
  const std::uint32_t esp = record - kHandlerFrameBytes;
  const std::array<std::uint32_t, 5> words{process_.thunks().handler_return_address(), record, frame, context, 0};
  for (std::size_t i = 0; i < words.size(); ++i) {
    if (!space.write32(esp + static_cast<std::uint32_t>(i * 4), words.at(i))) {
      throw std::runtime_error("guest stack overflow dispatching an exception");
    }
  }
  if (!handler) {
    throw std::runtime_error(std::format("exception frame {:#010x} is unmapped", frame));
  }
  cpu.reg[kX86pEsp] = esp;
  cpu.eip = *handler;
}

bool StructuredExceptions::frame_valid(const X86pCpu &cpu, std::uint32_t frame) const {
  const memory::AddressSpace &space = process_.memory();
  const auto base = space.read32(cpu.fs_base + kTebStackBase);
  const auto limit = space.read32(cpu.fs_base + kTebStackLimit);
  return base && limit && frame % 4 == 0 && frame >= *limit && frame <= *base - 8;
}

void StructuredExceptions::write_context(std::uint32_t address, const X86pCpu &state) const {
  const memory::AddressSpace &space = process_.memory();
  const std::vector<std::uint8_t> zeros(kContextBytes, 0);
  bool written = space.write(address, zeros);
  const std::array<std::pair<std::uint32_t, std::uint32_t>, 11> fields{{
      {kContextFlags, kContextFull},
      {kContextSegGs, state.seg[kX86pSegGs]},
      {kContextSegFs, state.seg[kX86pSegFs]},
      {kContextSegEs, state.seg[kX86pSegEs]},
      {kContextSegDs, state.seg[kX86pSegDs]},
      {kContextEbp, state.reg[kX86pEbp]},
      {kContextEip, state.eip},
      {kContextSegCs, state.seg[kX86pSegCs]},
      {kContextEflags, x86p_cpu_eflags(&state)},
      {kContextEsp, state.reg[kX86pEsp]},
      {kContextSegSs, state.seg[kX86pSegSs]},
  }};
  for (const auto &[offset, value] : fields) {
    written = written && space.write32(address + offset, value);
  }
  for (std::size_t i = 0; i < kContextIntegers.size(); ++i) {
    written = written && space.write32(address + kContextEdi + static_cast<std::uint32_t>(i * 4),
                                       state.reg[kContextIntegers.at(i)]);
  }
  if (!written) {
    throw std::runtime_error("guest stack overflow writing an exception CONTEXT");
  }
}

void StructuredExceptions::read_context(std::uint32_t address, X86pCpu &state) const {
  const memory::AddressSpace &space = process_.memory();
  const auto read = [&](std::uint32_t offset) {
    const auto value = space.read32(address + offset);
    if (!value) {
      throw std::runtime_error(std::format("exception CONTEXT at {:#010x} is unmapped", address));
    }
    return *value;
  };
  for (std::size_t i = 0; i < kContextIntegers.size(); ++i) {
    state.reg[kContextIntegers.at(i)] = read(kContextEdi + static_cast<std::uint32_t>(i * 4));
  }
  state.reg[kX86pEbp] = read(kContextEbp);
  state.reg[kX86pEsp] = read(kContextEsp);
  state.eip = read(kContextEip);
  x86p_cpu_set_eflags(&state, read(kContextEflags));
}

std::uint32_t StructuredExceptions::write_record(std::uint32_t address, const Exception &exception) const {
  const memory::AddressSpace &space = process_.memory();
  const std::size_t count = std::min(exception.information.size(), kMaximumParameters);
  const std::vector<std::uint8_t> zeros(kRecordBytes, 0);
  bool written = space.write(address, zeros) && space.write32(address, exception.code) &&
                 space.write32(address + kRecordFlags, exception.flags) &&
                 space.write32(address + kRecordAddress, exception.address) &&
                 space.write32(address + kRecordParameterCount, static_cast<std::uint32_t>(count));
  for (std::size_t i = 0; i < count; ++i) {
    written = written &&
              space.write32(address + kRecordParameters + static_cast<std::uint32_t>(i * 4), exception.information[i]);
  }
  if (!written) {
    throw std::runtime_error("guest stack overflow writing an EXCEPTION_RECORD");
  }
  return address;
}

} // namespace win32guest::process
