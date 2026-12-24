#pragma once

#include "win32guest/abi/guest_call.hpp"

#include "cpu.h"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace win32guest::process {
class Process;
} // namespace win32guest::process

namespace win32guest::imports {

// A host implementation of one guest import. It reads its arguments and returns through `call`.
using Handler = void (*)(abi::GuestCall &call, process::Process &process);

// Completes a call to an import from inside the translated code that makes it, for the calls too frequent to leave it:
// entered as the import would be, it returns non-zero having popped the return address and arguments and set EAX, or 0
// having changed nothing, and the handler then runs. It holds no guest lock, never throws and never runs guest code
// (x86port's X86pJitLeafFn).
using Leaf = int (*)(X86pCpu *cpu);

struct ImportName {
  std::string_view dll;
  std::string_view symbol; // "#<ordinal>" for an import by ordinal
};

// "module.dll!Symbol", with the module in its canonical key form.
std::string import_key(ImportName name);

struct Service {
  // `stdcall_arguments` dwords are popped on return; 0 for a function with none, or for __cdecl.
  // `unlocked`: the handler runs without the guest lock, so it touches no process state but guest memory and
  // what guards itself.
  // `leaf`: null for a service every call to which leaves the translated code; process::unlocked_service() makes one.
  constexpr Service(
      ImportName name, Handler handler, std::uint8_t stdcall_arguments, bool unlocked = false, Leaf leaf = nullptr)
      : name(name), handler(handler), stdcall_arguments(stdcall_arguments), unlocked(unlocked), leaf(leaf) {}
  ImportName name;
  Handler handler;
  std::uint8_t stdcall_arguments;
  bool unlocked;
  Leaf leaf;
};

// Every host service a process can bind imports to, keyed by module and symbol.
class Catalog {
public:
  // Throws std::logic_error when a module and symbol are registered twice.
  void add(std::span<const Service> services);
  // The slots of a COM vtable that have a handler; the rest stay unimplemented.
  void add_slots(std::span<const Service> slots);
  // The service for an import; null when none is registered.
  [[nodiscard]] const Service *find(ImportName name) const;
  // Whether any service of the module is registered.
  [[nodiscard]] bool provides(std::string_view dll) const;

private:
  std::map<std::string, Service, std::less<>> services_;
};

} // namespace win32guest::imports
