#include "win32guest/d3d9/device_data.hpp"

#include <chrono>
#include <format>
#include <thread>
#include <utility>
#include <vector>

namespace win32guest::d3d9 {
namespace {

using services::load32;

constexpr DWORD kEndToken = 0x0000ffff;
constexpr DWORD kCommentOpcode = 0xfffe;
constexpr std::uint32_t kMaxShaderTokens = 0x40000;
constexpr std::uint32_t kMaxDeclarationElements = MAXD3DDECLLENGTH + 1;
constexpr BYTE kEndStream = 0xff;
constexpr std::uint32_t kRegisterComponents = 4;
constexpr std::uint32_t kMaxConstantRegisters = 0x10000;

IDirect3DDevice9 *device(Context &context) {
  return static_cast<IDirect3DDevice9 *>(context.bridge.host(context.call.arg(0)));
}

template <typename T>
std::vector<T> read_array(const memory::AddressSpace &memory, std::uint32_t address, std::size_t count) {
  std::vector<T> values(count);
  if (count != 0 &&
      !memory.read(address, {reinterpret_cast<std::uint8_t *>(values.data()), values.size() * sizeof(T)})) {
    throw std::runtime_error("a Direct3D 9 array argument is unmapped");
  }
  return values;
}

// An array argument the host reads during the call, where the guest has it; a copy of one the host could not read
// there.
template <typename T> class ArrayArgument {
public:
  ArrayArgument(const memory::AddressSpace &memory, std::uint32_t address, std::uint32_t count) {
    if (count == 0 || address % alignof(T) != 0) {
      copy_ = read_array<T>(memory, address, count);
      data_ = copy_.data();
      return;
    }
    data_ = reinterpret_cast<const T *>(memory.view({address, static_cast<std::uint32_t>(count * sizeof(T))}));
    if (data_ == nullptr) {
      throw std::runtime_error("a Direct3D 9 array argument is unmapped");
    }
  }
  [[nodiscard]] const T *data() const {
    return data_;
  }

private:
  const T *data_ = nullptr;
  std::vector<T> copy_;
};

template <typename T>
void write_array(const memory::AddressSpace &memory, std::uint32_t address, const std::vector<T> &values) {
  if (!values.empty() &&
      !memory.write(address, {reinterpret_cast<const std::uint8_t *>(values.data()), values.size() * sizeof(T)})) {
    throw std::runtime_error("a Direct3D 9 array argument is unmapped");
  }
}

// A shader's token stream through its end token: the version, then each instruction with its
// length (shader model 2 and later), comments skipped by theirs.
std::vector<DWORD> shader_tokens(const memory::AddressSpace &memory, std::uint32_t address) {
  if (address == 0) {
    throw std::runtime_error("a Direct3D 9 shader with no function");
  }
  const DWORD version = load32(memory, address);
  if (((version >> 8) & 0xff) < 2) {
    throw std::runtime_error(std::format("Direct3D 9 shader version {:#x} is not modelled", version));
  }
  std::uint32_t count = 1;
  while (count < kMaxShaderTokens) {
    const DWORD token = load32(memory, address + count * 4);
    ++count;
    if (token == kEndToken) {
      return read_array<DWORD>(memory, address, count);
    }
    count += (token & 0xffff) == kCommentOpcode ? (token >> 16) & 0x7fff : (token >> 24) & 0xf;
  }
  throw std::runtime_error("a Direct3D 9 shader has no end token");
}

template <typename S> using CreateShader = HRESULT (IDirect3DDevice9::*)(const DWORD *, S **);

// (this, function, shader out)
template <typename S, CreateShader<S> Create> void create_shader(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>(), true};
  const std::vector<DWORD> tokens = shader_tokens(call.memory(), call.arg(1));
  Argument<S **> out(context, call.arg(2));
  const HRESULT result = (device(context)->*Create)(tokens.data(), out.get());
  out.finish(context);
  call.ret(static_cast<std::uint32_t>(result));
}

template <typename T> using SetConstants = HRESULT (IDirect3DDevice9::*)(UINT, const T *, UINT);
template <typename T> using GetConstants = HRESULT (IDirect3DDevice9::*)(UINT, T *, UINT);

std::uint32_t constant_count(std::uint32_t registers, std::uint32_t components) {
  if (registers > kMaxConstantRegisters) {
    throw std::runtime_error(std::format("{} Direct3D 9 shader constant registers in one call", registers));
  }
  return registers * components;
}

// (this, start register, data, register count): four floats or ints per register, one BOOL per
// boolean register.
template <typename T, std::uint32_t Components, SetConstants<T> Set>
void set_constants(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  const std::uint32_t registers = call.arg(3);
  const ArrayArgument<T> values(call.memory(), call.arg(2), constant_count(registers, Components));
  call.ret(static_cast<std::uint32_t>((device(context)->*Set)(call.arg(1), values.data(), registers)));
}

template <typename T, std::uint32_t Components, GetConstants<T> Get>
void get_constants(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  const std::uint32_t registers = call.arg(3);
  std::vector<T> values(constant_count(registers, Components));
  const HRESULT result = (device(context)->*Get)(call.arg(1), values.data(), registers);
  if (SUCCEEDED(result)) {
    write_array(call.memory(), call.arg(2), values);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// The vertices (or indices) a draw of `primitives` primitives of `type` reads.
std::uint32_t vertex_count(D3DPRIMITIVETYPE type, std::uint32_t primitives) {
  switch (type) {
  case D3DPT_POINTLIST:
    return primitives;
  case D3DPT_LINELIST:
    return primitives * 2;
  case D3DPT_LINESTRIP:
    return primitives + 1;
  case D3DPT_TRIANGLELIST:
    return primitives * 3;
  case D3DPT_TRIANGLESTRIP:
  case D3DPT_TRIANGLEFAN:
    return primitives + 2;
  default:
    throw std::runtime_error(std::format("Direct3D 9 primitive type {} is not modelled", static_cast<int>(type)));
  }
}

} // namespace

void create_vertex_shader(abi::GuestCall &call, process::Process &process) {
  create_shader<IDirect3DVertexShader9, &IDirect3DDevice9::CreateVertexShader>(call, process);
}

void create_pixel_shader(abi::GuestCall &call, process::Process &process) {
  create_shader<IDirect3DPixelShader9, &IDirect3DDevice9::CreatePixelShader>(call, process);
}

// (this, elements through D3DDECL_END, declaration out)
void create_vertex_declaration(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>(), true};
  const std::uint32_t address = call.arg(1);
  if (address == 0) {
    call.ret(static_cast<std::uint32_t>(D3DERR_INVALIDCALL));
    return;
  }
  std::uint32_t count = 0;
  while (true) {
    if (count == kMaxDeclarationElements) {
      throw std::runtime_error("a Direct3D 9 vertex declaration has no D3DDECL_END");
    }
    const auto element = read_array<D3DVERTEXELEMENT9>(call.memory(), address + count * sizeof(D3DVERTEXELEMENT9), 1);
    ++count;
    if (element.front().Stream == kEndStream) {
      break;
    }
  }
  const auto elements = read_array<D3DVERTEXELEMENT9>(call.memory(), address, count);
  Argument<IDirect3DVertexDeclaration9 **> out(context, call.arg(2));
  const HRESULT result = device(context)->CreateVertexDeclaration(elements.data(), out.get());
  out.finish(context);
  call.ret(static_cast<std::uint32_t>(result));
}

void set_vertex_shader_constant_f(abi::GuestCall &call, process::Process &process) {
  set_constants<float, kRegisterComponents, &IDirect3DDevice9::SetVertexShaderConstantF>(call, process);
}

void get_vertex_shader_constant_f(abi::GuestCall &call, process::Process &process) {
  get_constants<float, kRegisterComponents, &IDirect3DDevice9::GetVertexShaderConstantF>(call, process);
}

void set_vertex_shader_constant_i(abi::GuestCall &call, process::Process &process) {
  set_constants<int, kRegisterComponents, &IDirect3DDevice9::SetVertexShaderConstantI>(call, process);
}

void get_vertex_shader_constant_i(abi::GuestCall &call, process::Process &process) {
  get_constants<int, kRegisterComponents, &IDirect3DDevice9::GetVertexShaderConstantI>(call, process);
}

void set_vertex_shader_constant_b(abi::GuestCall &call, process::Process &process) {
  set_constants<BOOL, 1, &IDirect3DDevice9::SetVertexShaderConstantB>(call, process);
}

void get_vertex_shader_constant_b(abi::GuestCall &call, process::Process &process) {
  get_constants<BOOL, 1, &IDirect3DDevice9::GetVertexShaderConstantB>(call, process);
}

void set_pixel_shader_constant_f(abi::GuestCall &call, process::Process &process) {
  set_constants<float, kRegisterComponents, &IDirect3DDevice9::SetPixelShaderConstantF>(call, process);
}

void get_pixel_shader_constant_f(abi::GuestCall &call, process::Process &process) {
  get_constants<float, kRegisterComponents, &IDirect3DDevice9::GetPixelShaderConstantF>(call, process);
}

void set_pixel_shader_constant_i(abi::GuestCall &call, process::Process &process) {
  set_constants<int, kRegisterComponents, &IDirect3DDevice9::SetPixelShaderConstantI>(call, process);
}

void get_pixel_shader_constant_i(abi::GuestCall &call, process::Process &process) {
  get_constants<int, kRegisterComponents, &IDirect3DDevice9::GetPixelShaderConstantI>(call, process);
}

void set_pixel_shader_constant_b(abi::GuestCall &call, process::Process &process) {
  set_constants<BOOL, 1, &IDirect3DDevice9::SetPixelShaderConstantB>(call, process);
}

void get_pixel_shader_constant_b(abi::GuestCall &call, process::Process &process) {
  get_constants<BOOL, 1, &IDirect3DDevice9::GetPixelShaderConstantB>(call, process);
}

// (this, rect count, rects, flags, color, z, stencil)
void clear(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  const std::uint32_t count = call.arg(1);
  const std::uint32_t address = call.arg(2);
  const auto rects = read_array<D3DRECT>(call.memory(), address, address == 0 ? 0 : count);
  const HRESULT result = device(context)->Clear(address == 0 ? 0 : count,
                                                address == 0 ? nullptr : rects.data(),
                                                call.arg(3),
                                                call.arg(4),
                                                std::bit_cast<float>(call.arg(5)),
                                                call.arg(6));
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, type, primitive count, vertices, stride)
void draw_primitive_up(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  const auto type = static_cast<D3DPRIMITIVETYPE>(call.arg(1));
  const std::uint32_t primitives = call.arg(2);
  const std::uint32_t stride = call.arg(4);
  const ArrayArgument<std::uint8_t> vertices(call.memory(), call.arg(3), vertex_count(type, primitives) * stride);
  call.ret(static_cast<std::uint32_t>(device(context)->DrawPrimitiveUP(type, primitives, vertices.data(), stride)));
}

// (this, type, min vertex, vertex count, primitive count, indices, index format, vertices, stride):
// the vertex data starts at vertex 0, so the draw reads through min vertex + vertex count.
void draw_indexed_primitive_up(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  const auto type = static_cast<D3DPRIMITIVETYPE>(call.arg(1));
  const std::uint32_t min_vertex = call.arg(2);
  const std::uint32_t vertex_span = call.arg(3);
  const std::uint32_t primitives = call.arg(4);
  const auto index_format = static_cast<D3DFORMAT>(call.arg(6));
  const std::uint32_t stride = call.arg(8);
  const std::uint32_t index_bytes = index_format == D3DFMT_INDEX32 ? 4 : 2;
  const ArrayArgument<std::uint8_t> indices(call.memory(), call.arg(5), vertex_count(type, primitives) * index_bytes);
  const ArrayArgument<std::uint8_t> vertices(call.memory(), call.arg(7), (min_vertex + vertex_span) * stride);
  constexpr std::uint32_t kRectangle = 2; // triangles
  if (type == D3DPT_TRIANGLELIST && primitives == kRectangle && min_vertex == 0 && index_bytes == 2) {
    context.bridge.clear_if_overwritten(*device(context),
                                        {.vertices = {vertices.data(), std::size_t{vertex_span} * stride},
                                         .stride = stride,
                                         .indices = {indices.data(), std::size_t{primitives} * 3 * index_bytes}});
  }
  call.ret(static_cast<std::uint32_t>(device(context)->DrawIndexedPrimitiveUP(
      type, min_vertex, vertex_span, primitives, indices.data(), index_format, vertices.data(), stride)));
}

// Between two looks at a query the guest waits for.
constexpr std::chrono::microseconds kQueryPoll{100};

// (this, data, size, flags): a null buffer asks only whether the result is ready. A guest that waits
// for the GPU asks again and again; from the second time on it sleeps, so that waiting costs no
// processor and the GPU's own threads can run.
void query_get_data(abi::GuestCall &call, process::Process &process) {
  Context context{call, process, process.extension<Bridge>()};
  auto *const query = static_cast<IDirect3DQuery9 *>(context.bridge.host(call.arg(0)));
  const std::uint32_t address = call.arg(1);
  std::vector<std::uint8_t> data(address == 0 ? 0 : call.arg(2));
  const HRESULT result =
      query->GetData(address == 0 ? nullptr : data.data(), static_cast<DWORD>(data.size()), call.arg(3));
  if (result == D3D_OK) {
    write_array(call.memory(), address, data);
  }
  thread_local std::uint32_t unready = 0;
  if (std::exchange(unready, result == S_FALSE ? call.arg(0) : 0) == call.arg(0) && result == S_FALSE) {
    std::this_thread::sleep_for(kQueryPoll);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

} // namespace win32guest::d3d9
