#include "win32guest/d3d9/present.hpp"

#include "win32guest/d3d9/frame_capture.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>

namespace win32guest::d3d9 {
namespace {

struct ComRelease {
  void operator()(IUnknown *object) const {
    object->Release();
  }
};
template <typename I> using ComRef = std::unique_ptr<I, ComRelease>;

constexpr std::size_t kBytesPerPixel = 4;
constexpr std::size_t kAlphaByte = 3;

// The back buffer as Present is about to show it; empty for a format other than 32-bit BGRA.
std::optional<CapturedFrame> read_back_buffer(IDirect3DDevice9 &device) {
  IDirect3DSurface9 *raw = nullptr;
  if (FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &raw))) {
    return std::nullopt;
  }
  const ComRef<IDirect3DSurface9> back(raw);
  D3DSURFACE_DESC desc;
  if (FAILED(back->GetDesc(&desc))) {
    return std::nullopt;
  }
  if (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8) {
    lucent::warn("d3d9", "back buffer format {} cannot be captured", static_cast<int>(desc.Format));
    return std::nullopt;
  }
  raw = nullptr;
  if (FAILED(
          device.CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &raw, nullptr))) {
    return std::nullopt;
  }
  const ComRef<IDirect3DSurface9> copy(raw);
  D3DLOCKED_RECT locked{};
  if (FAILED(device.GetRenderTargetData(back.get(), copy.get())) ||
      FAILED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY))) {
    return std::nullopt;
  }
  CapturedFrame frame{.width = desc.Width, .height = desc.Height, .bgra = {}};
  const std::size_t row_bytes = std::size_t{desc.Width} * kBytesPerPixel;
  frame.bgra.resize(row_bytes * desc.Height);
  for (std::uint32_t row = 0; row < desc.Height; ++row) {
    std::memcpy(frame.bgra.data() + row * row_bytes,
                static_cast<const std::uint8_t *>(locked.pBits) + static_cast<std::ptrdiff_t>(row) * locked.Pitch,
                row_bytes);
  }
  copy->UnlockRect();
  for (std::size_t alpha = kAlphaByte; alpha < frame.bgra.size(); alpha += kBytesPerPixel) {
    frame.bgra[alpha] = 0xff;
  }
  return frame;
}

} // namespace

void present(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  auto *const device = static_cast<IDirect3DDevice9 *>(bridge.host(call.arg(0)));
  if (FrameOverlay *const overlay = bridge.overlay(); overlay != nullptr) {
    overlay->draw(*device);
  }
  FrameCapture &frames = bridge.frames();
  if (frames.wanted()) {
    frames.deliver(read_back_buffer(*device));
  }
  Context context{call, process, bridge};
  Argument<const RECT *> source(context, call.arg(1));
  Argument<const RECT *> destination(context, call.arg(2));
  Argument<HWND> window(context, call.arg(3));
  Argument<const RGNDATA *> dirty(context, call.arg(4));
  HRESULT result = D3D_OK;
  {
    // Present waits for the screen and for the GPU to catch up.
    const process::GuestLock::Released released(process.guest_lock());
    result = device->Present(source.get(), destination.get(), window.get(), dirty.get());
  }
  call.ret(static_cast<std::uint32_t>(result));
  frames.count();
}

} // namespace win32guest::d3d9
