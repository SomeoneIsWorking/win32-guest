#pragma once

#include "win32guest/abi/guest_call.hpp"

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
  constexpr Service(ImportName name, Handler handler, std::uint8_t stdcall_arguments, bool unlocked = false)
      : name(name), handler(handler), stdcall_arguments(stdcall_arguments), unlocked(unlocked) {}
  ImportName name;
  Handler handler;
  std::uint8_t stdcall_arguments;
  bool unlocked;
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
