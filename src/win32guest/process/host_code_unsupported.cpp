#include "win32guest/process/guest_engine.hpp"

#include <stdexcept>

namespace win32guest::process {

std::unique_ptr<GuestEngine>
make_host_code(memory::AddressSpace & /*space*/, const imports::ThunkTable & /*thunks*/, GuestLock & /*lock*/) {
  throw std::runtime_error("running guest code on the host CPU is supported on Linux x86-64 only");
}

} // namespace win32guest::process
