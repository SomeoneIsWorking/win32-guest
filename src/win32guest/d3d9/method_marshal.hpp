#pragma once

// Private to the d3d9 component: the only headers that see DXVK's Windows types.
#include <d3d9.h>

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/d3d9/bridge.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

namespace win32guest::d3d9 {

// The slot table of interface I, in vtable order; defined beside the interface's methods.
template <typename I> std::span<const imports::Service> interface_slots();
template <> std::span<const imports::Service> interface_slots<IDirect3D9>();

// Structures with no pointer or handle member, laid out alike in the 32-bit guest and on the host.
template <typename T> struct Plain : std::false_type {};
template <> struct Plain<D3DADAPTER_IDENTIFIER9> : std::true_type {};
template <> struct Plain<D3DCAPS9> : std::true_type {};
template <> struct Plain<D3DDISPLAYMODE> : std::true_type {};
template <> struct Plain<DWORD> : std::true_type {};
static_assert(sizeof(D3DADAPTER_IDENTIFIER9) == 1104);
static_assert(sizeof(D3DCAPS9) == 304);
static_assert(sizeof(D3DDISPLAYMODE) == 16);

template <typename T>
concept Interface = std::is_base_of_v<IUnknown, T>;
template <typename T>
concept Scalar = std::is_integral_v<T> || std::is_enum_v<T> || std::is_same_v<T, float>;

struct Context {
  abi::GuestCall &call;
  process::Process &process;
  Bridge &bridge;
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
      services::store32(
          context.call.memory(), address, context.bridge.guest(context.process, value, interface_slots<I>()));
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

template <typename T> std::uint32_t guest_result(T value) {
  if constexpr (std::is_same_v<T, float>) {
    static_assert(!std::is_same_v<T, float>, "a float result returns in ST0; write the method by hand");
  }
  return static_cast<std::uint32_t>(value);
}

// The stdcall guest form of a COM method: `this` and one dword per parameter, popped by the callee.
template <auto Method> struct Forward;

template <typename R, typename I, typename... A, R (I::*Method)(A...)> struct Forward<Method> {
  static constexpr std::uint8_t kArguments = 1 + sizeof...(A);

  static void handle(abi::GuestCall &call, process::Process &process) {
    Context context{call, process, process.extension<Bridge>()};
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
    {"d3d9.dll", #I "::" #M}, &::win32guest::d3d9::Forward<&I::M>::handle,                                             \
        ::win32guest::d3d9::Forward<&I::M>::kArguments                                                                 \
  }
// A slot with no handler yet: its thunk reports the method when the guest reaches it.
#define WIN32GUEST_D3D9_PENDING(I, M) ::win32guest::imports::Service{{"d3d9.dll", #I "::" #M}, nullptr, 0}
