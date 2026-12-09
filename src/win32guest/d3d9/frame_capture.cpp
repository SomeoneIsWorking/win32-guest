#include "win32guest/d3d9/frame_capture.hpp"

#include <utility>

namespace win32guest::d3d9 {

std::uint64_t FrameCapture::presented() const {
  const std::lock_guard lock(mutex_);
  return presented_;
}

std::optional<CapturedFrame> FrameCapture::next(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  const std::uint64_t seen = deliveries_;
  wanted_ = true;
  delivered_.wait_for(lock, timeout, [&] {
    return deliveries_ != seen || closed_;
  });
  wanted_ = false;
  return std::exchange(frame_, std::nullopt);
}

bool FrameCapture::wanted() const {
  const std::lock_guard lock(mutex_);
  return wanted_;
}

void FrameCapture::deliver(std::optional<CapturedFrame> frame) {
  const std::lock_guard lock(mutex_);
  frame_ = std::move(frame);
  ++deliveries_;
  delivered_.notify_all();
}

void FrameCapture::close() {
  const std::lock_guard lock(mutex_);
  closed_ = true;
  delivered_.notify_all();
}

void FrameCapture::count() {
  const std::lock_guard lock(mutex_);
  ++presented_;
}

} // namespace win32guest::d3d9
