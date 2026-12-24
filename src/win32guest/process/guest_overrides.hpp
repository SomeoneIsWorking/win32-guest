#pragma once

#include "win32guest/abi/guest_call.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

struct X86pCpu;

namespace win32guest::process {

class Process;

// Host code that owns a guest function's behaviour from its entry address: the engine stops before the
// address and the thread runs the handler instead of the guest instructions there.
struct GuestOverride {
  // The module the address lies in. An address means a function only in one build of one module, so
  // the process refuses an override whose module is not mapped or does not hold the address; the port
  // names the module whose build it has verified.
  std::string module;
  std::uint32_t address = 0;
  // For the log and a stop reason.
  std::string name;
  // Entered with ESP on the caller's return address, as a host service is. A handler that ends the
  // call sets EAX through call.ret() and the thread returns, popping `stdcall_arguments`; one that
  // continues in guest code sets EIP and ESP and calls call.transfer(). It throws to stop the run.
  std::function<void(abi::GuestCall &call, Process &process)> handler;
  std::uint8_t stdcall_arguments = 0;
};

// Host code a CALL to a guest function runs in place, inside the translated code: for hot functions whose work is all
// in memory and in host calls that are leaves themselves (call_host_leaf). X86pJitLeafFn (x86port's jit_x64.h) is its
// contract; a call it declines runs the guest's own code. Unlike an override it cannot run guest code.
struct NativeFunction {
  using Leaf = int (*)(X86pCpu *cpu);
  std::uint32_t address = 0;
  std::string name;
  Leaf leaf = nullptr;
};

// Bytes in place of the guest's own code, which make it call a native function in the middle of one of its own.
struct CodePatch {
  std::uint32_t address = 0;
  std::vector<std::uint8_t> bytes;
};

// A port's native functions. Only the JIT calls them, and not while it logs or records every host call: a process takes
// all of these or, where the guest's own code must run, none.
struct NativeCode {
  // The module every address lies in, as GuestOverride's.
  std::string module;
  std::vector<NativeFunction> functions;
  std::vector<CodePatch> patches;
};

// The first bytes of an overridden function, as its module has them.
using EntryCode = std::array<std::uint8_t, 16>;

// The process's overrides, by guest address. Filled while the process is built, before any guest code
// runs, so no translation was ever made of an overridden entry.
class GuestOverrides {
public:
  // Throws std::invalid_argument for a second override or native function of one address.
  void add(GuestOverride entry, const EntryCode &code);
  void add(const NativeFunction &function);

  [[nodiscard]] bool contains(std::uint32_t address) const {
    return !by_address_.empty() && by_address_.contains(address);
  }
  // Null where there is none.
  [[nodiscard]] NativeFunction::Leaf native(std::uint32_t address) const {
    const auto found = natives_.find(address);
    return found == natives_.end() ? nullptr : found->second;
  }
  // The override at `address`, counted as a call; null when there is none.
  [[nodiscard]] const GuestOverride *enter(std::uint32_t address);

  // The overridden function's own first bytes, which an engine may have replaced in memory. Throws
  // std::out_of_range when `address` has no override.
  [[nodiscard]] const EntryCode &entry_code(std::uint32_t address) const {
    return by_address_.at(address).code;
  }

  // Run end: one line per override with its call count.
  void report() const;

private:
  struct Entry {
    GuestOverride override_;
    EntryCode code;
    std::uint64_t calls = 0;
  };
  void require_free(std::uint32_t address) const;
  std::unordered_map<std::uint32_t, Entry> by_address_;
  std::unordered_map<std::uint32_t, NativeFunction::Leaf> natives_;
};

} // namespace win32guest::process
