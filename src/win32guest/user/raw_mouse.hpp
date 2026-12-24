#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace win32guest::user {

// One change of the host mouse, as raw input reports it: relative motion in mickeys, wheel
// movement in WHEEL_DELTA units, or one button going down or up.
struct MouseChange {
  enum class Kind : std::uint8_t { Motion, Wheel, Button };
  Kind kind;
  std::int32_t x = 0;         // Motion: horizontal mickeys
  std::int32_t y = 0;         // Motion: vertical mickeys; Wheel: the wheel's travel
  std::uint32_t button = 0;   // Button: 0 left, 1 right, 2 middle, 3 and 4 the side buttons
  bool pressed = false;       // Button
  std::uint32_t window = 0;   // Motion and Button: the id of the host window under the host's pointer
  std::uint32_t time = 0;     // the tick count it happened at
  std::uint32_t sequence = 0; // the raw mouse numbers its changes in order
};

// What receives the host mouse's changes while it listens.
class MouseSink {
public:
  MouseSink() = default;
  MouseSink(const MouseSink &) = delete;
  MouseSink &operator=(const MouseSink &) = delete;
  MouseSink(MouseSink &&) = delete;
  MouseSink &operator=(MouseSink &&) = delete;
  virtual ~MouseSink() = default;
  virtual void receive(const MouseChange &change) = 0;
};

// The host mouse fanned out to every live listener, in the order the host reported changes.
class RawMouse {
public:
  // `sink` gets each change published from now until it is destroyed or stops listening.
  void listen(const std::shared_ptr<MouseSink> &sink);
  void stop_listening(const MouseSink &sink);
  void publish(MouseChange change);

private:
  std::vector<std::weak_ptr<MouseSink>> sinks_;
  std::uint32_t sequence_ = 0;
};

} // namespace win32guest::user
