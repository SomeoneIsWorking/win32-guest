#include "win32guest/dinput/mouse_device.hpp"

#include "win32guest/dinput/results.hpp"

#include <algorithm>
#include <stdexcept>

namespace win32guest::dinput {
namespace {

constexpr std::uint32_t kExclusive = 0x01;
constexpr std::uint32_t kNonExclusive = 0x02;
constexpr std::uint32_t kForeground = 0x04;
constexpr std::uint32_t kBackground = 0x08;
constexpr std::uint32_t kNoWindowsKey = 0x10;
constexpr std::uint32_t kAxisModeAbsolute = 0;
constexpr std::uint32_t kAxisModeRelative = 1;
constexpr std::uint32_t kButtonDown = 0x80;

// Exactly one of the two flags is set.
bool one_of(std::uint32_t flags, std::uint32_t first, std::uint32_t second) {
  return ((flags & first) != 0) != ((flags & second) != 0);
}

std::optional<std::uint32_t> axis_offset(const MouseFormat &format, MouseAxis axis) {
  return format.axes.at(static_cast<std::size_t>(axis));
}

} // namespace

std::uint32_t MouseDevice::set_data_format(const MouseFormat &format) {
  if (acquired_) {
    return kDiErrAcquired;
  }
  if (format.absolute_axes) {
    throw std::runtime_error("a DirectInput mouse with absolute axes is not modelled");
  }
  format_ = format;
  records_.clear();
  return kDiOk;
}

std::uint32_t MouseDevice::set_buffer_size(std::uint32_t records) {
  if (acquired_) {
    return kDiErrAcquired;
  }
  buffer_size_ = records;
  return kDiOk;
}

std::uint32_t MouseDevice::set_axis_mode(std::uint32_t mode) {
  if (acquired_) {
    return kDiErrAcquired;
  }
  if (mode == kAxisModeAbsolute) {
    throw std::runtime_error("a DirectInput mouse with absolute axes is not modelled");
  }
  return mode == kAxisModeRelative ? kDiOk : kDiErrInvalidParam;
}

std::uint32_t MouseDevice::set_cooperative_level(Cooperation cooperation) {
  const std::uint32_t flags = cooperation.flags;
  if ((flags & ~(kExclusive | kNonExclusive | kForeground | kBackground | kNoWindowsKey)) != 0 ||
      !one_of(flags, kExclusive, kNonExclusive) || !one_of(flags, kForeground, kBackground)) {
    return kDiErrInvalidParam;
  }
  if ((flags & kExclusive) != 0) {
    throw std::runtime_error("an exclusive DirectInput mouse is not modelled");
  }
  if ((flags & kForeground) != 0 && cooperation.window == 0) {
    return kDiErrInvalidParam;
  }
  if (acquired_) {
    return kDiErrAcquired;
  }
  cooperation_ = cooperation;
  return kDiOk;
}

std::uint32_t MouseDevice::acquire(user::RawMouse &mouse, std::uint32_t foreground) {
  if (!format_) {
    return kDiErrInvalidParam;
  }
  if (acquired_) {
    return kDiNoEffect;
  }
  if ((cooperation_.flags & kForeground) != 0 && cooperation_.window != foreground) {
    return kDiErrOtherAppHasPriority;
  }
  mouse.listen(shared_from_this());
  acquired_ = true;
  lost_ = false;
  return kDiOk;
}

std::uint32_t MouseDevice::unacquire(user::RawMouse &mouse) {
  lost_ = false;
  if (!acquired_) {
    return kDiNoEffect;
  }
  mouse.stop_listening(*this);
  acquired_ = false;
  return kDiOk;
}

std::uint32_t MouseDevice::poll(user::RawMouse &mouse, std::uint32_t foreground) {
  follow_foreground(mouse, foreground);
  const std::uint32_t result = acquired_result();
  return result == kDiOk ? kDiNoEffect : result;
}

MouseDevice::Read MouseDevice::read(user::RawMouse &mouse, std::uint32_t foreground, ReadRequest request) {
  follow_foreground(mouse, foreground);
  if (const std::uint32_t result = acquired_result(); result != kDiOk) {
    return {.result = result, .records = {}};
  }
  if (buffer_size_ == 0) {
    return {.result = kDiErrNotBuffered, .records = {}};
  }
  const auto taken = static_cast<std::ptrdiff_t>(std::min<std::size_t>(request.count, records_.size()));
  Read read{.result = overflowed_ ? kDiBufferOverflow : kDiOk, .records = {records_.begin(), records_.begin() + taken}};
  if (request.remove) {
    records_.erase(records_.begin(), records_.begin() + taken);
    overflowed_ = false;
  }
  return read;
}

void MouseDevice::receive(const user::MouseChange &change) {
  if (!format_) {
    throw std::logic_error("a mouse change reached a DirectInput mouse with no data format");
  }
  const MouseFormat &format = *format_;
  switch (change.kind) {
  case user::MouseChange::Kind::Motion:
    if (change.x != 0) {
      buffer(axis_offset(format, MouseAxis::X), static_cast<std::uint32_t>(change.x), change);
    }
    if (change.y != 0) {
      buffer(axis_offset(format, MouseAxis::Y), static_cast<std::uint32_t>(change.y), change);
    }
    break;
  case user::MouseChange::Kind::Wheel:
    buffer(axis_offset(format, MouseAxis::Wheel), static_cast<std::uint32_t>(change.y), change);
    break;
  case user::MouseChange::Kind::Button:
    if (change.button < kMouseButtons) {
      buffer(format.buttons.at(change.button), change.pressed ? kButtonDown : 0, change);
    }
    break;
  }
}

void MouseDevice::follow_foreground(user::RawMouse &mouse, std::uint32_t foreground) {
  if (acquired_ && (cooperation_.flags & kForeground) != 0 && cooperation_.window != foreground) {
    static_cast<void>(unacquire(mouse));
    records_.clear();
    lost_ = true;
  }
}

std::uint32_t MouseDevice::acquired_result() {
  if (acquired_) {
    return kDiOk;
  }
  if (lost_) {
    lost_ = false;
    return kDiErrInputLost;
  }
  return kDiErrNotAcquired;
}

void MouseDevice::buffer(std::optional<std::uint32_t> offset, std::uint32_t data, const user::MouseChange &change) {
  if (!offset) {
    return;
  }
  if (records_.size() >= buffer_size_) {
    overflowed_ = true;
    return;
  }
  records_.push_back({.offset = *offset, .data = data, .time = change.time, .sequence = change.sequence});
}

} // namespace win32guest::dinput
