#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

namespace win32guest::d3d9 {

// One presented back buffer: rows of BGRA bytes, top first, opaque.
struct CapturedFrame {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint8_t> bgra;
};

// Hands a host tool the frame the guest presents next. Present runs on a guest thread and the tool
// on its own, so everything here is under one lock.
class FrameCapture {
public:
  // How many frames the guest has presented.
  [[nodiscard]] std::uint64_t presented() const;
  // The next frame presented within `timeout`; empty when none is, when it cannot be read back, or
  // once the guest has stopped.
  [[nodiscard]] std::optional<CapturedFrame> next(std::chrono::milliseconds timeout);

  // Present's side: whether a tool is waiting, then the frame it read for it, then the count.
  [[nodiscard]] bool wanted() const;
  void deliver(std::optional<CapturedFrame> frame);
  void count();
  // The guest has stopped presenting: a tool waiting for a frame, and every later one, gets none at once.
  void close();

private:
  mutable std::mutex mutex_;
  std::condition_variable delivered_;
  std::uint64_t presented_ = 0;
  std::uint64_t deliveries_ = 0;
  bool wanted_ = false;
  bool closed_ = false;
  std::optional<CapturedFrame> frame_;
};

} // namespace win32guest::d3d9
