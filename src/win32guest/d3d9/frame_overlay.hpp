#pragma once

struct IDirect3DDevice9;

namespace win32guest::d3d9 {

// What a port draws over every frame the guest presents, such as controls for a touch screen. Both calls come from the
// guest's drawing thread. The device's state, its render target included, is the guest's: draw() leaves it as it was.
class FrameOverlay {
public:
  FrameOverlay() = default;
  FrameOverlay(const FrameOverlay &) = delete;
  FrameOverlay &operator=(const FrameOverlay &) = delete;
  FrameOverlay(FrameOverlay &&) = delete;
  FrameOverlay &operator=(FrameOverlay &&) = delete;
  virtual ~FrameOverlay() = default;

  virtual void draw(IDirect3DDevice9 &device) = 0;
  // The guest is about to reset the device: whatever a reset does not carry over is given up here.
  virtual void device_resets() = 0;
};

} // namespace win32guest::d3d9
