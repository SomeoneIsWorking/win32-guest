#include "win32guest/services/gdi32_objects.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/gdi/objects.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>

namespace win32guest::services {
namespace {

using gdi::DeviceContext;
using process::Process;

constexpr std::uint32_t kInvalidColor = 0xffffffff; // CLR_INVALID
constexpr std::uint32_t kObjPen = 1;
constexpr std::uint32_t kObjBrush = 2;
constexpr std::uint32_t kObjFont = 6;
constexpr std::uint32_t kObjBitmap = 7;
constexpr std::uint32_t kBiRgb = 0;
constexpr std::uint32_t kDibRgbColors = 0;

// (name, ...): every DC here is a memory DC; the display DC draws nowhere yet.
void create_dc(abi::GuestCall &call, Process &process) {
  call.ret(process.gdi_handles().insert(std::make_shared<DeviceContext>()));
}

// (dc)
void delete_dc(abi::GuestCall &call, Process &process) {
  if (process.gdi_handles().get<DeviceContext>(call.arg(0)) == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  call.ret(process.gdi_handles().remove(call.arg(0)) ? 1 : 0);
}

// (object): a stock object stays.
void delete_object(abi::GuestCall &call, Process &process) {
  gdi::GdiHandles &handles = process.gdi_handles();
  const std::shared_ptr<gdi::GdiObject> object = handles.object(call.arg(0));
  if (object == nullptr) {
    call.ret(0);
    return;
  }
  if (std::dynamic_pointer_cast<gdi::StockObject>(object) != nullptr) {
    call.ret(1);
    return;
  }
  if (const auto bitmap = std::dynamic_pointer_cast<gdi::Bitmap>(object); bitmap != nullptr) {
    memory::GuestHeaps &heaps = process.heaps();
    static_cast<void>(heaps.free(process.gdi_handles().dib_heap(heaps), bitmap->layout().pixels));
  }
  call.ret(handles.remove(call.arg(0)) ? 1 : 0);
}

// (index)
void get_stock_object(abi::GuestCall &call, Process &process) {
  call.ret(process.gdi_handles().stock(call.arg(0)));
}

// (dc, object): the selection the object replaces.
void select_object(abi::GuestCall &call, Process &process) {
  gdi::GdiHandles &handles = process.gdi_handles();
  const auto dc = handles.get<DeviceContext>(call.arg(0));
  const std::uint32_t handle = call.arg(1);
  const std::shared_ptr<gdi::GdiObject> object = handles.object(handle);
  if (dc == nullptr || object == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  std::uint32_t *slot = &dc->brush;
  if (std::dynamic_pointer_cast<gdi::Font>(object) != nullptr) {
    slot = &dc->font;
  } else if (std::dynamic_pointer_cast<gdi::Bitmap>(object) != nullptr) {
    slot = &dc->bitmap;
  } else if (std::dynamic_pointer_cast<gdi::StockObject>(object) == nullptr) {
    throw std::runtime_error("SelectObject of this GDI object is not modelled");
  }
  const std::uint32_t previous = *slot;
  *slot = handle;
  call.ret(previous);
}

// (dc, object type)
void get_current_object(abi::GuestCall &call, Process &process) {
  const auto dc = process.gdi_handles().get<DeviceContext>(call.arg(0));
  if (dc == nullptr) {
    call.ret(0);
    return;
  }
  switch (call.arg(1)) {
  case kObjPen:
    call.ret(dc->pen);
    return;
  case kObjBrush:
    call.ret(dc->brush);
    return;
  case kObjFont:
    call.ret(dc->font);
    return;
  case kObjBitmap:
    call.ret(dc->bitmap);
    return;
  default:
    call.ret(0);
    return;
  }
}

// One DC field a Set* call replaces, answering the old value.
template <std::uint32_t DeviceContext::*Field, std::uint32_t Failure>
void set_field(abi::GuestCall &call, Process &process) {
  const auto dc = process.gdi_handles().get<DeviceContext>(call.arg(0));
  if (dc == nullptr) {
    call.ret(Failure);
    return;
  }
  const std::uint32_t previous = (*dc).*Field;
  (*dc).*Field = call.arg(1);
  call.ret(previous);
}

// ()
void gdi_flush(abi::GuestCall &call, Process & /*process*/) {
  call.ret(1);
}

// (dc, BITMAPINFO, usage, bits out, section, offset): the pixels are a guest block.
void create_dib_section(abi::GuestCall &call, Process &process) {
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t info = call.arg(1);
  if (call.arg(2) != kDibRgbColors || call.arg(4) != 0) {
    throw std::runtime_error("CreateDIBSection over a palette or a file mapping is not modelled");
  }
  const auto width = static_cast<std::int32_t>(load32(memory, info + 4));
  const auto height = static_cast<std::int32_t>(load32(memory, info + 8));
  const std::uint32_t planes_and_bits = load32(memory, info + 12);
  const auto bits = static_cast<std::uint16_t>(planes_and_bits >> 16);
  if (load32(memory, info + 16) != kBiRgb) {
    throw std::runtime_error("CreateDIBSection of a compressed or bitfield format is not modelled");
  }
  if (width <= 0 || height == 0) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  const std::uint32_t stride = ((static_cast<std::uint32_t>(width) * bits + 31) / 32) * 4;
  memory::GuestHeaps &heaps = process.heaps();
  const std::optional<std::uint32_t> pixels = heaps.allocate(
      process.gdi_handles().dib_heap(heaps), stride * static_cast<std::uint32_t>(std::abs(height)), true);
  if (!pixels) {
    call.set_last_error(kErrorNotEnoughMemory);
    call.ret(0);
    return;
  }
  lucent::debug("gdi", "CreateDIBSection {}x{} {} bpp at {:#x}", width, height, bits, *pixels);
  if (call.arg(3) != 0) {
    store32(memory, call.arg(3), *pixels);
  }
  call.ret(process.gdi_handles().insert(std::make_shared<gdi::Bitmap>(gdi::Bitmap::Layout{
      .width = width, .height = height, .bits_per_pixel = bits, .stride = stride, .pixels = *pixels})));
}

constexpr std::array kServices{
    imports::Service{{"gdi32.dll", "CreateCompatibleDC"}, create_dc, 1},
    imports::Service{{"gdi32.dll", "CreateDCA"}, create_dc, 4},
    imports::Service{{"gdi32.dll", "DeleteDC"}, delete_dc, 1},
    imports::Service{{"gdi32.dll", "DeleteObject"}, delete_object, 1},
    imports::Service{{"gdi32.dll", "GetStockObject"}, get_stock_object, 1},
    imports::Service{{"gdi32.dll", "SelectObject"}, select_object, 2},
    imports::Service{{"gdi32.dll", "GetCurrentObject"}, get_current_object, 2},
    imports::Service{{"gdi32.dll", "SetTextColor"}, set_field<&DeviceContext::text_color, kInvalidColor>, 2},
    imports::Service{{"gdi32.dll", "SetBkColor"}, set_field<&DeviceContext::background_color, kInvalidColor>, 2},
    imports::Service{{"gdi32.dll", "SetBkMode"}, set_field<&DeviceContext::background_mode, 0>, 2},
    imports::Service{{"gdi32.dll", "SetMapMode"}, set_field<&DeviceContext::map_mode, 0>, 2},
    imports::Service{{"gdi32.dll", "SetTextAlign"}, set_field<&DeviceContext::text_align, 0xffffffff>, 2},
    imports::Service{{"gdi32.dll", "GdiFlush"}, gdi_flush, 0},
    imports::Service{{"gdi32.dll", "CreateDIBSection"}, create_dib_section, 6},
};

} // namespace

std::span<const imports::Service> gdi32_objects() {
  return kServices;
}

} // namespace win32guest::services
