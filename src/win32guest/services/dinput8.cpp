#include "win32guest/services/dinput8.hpp"

#include "win32guest/com/guid.hpp"
#include "win32guest/dinput/mouse_format.hpp"
#include "win32guest/dinput/results.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <array>
#include <format>
#include <stdexcept>

namespace win32guest::services {
namespace {

using abi::GuestCall;
using imports::Service;
using process::Process;
using namespace win32guest::dinput;

constexpr std::uint32_t kDirectInputVersion = 0x0800;
constexpr std::uint32_t kGameControllers = 4; // DI8DEVCLASS_GAMECTRL
constexpr std::uint32_t kPropertyBufferSize = 1;
constexpr std::uint32_t kPropertyAxisMode = 2;
constexpr std::uint32_t kPropertyHeaderBytes = 16;
constexpr std::uint32_t kPropertyDwordBytes = 20;
constexpr std::uint32_t kHowDevice = 0; // DIPH_DEVICE
constexpr std::uint32_t kObjectDataBytes = 20;
constexpr std::uint32_t kPeek = 0x1; // DIGDD_PEEK
constexpr std::uint32_t kInfinite = 0xffffffff;

constexpr com::Guid kIidDirectInput8W = com::guid("BF798031-483A-4DA2-AA99-5D64ED369700");
constexpr com::Guid kSysMouse = com::guid("6F1D2B60-D5A0-11CF-BFC7-444553540000");
constexpr com::Guid kSysKeyboard = com::guid("6F1D2B61-D5A0-11CF-BFC7-444553540000");

std::span<const Service> direct_input_slots();
std::span<const Service> device_slots();

std::uint32_t foreground(Process &process) {
  return process.windows().role(user::WindowRole::Foreground);
}

// (instance, version, IID, out, outer)
void direct_input8_create(GuestCall &call, Process &process) {
  const std::uint32_t version = call.arg(1);
  const std::optional<com::Guid> iid = com::load_guid(call.memory(), call.arg(2));
  const std::uint32_t out = call.arg(3);
  if (out == 0 || !iid) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  store32(call.memory(), out, 0);
  if (call.arg(4) != 0) {
    call.ret(kDiErrNoAggregation);
    return;
  }
  if (version != kDirectInputVersion) {
    call.ret(version < kDirectInputVersion ? kDiErrOldVersion : kDiErrBetaVersion);
    return;
  }
  if (*iid != kIidDirectInput8W) {
    lucent::warn("dinput", "DirectInput8Create for {}: no such interface", com::guid_text(*iid));
    call.ret(kDiErrNoInterface);
    return;
  }
  store32(
      call.memory(), out, process.direct_input().add_root(process.memory(), process.thunks(), direct_input_slots()));
  call.ret(kDiOk);
}

// (this)
void add_ref(GuestCall &call, Process &process) {
  call.ret(process.direct_input().add_reference(call.arg(0)));
}

// (this)
void release(GuestCall &call, Process &process) {
  call.ret(process.direct_input().release(call.arg(0), process.raw_mouse()));
}

// (this, device GUID, out, outer)
void create_device(GuestCall &call, Process &process) {
  const std::optional<com::Guid> device = com::load_guid(call.memory(), call.arg(1));
  const std::uint32_t out = call.arg(2);
  if (out == 0 || !device) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  store32(call.memory(), out, 0);
  if (call.arg(3) != 0) {
    call.ret(kDiErrNoAggregation);
    return;
  }
  if (*device == kSysKeyboard) {
    throw std::runtime_error("the DirectInput system keyboard is not modelled");
  }
  if (*device != kSysMouse) {
    lucent::warn("dinput", "CreateDevice({}): no such device", com::guid_text(*device));
    call.ret(kDiErrDeviceNotRegistered);
    return;
  }
  store32(call.memory(), out, process.direct_input().add_mouse(process.memory(), process.thunks(), device_slots()));
  lucent::debug("dinput", "system mouse {:#x}", load32(call.memory(), out));
  call.ret(kDiOk);
}

// (this, device class, callback, reference, flags). Game controllers are XInput's: none is offered
// here.
void enum_devices(GuestCall &call, Process & /*process*/) {
  if (call.arg(1) != kGameControllers) {
    throw std::runtime_error(std::format("EnumDevices of device class {} is not modelled", call.arg(1)));
  }
  call.ret(kDiOk);
}

// (this, property GUID or number, DIPROPHEADER)
void set_property(GuestCall &call, Process &process) {
  MouseDevice &mouse = process.direct_input().mouse(call.arg(0));
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t property = call.arg(1);
  const std::uint32_t header = call.arg(2);
  if (header == 0) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  const std::uint32_t size = load32(memory, header);
  const std::uint32_t header_size = load32(memory, header + 4);
  const std::uint32_t how = load32(memory, header + 12);
  if (property != kPropertyBufferSize && property != kPropertyAxisMode) {
    throw std::runtime_error(std::format("SetProperty({:#x}) on the DirectInput mouse is not modelled", property));
  }
  if (size != kPropertyDwordBytes || header_size != kPropertyHeaderBytes || how != kHowDevice) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  const std::uint32_t value = load32(memory, header + kPropertyHeaderBytes);
  call.ret(property == kPropertyBufferSize ? mouse.set_buffer_size(value) : mouse.set_axis_mode(value));
}

// (this)
void acquire(GuestCall &call, Process &process) {
  call.ret(process.direct_input().mouse(call.arg(0)).acquire(process.raw_mouse(), foreground(process)));
}

// (this)
void unacquire(GuestCall &call, Process &process) {
  call.ret(process.direct_input().mouse(call.arg(0)).unacquire(process.raw_mouse()));
}

// (this, record size, records, in: capacity / out: count, flags). Null records with an infinite
// capacity flushes the buffer.
void get_device_data(GuestCall &call, Process &process) {
  MouseDevice &mouse = process.direct_input().mouse(call.arg(0));
  const memory::AddressSpace &memory = call.memory();
  const std::uint32_t records = call.arg(2);
  const std::uint32_t inout = call.arg(3);
  const std::uint32_t flags = call.arg(4);
  if (call.arg(1) != kObjectDataBytes || inout == 0 || (flags & ~kPeek) != 0) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  const std::uint32_t capacity = load32(memory, inout);
  if (records == 0 && capacity != kInfinite && capacity != 0) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  const MouseDevice::Read read =
      mouse.read(process.raw_mouse(), foreground(process), {.count = capacity, .remove = (flags & kPeek) == 0});
  if ((read.result & 0x80000000U) != 0) {
    store32(memory, inout, 0);
    call.ret(read.result);
    return;
  }
  if (records != 0) {
    for (std::size_t i = 0; i < read.records.size(); ++i) {
      const DeviceRecord &record = read.records.at(i);
      const std::uint32_t at = records + static_cast<std::uint32_t>(i) * kObjectDataBytes;
      store32(memory, at, record.offset);
      store32(memory, at + 4, record.data);
      store32(memory, at + 8, record.time);
      store32(memory, at + 12, record.sequence);
      store32(memory, at + 16, 0);
    }
  }
  store32(memory, inout, static_cast<std::uint32_t>(read.records.size()));
  call.ret(read.result);
}

// (this, DIDATAFORMAT)
void set_data_format(GuestCall &call, Process &process) {
  MouseDevice &mouse = process.direct_input().mouse(call.arg(0));
  const std::optional<MouseFormat> format = load_mouse_format(call.memory(), call.arg(1));
  if (!format) {
    call.ret(kDiErrInvalidParam);
    return;
  }
  call.ret(mouse.set_data_format(*format));
}

// (this, window, DISCL flags)
void set_cooperative_level(GuestCall &call, Process &process) {
  MouseDevice &mouse = process.direct_input().mouse(call.arg(0));
  const std::uint32_t window = call.arg(1);
  if (window != 0 && !process.windows().get(window)) {
    call.ret(kEHandle);
    return;
  }
  call.ret(mouse.set_cooperative_level({.window = window, .flags = call.arg(2)}));
}

// (this)
void poll(GuestCall &call, Process &process) {
  call.ret(process.direct_input().mouse(call.arg(0)).poll(process.raw_mouse(), foreground(process)));
}

#define WIN32GUEST_DINPUT_SLOT(I, M, handler, arguments)                                                               \
  Service {                                                                                                            \
    {"dinput8.dll", #I "::" #M}, handler, arguments                                                                    \
  }
#define WIN32GUEST_DINPUT_PENDING(I, M) WIN32GUEST_DINPUT_SLOT(I, M, nullptr, 0)

constexpr std::array kExports{
    Service{{"dinput8.dll", "DirectInput8Create"}, direct_input8_create, 5},
};

constexpr std::array kDirectInput8W{
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, QueryInterface),
    WIN32GUEST_DINPUT_SLOT(IDirectInput8W, AddRef, add_ref, 1),
    WIN32GUEST_DINPUT_SLOT(IDirectInput8W, Release, release, 1),
    WIN32GUEST_DINPUT_SLOT(IDirectInput8W, CreateDevice, create_device, 4),
    WIN32GUEST_DINPUT_SLOT(IDirectInput8W, EnumDevices, enum_devices, 5),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, GetDeviceStatus),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, RunControlPanel),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, Initialize),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, FindDevice),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, EnumDevicesBySemantics),
    WIN32GUEST_DINPUT_PENDING(IDirectInput8W, ConfigureDevices),
};

constexpr std::array kDirectInputDevice8W{
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, QueryInterface),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, AddRef, add_ref, 1),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, Release, release, 1),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetCapabilities),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, EnumObjects),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetProperty),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, SetProperty, set_property, 3),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, Acquire, acquire, 1),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, Unacquire, unacquire, 1),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetDeviceState),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, GetDeviceData, get_device_data, 5),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, SetDataFormat, set_data_format, 2),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, SetEventNotification),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, SetCooperativeLevel, set_cooperative_level, 3),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetObjectInfo),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetDeviceInfo),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, RunControlPanel),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, Initialize),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, CreateEffect),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, EnumEffects),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetEffectInfo),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetForceFeedbackState),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, SendForceFeedbackCommand),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, EnumCreatedEffectObjects),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, Escape),
    WIN32GUEST_DINPUT_SLOT(IDirectInputDevice8W, Poll, poll, 1),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, SendDeviceData),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, EnumEffectsInFile),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, WriteEffectToFile),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, BuildActionMap),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, SetActionMap),
    WIN32GUEST_DINPUT_PENDING(IDirectInputDevice8W, GetImageInfo),
};

std::span<const Service> direct_input_slots() {
  return kDirectInput8W;
}

std::span<const Service> device_slots() {
  return kDirectInputDevice8W;
}

} // namespace

void add_dinput8_services(imports::Catalog &catalog) {
  catalog.add(kExports);
  catalog.add_slots(kDirectInput8W);
  catalog.add_slots(kDirectInputDevice8W);
}

} // namespace win32guest::services
