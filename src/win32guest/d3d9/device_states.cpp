#include "win32guest/d3d9/device_states.hpp"

#include "win32guest/d3d9/device_data.hpp"
#include "win32guest/d3d9/method_marshal.hpp"

namespace win32guest::d3d9 {
namespace {

IDirect3DDevice9 &device(const Bridge &bridge, const abi::GuestCall &call) {
  auto *const found = static_cast<IDirect3DDevice9 *>(bridge.host(call.arg(0)));
  if (found == nullptr) {
    throw std::runtime_error("a Direct3D 9 method called on a null object");
  }
  return *found;
}

} // namespace

// (this, state, value)
void set_render_state(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  const HRESULT result = device(bridge, call).SetRenderState(static_cast<D3DRENDERSTATETYPE>(call.arg(1)), call.arg(2));
  if (SUCCEEDED(result)) {
    bridge.states().set_render(call.arg(0), call.arg(1), call.arg(2));
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, sampler, state, value)
void set_sampler_state(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  const HRESULT result =
      device(bridge, call).SetSamplerState(call.arg(1), static_cast<D3DSAMPLERSTATETYPE>(call.arg(2)), call.arg(3));
  if (SUCCEEDED(result)) {
    bridge.states().set_sampler(call.arg(0), {.sampler = call.arg(1), .state = call.arg(2)}, call.arg(3));
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, sampler, texture)
void set_texture(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  auto *const texture = static_cast<IDirect3DBaseTexture9 *>(bridge.host(call.arg(2)));
  const HRESULT result = device(bridge, call).SetTexture(call.arg(1), texture);
  if (SUCCEEDED(result)) {
    bridge.states().set_texture(call.arg(0), {.sampler = call.arg(1), .object = call.arg(2)});
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, stream, frequency)
void set_stream_source_freq(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  const HRESULT result = device(bridge, call).SetStreamSourceFreq(call.arg(1), call.arg(2));
  if (SUCCEEDED(result)) {
    bridge.states().set_frequency(call.arg(0), call.arg(1), call.arg(2));
  }
  call.ret(static_cast<std::uint32_t>(result));
}

void create_device(abi::GuestCall &call, process::Process &process) {
  process.extension<Bridge>().states().record(false);
  Forward<&IDirect3D9::CreateDevice, true>::handle(call, process);
}

void reset(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  bridge.states().record(false);
  if (FrameOverlay *const overlay = bridge.overlay(); overlay != nullptr) {
    overlay->device_resets();
  }
  Forward<&IDirect3DDevice9::Reset>::handle(call, process);
}

void begin_state_block(abi::GuestCall &call, process::Process &process) {
  process.extension<Bridge>().states().record(true);
  Forward<&IDirect3DDevice9::BeginStateBlock>::handle(call, process);
}

void end_state_block(abi::GuestCall &call, process::Process &process) {
  Forward<&IDirect3DDevice9::EndStateBlock>::handle(call, process);
  process.extension<Bridge>().states().record(false);
}

void apply_state_block(abi::GuestCall &call, process::Process &process) {
  Forward<&IDirect3DStateBlock9::Apply>::handle(call, process);
  process.extension<Bridge>().states().forget();
}

} // namespace win32guest::d3d9
