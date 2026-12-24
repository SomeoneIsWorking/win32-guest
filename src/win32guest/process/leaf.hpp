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

} // namespace win32guest::process
