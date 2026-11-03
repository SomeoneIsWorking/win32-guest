#include "win32guest/d3d9/bridge.hpp"

#include <cstdlib>
#include <format>
#include <stdexcept>

namespace win32guest::d3d9 {

// DXVK native takes its window system from the environment; SDL3 is the one built.
Bridge::Bridge() {
  setenv("DXVK_WSI_DRIVER", "SDL3", 1);
}

std::uint32_t Bridge::guest(process::Process &process, void *host, std::span<const imports::Service> slots) {
  if (host == nullptr) {
    return 0;
  }
  return proxies_.proxy(process.memory(), host, vtables_.vtable(process.memory(), process.thunks(), slots));
}

void *Bridge::host(std::uint32_t object) const {
  if (object == 0) {
    return nullptr;
  }
  void *const found = proxies_.host(object);
  if (found == nullptr) {
    throw std::runtime_error(std::format("{:#010x} is no Direct3D 9 object", object));
  }
  return found;
}

} // namespace win32guest::d3d9
