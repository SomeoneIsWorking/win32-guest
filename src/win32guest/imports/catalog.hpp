#pragma once

#include "win32guest/abi/guest_call.hpp"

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
  ImportName name;
  Handler handler;
};

// Every host service a process can bind imports to, keyed by module and symbol.
class Catalog {
public:
  // Throws std::logic_error when a module and symbol are registered twice.
  void add(std::span<const Service> services);
  [[nodiscard]] Handler find(ImportName name) const;

private:
  std::map<std::string, Handler, std::less<>> handlers_;
};

} // namespace win32guest::imports
