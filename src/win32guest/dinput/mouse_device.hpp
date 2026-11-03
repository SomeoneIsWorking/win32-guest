#pragma once

#include "win32guest/dinput/mouse_format.hpp"
#include "win32guest/user/raw_mouse.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

namespace win32guest::dinput {

// DIDEVICEOBJECTDATA without uAppData, which only action maps set.
struct DeviceRecord {
  std::uint32_t offset;
  std::uint32_t data;
  std::uint32_t time;
  std::uint32_t sequence;
};

// The window a device follows and the DISCL_* flags it was given.
struct Cooperation {
  std::uint32_t window = 0;
  std::uint32_t flags = 0;
};

// GUID_SysMouse as one IDirectInputDevice8W sees it: buffered relative axes and buttons read from
// the raw mouse while acquired. Every call returns its DirectInput result code; `foreground` is the
// window Windows would say is in the foreground.
class MouseDevice final : public user::MouseSink, public std::enable_shared_from_this<MouseDevice> {
public:
  std::uint32_t set_data_format(const MouseFormat &format);
  std::uint32_t set_buffer_size(std::uint32_t records);
  // DIPROPAXISMODE_ABS or _REL.
  std::uint32_t set_axis_mode(std::uint32_t mode);
  std::uint32_t set_cooperative_level(Cooperation cooperation);
  std::uint32_t acquire(user::RawMouse &mouse, std::uint32_t foreground);
  std::uint32_t unacquire(user::RawMouse &mouse);
  std::uint32_t poll(user::RawMouse &mouse, std::uint32_t foreground);

  struct ReadRequest {
    std::uint32_t count;
    bool remove; // false leaves the records buffered
  };
  struct Read {
    std::uint32_t result;
    std::vector<DeviceRecord> records;
  };
  // Up to `request.count` buffered records, oldest first.
  Read read(user::RawMouse &mouse, std::uint32_t foreground, ReadRequest request);

  void receive(const user::MouseChange &change) override;

private:
  // Ends an acquisition the foreground window no longer allows; the next call then reports the
  // input as lost.
  void follow_foreground(user::RawMouse &mouse, std::uint32_t foreground);
  // DI_OK while acquired, or why not.
  std::uint32_t acquired_result();
  void buffer(std::optional<std::uint32_t> offset, std::uint32_t data, const user::MouseChange &change);

  std::optional<MouseFormat> format_;
  std::uint32_t buffer_size_ = 0;
  Cooperation cooperation_;
  bool acquired_ = false;
  bool lost_ = false;
  bool overflowed_ = false;
  std::deque<DeviceRecord> records_;
};

} // namespace win32guest::dinput
