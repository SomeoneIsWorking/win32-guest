#include "win32guest/d3d9/locks.hpp"

#include <algorithm>
#include <format>

namespace win32guest::d3d9 {
namespace {

using services::load32;
using services::store32;

constexpr DWORD kLockReadOnly = 0x10;
constexpr DWORD kLockDiscard = 0x2000;
constexpr DWORD kUsageWriteOnly = 0x8;

// A format's storage: bytes per pixel, or per 4x4 block when `block` is set.
struct FormatSize {
  std::uint32_t bytes;
  bool block;
};

FormatSize format_size(D3DFORMAT format) {
  switch (static_cast<std::uint32_t>(format)) {
  case D3DFMT_DXT1:
  case MAKEFOURCC('A', 'T', 'I', '1'):
    return {8, true};
  case D3DFMT_DXT2:
  case D3DFMT_DXT3:
  case D3DFMT_DXT4:
  case D3DFMT_DXT5:
  case MAKEFOURCC('A', 'T', 'I', '2'):
    return {16, true};
  case D3DFMT_A8:
  case D3DFMT_L8:
  case D3DFMT_P8:
    return {1, false};
  case D3DFMT_R5G6B5:
  case D3DFMT_X1R5G5B5:
  case D3DFMT_A1R5G5B5:
  case D3DFMT_A4R4G4B4:
  case D3DFMT_A8L8:
  case D3DFMT_V8U8:
  case D3DFMT_L16:
  case D3DFMT_R16F:
    return {2, false};
  case D3DFMT_R8G8B8:
    return {3, false};
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
  case D3DFMT_A8B8G8R8:
  case D3DFMT_X8B8G8R8:
  case D3DFMT_A2B10G10R10:
  case D3DFMT_A2R10G10B10:
  case D3DFMT_G16R16:
  case D3DFMT_G16R16F:
  case D3DFMT_R32F:
  case D3DFMT_Q8W8V8U8:
    return {4, false};
  case D3DFMT_A16B16G16R16:
  case D3DFMT_A16B16G16R16F:
  case D3DFMT_G32R32F:
    return {8, false};
  case D3DFMT_A32B32G32R32F:
    return {16, false};
  default:
    throw std::runtime_error(
        std::format("locking Direct3D 9 format {:#x} is not modelled", static_cast<std::uint32_t>(format)));
  }
}

// One row of a locked region, and how many rows (of blocks, for a block format) it spans.
struct Rows {
  std::uint32_t row_bytes;
  std::uint32_t count;
};

Rows rows_of(D3DFORMAT format, std::uint32_t width, std::uint32_t height) {
  const FormatSize size = format_size(format);
  if (size.block) {
    return {((width + 3) / 4) * size.bytes, (height + 3) / 4};
  }
  return {width * size.bytes, height};
}

std::optional<RECT> load_rect(const memory::AddressSpace &memory, std::uint32_t address) {
  if (address == 0) {
    return std::nullopt;
  }
  return RECT{static_cast<LONG>(load32(memory, address)),
              static_cast<LONG>(load32(memory, address + 4)),
              static_cast<LONG>(load32(memory, address + 8)),
              static_cast<LONG>(load32(memory, address + 12))};
}

LockCopies copies(DWORD flags, bool write_only) {
  return {.in = (flags & kLockDiscard) == 0 && !write_only, .out = (flags & kLockReadOnly) == 0};
}

template <typename I> I *self(abi::GuestCall &call, process::Process &process) {
  return static_cast<I *>(process.extension<Bridge>().host(call.arg(0)));
}

LockedMemory &locks(process::Process &process) {
  return process.extension<Bridge>().locks();
}

// What a buffer lock needs of the buffer's description.
struct BufferDesc {
  std::uint32_t size;
  bool write_only;
};

BufferDesc buffer_desc(IDirect3DVertexBuffer9 &buffer) {
  D3DVERTEXBUFFER_DESC desc{.Format = D3DFMT_UNKNOWN,
                            .Type = D3DRTYPE_VERTEXBUFFER,
                            .Usage = 0,
                            .Pool = D3DPOOL_DEFAULT,
                            .Size = 0,
                            .FVF = 0};
  buffer.GetDesc(&desc);
  return {.size = desc.Size, .write_only = (desc.Usage & kUsageWriteOnly) != 0};
}

BufferDesc buffer_desc(IDirect3DIndexBuffer9 &buffer) {
  D3DINDEXBUFFER_DESC desc{
      .Format = D3DFMT_UNKNOWN, .Type = D3DRTYPE_INDEXBUFFER, .Usage = 0, .Pool = D3DPOOL_DEFAULT, .Size = 0};
  buffer.GetDesc(&desc);
  return {.size = desc.Size, .write_only = (desc.Usage & kUsageWriteOnly) != 0};
}

D3DSURFACE_DESC empty_surface_desc() {
  return {.Format = D3DFMT_UNKNOWN,
          .Type = D3DRTYPE_SURFACE,
          .Usage = 0,
          .Pool = D3DPOOL_DEFAULT,
          .MultiSampleType = D3DMULTISAMPLE_NONE,
          .MultiSampleQuality = 0,
          .Width = 0,
          .Height = 0};
}

D3DVOLUME_DESC empty_volume_desc() {
  return {.Format = D3DFMT_UNKNOWN,
          .Type = D3DRTYPE_VOLUME,
          .Usage = 0,
          .Pool = D3DPOOL_DEFAULT,
          .Width = 0,
          .Height = 0,
          .Depth = 0};
}

// (this, offset, size, data out, flags): size 0 locks to the end of the buffer.
template <typename I> void lock_buffer(abi::GuestCall &call, process::Process &process) {
  I *const buffer = self<I>(call, process);
  const std::uint32_t object = call.arg(0);
  const std::uint32_t offset = call.arg(1);
  const std::uint32_t size = call.arg(2);
  const std::uint32_t out = call.arg(3);
  const DWORD flags = call.arg(4);
  const BufferDesc desc = buffer_desc(*buffer);
  void *host = nullptr;
  const HRESULT result = buffer->Lock(offset, size, &host, flags);
  if (FAILED(result)) {
    call.ret(static_cast<std::uint32_t>(result));
    return;
  }
  // Copying back all of a lock larger than the buffer would overwrite what lies behind it.
  const std::uint32_t there = desc.size - std::min(offset, desc.size);
  const std::uint32_t bytes = size != 0 ? std::min(size, there) : there;
  const std::uint32_t address = locks(process).open(
      process, {object, 0}, static_cast<std::uint8_t *>(host), bytes, copies(flags, desc.write_only), size);
  store32(call.memory(), out, address);
  call.ret(static_cast<std::uint32_t>(result));
}

template <typename I> void unlock_buffer(abi::GuestCall &call, process::Process &process) {
  I *const buffer = self<I>(call, process);
  static_cast<void>(locks(process).close(process, {call.arg(0), 0}));
  call.ret(static_cast<std::uint32_t>(buffer->Unlock()));
}

// A rectangle lock's arguments after the subresource: the D3DLOCKED_RECT out, the rectangle and
// the flags.
struct RectLock {
  std::uint32_t object;
  std::uint32_t out;
  std::optional<RECT> rect;
  DWORD flags;

  [[nodiscard]] const RECT *region() const {
    return rect ? &*rect : nullptr;
  }
};

RectLock rect_lock(abi::GuestCall &call, unsigned first) {
  return {.object = call.arg(0),
          .out = call.arg(first),
          .rect = load_rect(call.memory(), call.arg(first + 1)),
          .flags = call.arg(first + 2)};
}

// The guest's D3DLOCKED_RECT gets the pitch and a guest block covering the locked rows.
void finish_rect_lock(abi::GuestCall &call,
                      process::Process &process,
                      const RectLock &lock,
                      std::uint32_t subresource,
                      const D3DSURFACE_DESC &desc,
                      const D3DLOCKED_RECT &locked) {
  const std::uint32_t width = lock.rect ? static_cast<std::uint32_t>(lock.rect->right - lock.rect->left) : desc.Width;
  const std::uint32_t height = lock.rect ? static_cast<std::uint32_t>(lock.rect->bottom - lock.rect->top) : desc.Height;
  const Rows rows = rows_of(desc.Format, width, height);
  const auto pitch = static_cast<std::uint32_t>(locked.Pitch);
  const std::uint32_t bytes = rows.count == 0 ? 0 : pitch * (rows.count - 1) + rows.row_bytes;
  const std::uint32_t address = locks(process).open(
      process, {lock.object, subresource}, static_cast<std::uint8_t *>(locked.pBits), bytes, copies(lock.flags, false));
  store32(call.memory(), lock.out, pitch);
  store32(call.memory(), lock.out + 4, address);
}

std::uint32_t cube_subresource(std::uint32_t face, std::uint32_t level) {
  return (face << 16) | level;
}

// A box lock's arguments after the subresource: the D3DLOCKED_BOX out, the box and the flags.
struct BoxLock {
  std::uint32_t object;
  std::uint32_t out;
  std::optional<D3DBOX> box;
  DWORD flags;

  [[nodiscard]] const D3DBOX *region() const {
    return box ? &*box : nullptr;
  }
};

BoxLock box_lock(abi::GuestCall &call, unsigned first) {
  BoxLock lock{.object = call.arg(0), .out = call.arg(first), .box = std::nullopt, .flags = call.arg(first + 2)};
  const std::uint32_t address = call.arg(first + 1);
  if (address != 0) {
    const memory::AddressSpace &memory = call.memory();
    lock.box = D3DBOX{.Left = load32(memory, address),
                      .Top = load32(memory, address + 4),
                      .Right = load32(memory, address + 8),
                      .Bottom = load32(memory, address + 12),
                      .Front = load32(memory, address + 16),
                      .Back = load32(memory, address + 20)};
  }
  return lock;
}

// The guest's D3DLOCKED_BOX gets the pitches and a guest block covering the locked slices.
void finish_box_lock(abi::GuestCall &call,
                     process::Process &process,
                     const BoxLock &lock,
                     std::uint32_t subresource,
                     const D3DVOLUME_DESC &desc,
                     const D3DLOCKED_BOX &locked) {
  const std::uint32_t width = lock.box ? lock.box->Right - lock.box->Left : desc.Width;
  const std::uint32_t height = lock.box ? lock.box->Bottom - lock.box->Top : desc.Height;
  const std::uint32_t depth = lock.box ? lock.box->Back - lock.box->Front : desc.Depth;
  const Rows rows = rows_of(desc.Format, width, height);
  const auto row_pitch = static_cast<std::uint32_t>(locked.RowPitch);
  const auto slice_pitch = static_cast<std::uint32_t>(locked.SlicePitch);
  const std::uint32_t bytes =
      rows.count == 0 || depth == 0 ? 0 : slice_pitch * (depth - 1) + row_pitch * (rows.count - 1) + rows.row_bytes;
  const std::uint32_t address = locks(process).open(
      process, {lock.object, subresource}, static_cast<std::uint8_t *>(locked.pBits), bytes, copies(lock.flags, false));
  store32(call.memory(), lock.out, row_pitch);
  store32(call.memory(), lock.out + 4, slice_pitch);
  store32(call.memory(), lock.out + 8, address);
}

} // namespace

void lock_vertex_buffer(abi::GuestCall &call, process::Process &process) {
  lock_buffer<IDirect3DVertexBuffer9>(call, process);
}

void unlock_vertex_buffer(abi::GuestCall &call, process::Process &process) {
  unlock_buffer<IDirect3DVertexBuffer9>(call, process);
}

void lock_index_buffer(abi::GuestCall &call, process::Process &process) {
  lock_buffer<IDirect3DIndexBuffer9>(call, process);
}

void unlock_index_buffer(abi::GuestCall &call, process::Process &process) {
  unlock_buffer<IDirect3DIndexBuffer9>(call, process);
}

// (this, locked rect out, rect, flags)
void lock_surface(abi::GuestCall &call, process::Process &process) {
  auto *const surface = self<IDirect3DSurface9>(call, process);
  const RectLock lock = rect_lock(call, 1);
  D3DSURFACE_DESC desc = empty_surface_desc();
  surface->GetDesc(&desc);
  D3DLOCKED_RECT locked{};
  const HRESULT result = surface->LockRect(&locked, lock.region(), lock.flags);
  if (SUCCEEDED(result)) {
    finish_rect_lock(call, process, lock, 0, desc, locked);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

void unlock_surface(abi::GuestCall &call, process::Process &process) {
  auto *const surface = self<IDirect3DSurface9>(call, process);
  static_cast<void>(locks(process).close(process, {call.arg(0), 0}));
  call.ret(static_cast<std::uint32_t>(surface->UnlockRect()));
}

// (this, level, locked rect out, rect, flags)
void lock_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DTexture9>(call, process);
  const std::uint32_t level = call.arg(1);
  const RectLock lock = rect_lock(call, 2);
  D3DSURFACE_DESC desc = empty_surface_desc();
  texture->GetLevelDesc(level, &desc);
  D3DLOCKED_RECT locked{};
  const HRESULT result = texture->LockRect(level, &locked, lock.region(), lock.flags);
  if (SUCCEEDED(result)) {
    finish_rect_lock(call, process, lock, level, desc, locked);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, level)
void unlock_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DTexture9>(call, process);
  const std::uint32_t level = call.arg(1);
  static_cast<void>(locks(process).close(process, {call.arg(0), level}));
  call.ret(static_cast<std::uint32_t>(texture->UnlockRect(level)));
}

// (this, face, level, locked rect out, rect, flags)
void lock_cube_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DCubeTexture9>(call, process);
  const std::uint32_t face = call.arg(1);
  const std::uint32_t level = call.arg(2);
  const RectLock lock = rect_lock(call, 3);
  D3DSURFACE_DESC desc = empty_surface_desc();
  texture->GetLevelDesc(level, &desc);
  D3DLOCKED_RECT locked{};
  const HRESULT result =
      texture->LockRect(static_cast<D3DCUBEMAP_FACES>(face), level, &locked, lock.region(), lock.flags);
  if (SUCCEEDED(result)) {
    finish_rect_lock(call, process, lock, cube_subresource(face, level), desc, locked);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, face, level)
void unlock_cube_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DCubeTexture9>(call, process);
  const std::uint32_t face = call.arg(1);
  const std::uint32_t level = call.arg(2);
  static_cast<void>(locks(process).close(process, {call.arg(0), cube_subresource(face, level)}));
  call.ret(static_cast<std::uint32_t>(texture->UnlockRect(static_cast<D3DCUBEMAP_FACES>(face), level)));
}

// (this, locked box out, box, flags)
void lock_volume(abi::GuestCall &call, process::Process &process) {
  auto *const volume = self<IDirect3DVolume9>(call, process);
  const BoxLock lock = box_lock(call, 1);
  D3DVOLUME_DESC desc = empty_volume_desc();
  volume->GetDesc(&desc);
  D3DLOCKED_BOX locked{};
  const HRESULT result = volume->LockBox(&locked, lock.region(), lock.flags);
  if (SUCCEEDED(result)) {
    finish_box_lock(call, process, lock, 0, desc, locked);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

void unlock_volume(abi::GuestCall &call, process::Process &process) {
  auto *const volume = self<IDirect3DVolume9>(call, process);
  static_cast<void>(locks(process).close(process, {call.arg(0), 0}));
  call.ret(static_cast<std::uint32_t>(volume->UnlockBox()));
}

// (this, level, locked box out, box, flags)
void lock_volume_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DVolumeTexture9>(call, process);
  const std::uint32_t level = call.arg(1);
  const BoxLock lock = box_lock(call, 2);
  D3DVOLUME_DESC desc = empty_volume_desc();
  texture->GetLevelDesc(level, &desc);
  D3DLOCKED_BOX locked{};
  const HRESULT result = texture->LockBox(level, &locked, lock.region(), lock.flags);
  if (SUCCEEDED(result)) {
    finish_box_lock(call, process, lock, level, desc, locked);
  }
  call.ret(static_cast<std::uint32_t>(result));
}

// (this, level)
void unlock_volume_texture(abi::GuestCall &call, process::Process &process) {
  auto *const texture = self<IDirect3DVolumeTexture9>(call, process);
  const std::uint32_t level = call.arg(1);
  static_cast<void>(locks(process).close(process, {call.arg(0), level}));
  call.ret(static_cast<std::uint32_t>(texture->UnlockBox(level)));
}

} // namespace win32guest::d3d9
