#pragma once

// Private to the d3d9 component: the only headers that see DXVK's Windows types.
#include <d3d9.h>

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace win32guest::d3d9 {

// The slot table of interface I, in vtable order; defined beside the interface's methods.
template <typename I> std::span<const imports::Service> interface_slots();
template <> std::span<const imports::Service> interface_slots<IDirect3D9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DDevice9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DSwapChain9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DSurface9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DVolume9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DVertexBuffer9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DIndexBuffer9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DBaseTexture9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DTexture9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DCubeTexture9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DVolumeTexture9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DVertexDeclaration9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DVertexShader9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DPixelShader9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DStateBlock9>();
template <> std::span<const imports::Service> interface_slots<IDirect3DQuery9>();

// Structures with no pointer or handle member, laid out alike in the 32-bit guest and on the host.
template <typename T> struct Plain : std::false_type {};
template <> struct Plain<D3DADAPTER_IDENTIFIER9> : std::true_type {};
template <> struct Plain<D3DCAPS9> : std::true_type {};
template <> struct Plain<D3DDISPLAYMODE> : std::true_type {};
template <> struct Plain<DWORD> : std::true_type {};
template <> struct Plain<INT> : std::true_type {};
template <> struct Plain<D3DVIEWPORT9> : std::true_type {};
template <> struct Plain<D3DMATRIX> : std::true_type {};
template <> struct Plain<D3DMATERIAL9> : std::true_type {};
template <> struct Plain<D3DLIGHT9> : std::true_type {};
template <> struct Plain<D3DCLIPSTATUS9> : std::true_type {};
template <> struct Plain<RECT> : std::true_type {};
template <> struct Plain<POINT> : std::true_type {};
template <> struct Plain<D3DRASTER_STATUS> : std::true_type {};
template <> struct Plain<D3DGAMMARAMP> : std::true_type {};
template <> struct Plain<D3DSURFACE_DESC> : std::true_type {};
template <> struct Plain<D3DVOLUME_DESC> : std::true_type {};
template <> struct Plain<D3DVERTEXBUFFER_DESC> : std::true_type {};
template <> struct Plain<D3DINDEXBUFFER_DESC> : std::true_type {};
static_assert(sizeof(D3DADAPTER_IDENTIFIER9) == 1104);
static_assert(sizeof(D3DCAPS9) == 304);
static_assert(sizeof(D3DDISPLAYMODE) == 16);
static_assert(sizeof(D3DVIEWPORT9) == 24);
static_assert(sizeof(D3DMATRIX) == 64);
static_assert(sizeof(D3DMATERIAL9) == 68);
static_assert(sizeof(D3DLIGHT9) == 104);
static_assert(sizeof(D3DCLIPSTATUS9) == 8);
static_assert(sizeof(RECT) == 16);
static_assert(sizeof(POINT) == 8);
static_assert(sizeof(D3DRASTER_STATUS) == 8);
static_assert(sizeof(D3DGAMMARAMP) == 1536);
static_assert(sizeof(D3DSURFACE_DESC) == 32);
static_assert(sizeof(D3DVOLUME_DESC) == 28);
static_assert(sizeof(D3DVERTEXBUFFER_DESC) == 24);
static_assert(sizeof(D3DINDEXBUFFER_DESC) == 20);

template <typename T>
concept Interface = std::is_base_of_v<IUnknown, T>;
template <typename T>
concept Scalar = std::is_integral_v<T> || std::is_enum_v<T> || std::is_same_v<T, float>;

struct Context {
  abi::GuestCall &call;
  process::Process &process;
  Bridge &bridge;
  bool creates = false; // the method makes a new object rather than handing out one there is
};

// One guest argument dword as the host method takes it, and what it writes back after the call.
template <typename T> struct Argument;

template <Scalar T> T scalar(std::uint32_t raw) {
  if constexpr (std::is_same_v<T, float>) {
    return std::bit_cast<float>(raw);
  } else {
    return static_cast<T>(raw);
  }
}

// Whether an argument needs only guest memory and the proxies there are, so that a method of such arguments runs
// without the guest lock: DXVK guards a device made for several threads itself, as Windows' does.
template <typename T> inline constexpr bool kLockFree = false;
template <Scalar T> inline constexpr bool kLockFree<T> = true;
template <Interface I> inline constexpr bool kLockFree<I *> = true;
template <typename T>
  requires Plain<std::remove_const_t<T>>::value
inline constexpr bool kLockFree<T *> = true;

template <Scalar T> struct Argument<T> {
  Argument(Context & /*context*/, std::uint32_t raw) : value(scalar<T>(raw)) {}
  T get() const {
    return value;
  }
  void finish(Context & /*context*/) const {}
  T value;
};

template <Interface I> struct Argument<I *> {
  Argument(Context &context, std::uint32_t raw) : value(static_cast<I *>(context.bridge.host(raw))) {}
  I *get() const {
    return value;
  }
  void finish(Context & /*context*/) const {}
  I *value;
};

// An interface the method returns: the guest gets its proxy.
template <Interface I> struct Argument<I **> {
  Argument(Context & /*context*/, std::uint32_t raw) : address(raw) {}
  I **get() {
    return address == 0 ? nullptr : &value;
  }
  void finish(Context &context) const {
    if (address != 0) {
      services::store32(context.call.memory(),
                        address,
                        context.creates ? context.bridge.created(context.process, value, interface_slots<I>())
                                        : context.bridge.guest(context.process, value, interface_slots<I>()));
    }
  }
  std::uint32_t address;
  I *value = nullptr;
};

template <typename T>
  requires Plain<T>::value
struct Argument<T *> {
  Argument(Context &context, std::uint32_t raw) : address(raw) {
    if (address != 0 && !context.call.memory().read(address, bytes())) {
      throw std::runtime_error("a Direct3D 9 structure argument is unmapped");
    }
  }
  T *get() {
    return address == 0 ? nullptr : &value;
  }
  void finish(Context &context) {
    if (address != 0 && !context.call.memory().write(address, bytes())) {
      throw std::runtime_error("a Direct3D 9 structure argument is unmapped");
    }
  }
  std::span<std::uint8_t> bytes() {
    return {reinterpret_cast<std::uint8_t *>(&value), sizeof(T)};
  }
  std::uint32_t address;
  T value; // filled from the guest before any use
};

template <typename T>
  requires Plain<T>::value
struct Argument<const T *> {
  Argument(Context &context, std::uint32_t raw) : address(raw) {
    if (address != 0 && !context.call.memory().read(address, {reinterpret_cast<std::uint8_t *>(&value), sizeof(T)})) {
      throw std::runtime_error("a Direct3D 9 structure argument is unmapped");
    }
  }
  const T *get() const {
    return address == 0 ? nullptr : &value;
  }
  void finish(Context & /*context*/) const {}
  std::uint32_t address;
  T value; // filled from the guest before any use
};

// The host window DXVK's SDL3 window system takes for a guest HWND, and back.
HWND host_window(process::Process &process, std::uint32_t window);
std::uint32_t guest_window(process::Process &process, HWND window);

template <> struct Argument<HWND> {
  Argument(Context &context, std::uint32_t raw) : value(host_window(context.process, raw)) {}
  HWND get() const {
    return value;
  }
  void finish(Context & /*context*/) const {}
  HWND value;
};

// HANDLE* pSharedHandle: shared resources are not modelled, so the guest passes null.
template <> struct Argument<HANDLE *> {
  Argument(Context & /*context*/, std::uint32_t raw) {
    if (raw != 0) {
      throw std::runtime_error("a shared Direct3D 9 resource handle is not modelled");
    }
  }
  HANDLE *get() const {
    return nullptr;
  }
  void finish(Context & /*context*/) const {}
};

// Present's dirty region: not modelled, so the guest passes null.
template <> struct Argument<const RGNDATA *> {
  Argument(Context & /*context*/, std::uint32_t raw) {
    if (raw != 0) {
      throw std::runtime_error("a Present dirty region is not modelled");
    }
  }
  const RGNDATA *get() const {
    return nullptr;
  }
  void finish(Context & /*context*/) const {}
};

// D3DPRESENT_PARAMETERS in and out: the guest's 14 dwords, hDeviceWindow its HWND.
template <> struct Argument<D3DPRESENT_PARAMETERS *> {
  Argument(Context &context, std::uint32_t raw);
  D3DPRESENT_PARAMETERS *get() {
    return value ? &*value : nullptr;
  }
  void finish(Context &context) const;
  std::uint32_t address;
  std::optional<D3DPRESENT_PARAMETERS> value; // empty for a null argument
  // The refresh rate asked for with a full screen that a window over the display stands in for
  // (ProcessOptions::display_modes), and the guest reads back.
  std::optional<UINT> display_refresh;
};

// D3DDEVICE_CREATION_PARAMETERS out: hFocusWindow back to the guest's HWND.
template <> struct Argument<D3DDEVICE_CREATION_PARAMETERS *> {
  Argument(Context & /*context*/, std::uint32_t raw) : address(raw) {}
  D3DDEVICE_CREATION_PARAMETERS *get() {
    return address == 0 ? nullptr : &value;
  }
  void finish(Context &context) const;
  std::uint32_t address;
  D3DDEVICE_CREATION_PARAMETERS value{
      .AdapterOrdinal = 0, .DeviceType = D3DDEVTYPE_HAL, .hFocusWindow = nullptr, .BehaviorFlags = 0};
};

template <typename T> std::uint32_t guest_result(T value) {
  if constexpr (std::is_same_v<T, float>) {
    static_assert(!std::is_same_v<T, float>, "a float result returns in ST0; write the method by hand");
  }
  return static_cast<std::uint32_t>(value);
}

// The stdcall guest form of a COM method: `this` and one dword per parameter, popped by the callee.
template <auto Method, bool Creates = false> struct Forward;

template <typename R, typename I, typename... A, R (I::*Method)(A...), bool Creates> struct Forward<Method, Creates> {
  static constexpr std::uint8_t kArguments = 1 + sizeof...(A);
  static constexpr bool kUnlocked = (kLockFree<A> && ...);

  static void handle(abi::GuestCall &call, process::Process &process) {
    Context context{call, process, process.extension<Bridge>(), Creates};
    I *const self = static_cast<I *>(context.bridge.host(call.arg(0)));
    if (self == nullptr) {
      throw std::runtime_error("a Direct3D 9 method called on a null object");
    }
    invoke(context, self, std::index_sequence_for<A...>{});
  }

private:
  template <std::size_t... N> static void invoke(Context &context, I *self, std::index_sequence<N...> /*indices*/) {
    std::tuple<Argument<A>...> arguments{Argument<A>(context, context.call.arg(N + 1))...};
    if constexpr (std::is_void_v<R>) {
      (self->*Method)(std::get<N>(arguments).get()...);
      (std::get<N>(arguments).finish(context), ...);
      context.call.ret(0);
    } else {
      const R result = (self->*Method)(std::get<N>(arguments).get()...);
      (std::get<N>(arguments).finish(context), ...);
      context.call.ret(guest_result(result));
    }
  }
};

// The slot table of the interface an IID names; empty for an interface the bridge has no table for.
std::optional<std::span<const imports::Service>> slots_for(const GUID &iid);

// (this, IID, out): the DXVK object's answer, handed out as the proxy whose vtable is the requested
// interface's.
template <Interface I> void query_interface(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  I *const self = static_cast<I *>(bridge.host(call.arg(0)));
  const std::uint32_t out = call.arg(2);
  GUID iid{};
  if (out == 0 || !call.memory().read(call.arg(1), {reinterpret_cast<std::uint8_t *>(&iid), sizeof(iid)})) {
    call.ret(static_cast<std::uint32_t>(E_POINTER));
    return;
  }
  services::store32(call.memory(), out, 0);
  void *found = nullptr;
  const HRESULT result = self->QueryInterface(iid, &found);
  lucent::debug("d3d9",
                "QueryInterface {:08X}-{:04X}-{:04X}: {:#x}",
                iid.Data1,
                iid.Data2,
                iid.Data3,
                static_cast<std::uint32_t>(result));
  if (FAILED(result)) {
    call.ret(static_cast<std::uint32_t>(result));
    return;
  }
  const std::optional<std::span<const imports::Service>> slots =
      iid == __uuidof(IUnknown) ? std::optional(interface_slots<I>()) : slots_for(iid);
  if (!slots) {
    static_cast<IUnknown *>(found)->Release();
    throw std::runtime_error("QueryInterface for a Direct3D 9 interface the bridge has no slot table for");
  }
  services::store32(call.memory(), out, bridge.guest(process, found, *slots));
  call.ret(static_cast<std::uint32_t>(result));
}

// Release: the proxy goes with the host object's last reference.
template <Interface I> void release(abi::GuestCall &call, process::Process &process) {
  Bridge &bridge = process.extension<Bridge>();
  const std::uint32_t object = call.arg(0);
  const ULONG count = static_cast<I *>(bridge.host(object))->Release();
  if (count == 0) {
    bridge.released(object);
  }
  call.ret(count);
}

} // namespace win32guest::d3d9

// A slot of interface I: its catalog name, then the handler and its stdcall argument count.
#define WIN32GUEST_D3D9_SLOT(I, M)                                                                                     \
  ::win32guest::imports::Service {                                                                                     \
    {"d3d9.dll", #I "::" #M}, &::win32guest::d3d9::Forward<&I::M, std::string_view(#M).starts_with("Create")>::handle, \
        ::win32guest::d3d9::Forward<&I::M>::kArguments, ::win32guest::d3d9::Forward<&I::M>::kUnlocked                  \
  }
// A slot with no handler yet: its thunk reports the method when the guest reaches it.
#define WIN32GUEST_D3D9_PENDING(I, M) ::win32guest::imports::Service{{"d3d9.dll", #I "::" #M}, nullptr, 0}
