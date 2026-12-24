#pragma once

#include "win32guest/com/guest_vtables.hpp"
#include "win32guest/com/host_proxies.hpp"
#include "win32guest/d3d9/device_states.hpp"
#include "win32guest/d3d9/frame_capture.hpp"
#include "win32guest/d3d9/frame_overlay.hpp"
#include "win32guest/d3d9/locked_memory.hpp"
#include "win32guest/d3d9/overwriting_draw.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/host_extension.hpp"
#include "win32guest/process/process.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace win32guest::d3d9 {

// The guest's Direct3D 9 over DXVK: each DXVK object the guest holds is a guest proxy whose vtable is
// the slot table of its interface. Every method runs on the host object behind the proxy.
class Bridge final : public process::HostExtension {
public:
  Bridge();

  // The proxy of a host object of the interface `slots` describes; 0 for null.
  std::uint32_t guest(process::Process &process, void *host, std::span<const imports::Service> slots);
  // The same for an object the guest has just created. The last object at its address may have gone without the
  // guest's Release saying so: a texture's surface answers the texture's count, and goes with the texture.
  std::uint32_t created(process::Process &process, void *host, std::span<const imports::Service> slots) {
    states_.released();
    proxies_.forget_host(host);
    return guest(process, host, slots);
  }
  // The host object behind a guest interface pointer; null for 0. Throws std::runtime_error when the
  // pointer is no live proxy.
  [[nodiscard]] void *host(std::uint32_t object) const {
    if (object == 0) {
      return nullptr;
    }
    void *const found = proxies_.host(object);
    if (found == nullptr) {
      no_object(object);
    }
    return found;
  }
  // The guest released the host object's last reference.
  void released(std::uint32_t object) {
    states_.released();
    proxies_.forget(object);
  }
  // The guest blocks standing for DXVK's locked memory.
  LockedMemory &locks() {
    return locks_;
  }
  // The states the guest's device is known to have, which spare a host-owned guest function the calls that repeat one.
  DeviceStates &states() {
    return states_;
  }
  // What the guest presents, for host tools.
  FrameCapture &frames() {
    return frames_;
  }
  // A graphics chip that draws in tiles first reads the target's old colours back, so before a draw that replaces them
  // all the target is cleared, which spares the reading. For a port to choose, before the guest runs: it helps only
  // such chips.
  void clear_what_is_overwritten() {
    clears_overwritten_ = true;
  }
  // Clears the target if the draw about to be made with the device's state replaces all of it and the port chose so.
  // For host code standing in for a guest function that has the triangles in memory; a draw from the guest's memory
  // asks itself.
  void clear_if_overwritten(IDirect3DDevice9 &device, const DrawnTriangles &triangles) const {
    if (clears_overwritten_ && overwrites_target(device, triangles)) {
      device.Clear(0, nullptr, D3DCLEAR_TARGET, 0, 0.0F, 0);
    }
  }
  // What the port draws over the guest's frames; set before the guest runs, null for nothing.
  void set_overlay(std::shared_ptr<FrameOverlay> overlay) {
    overlay_ = std::move(overlay);
  }
  [[nodiscard]] FrameOverlay *overlay() const {
    return overlay_.get();
  }

private:
  [[noreturn]] static void no_object(std::uint32_t object);

  com::GuestVtables vtables_;
  com::HostProxies proxies_;
  LockedMemory locks_;
  DeviceStates states_;
  FrameCapture frames_;
  std::shared_ptr<FrameOverlay> overlay_;
  bool clears_overwritten_ = false;
};

// The d3d9.dll exports and every interface method with a handler.
void add_d3d9_services(imports::Catalog &catalog);

} // namespace win32guest::d3d9
