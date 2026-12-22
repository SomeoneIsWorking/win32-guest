#pragma once

#include "win32guest/abi/guest_call.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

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

// The first bytes of an overridden function, as its module has them.
using EntryCode = std::array<std::uint8_t, 16>;

// The process's overrides, by guest address. Filled while the process is built, before any guest code
// runs, so no translation was ever made of an overridden entry.
class GuestOverrides {
public:
  // Throws std::invalid_argument for a second override of one address.
  void add(GuestOverride entry, const EntryCode &code);

  [[nodiscard]] bool contains(std::uint32_t address) const {
    return !by_address_.empty() && by_address_.contains(address);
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
  std::unordered_map<std::uint32_t, Entry> by_address_;
};

} // namespace win32guest::process
