#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/guest_thread.hpp"
#include "win32guest/process/process.hpp"

#include "cpu.h"

#include <cstdint>
#include <exception>

namespace win32guest::process {

// An unlocked handler as the leaf translated code calls in place of the guest's CALL (imports::Leaf). A handler that
// throws is declined, and runs again in GuestThread::service, which reports the failure.
template <imports::Handler Handle, std::uint8_t Arguments> int handler_leaf(X86pCpu *cpu) {
  Process &process = GuestThread::running(*cpu).process();
  abi::GuestCall call(*cpu, process.memory());
  try {
    Handle(call, process);
  } catch (const std::exception &) {
    return 0;
  }
  cpu->reg[kX86pEsp] += 4 + std::uint32_t{Arguments} * 4;
  return 1;
}

// A service whose handler needs no guest lock, never transfers, never runs guest code, and throws only before its
// first effect.
template <imports::Handler Handle, std::uint8_t Arguments>
constexpr imports::Service unlocked_service(imports::ImportName name) {
  return {name, Handle, Arguments, true, &handler_leaf<Handle, Arguments>};
}

// The host function whose address is in EIP, for a native function (NativeFunction) that calls one: its arguments and a
// return address are on the stack, as X86pJitLeafFn has them. Declined where it has no leaf.
inline int call_host_leaf(X86pCpu *cpu) {
  const imports::Thunk *const thunk = GuestThread::running(*cpu).process().thunks().at(cpu->eip);
  return thunk == nullptr || thunk->service == nullptr || thunk->service->leaf == nullptr ? 0
                                                                                          : thunk->service->leaf(cpu);
}

} // namespace win32guest::process
