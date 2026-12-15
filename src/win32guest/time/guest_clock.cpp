#include "win32guest/time/guest_clock.hpp"

#include "win32guest/time/calendar.hpp"

#include <lucent/log.h>

namespace win32guest::time {

GuestClock::GuestClock() : start_(Clock::now()), start_file_time_(file_time()) {}

std::uint64_t GuestClock::file_time() const {
  return file_time_from_unix(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()));
}

GuestClock::Clock::duration GuestClock::running() const {
  const Clock::time_point now = Clock::now();
  const std::lock_guard lock(mutex_);
  return (paused_since_ ? *paused_since_ : now) - start_ - paused_;
}

std::uint64_t GuestClock::performance_counter() const {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(running()).count() / 100);
}

std::uint64_t GuestClock::tick_count() const {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(running()).count());
}

void GuestClock::pause() {
  const Clock::time_point now = Clock::now();
  const std::lock_guard lock(mutex_);
  if (pause_depth_++ == 0) {
    paused_since_ = now;
    lucent::debug("time",
                  "guest clock paused at {} ms",
                  std::chrono::duration_cast<std::chrono::milliseconds>(now - start_ - paused_).count());
  }
}

void GuestClock::resume() {
  const Clock::time_point now = Clock::now();
  const std::lock_guard lock(mutex_);
  if (--pause_depth_ != 0 || !paused_since_) {
    return;
  }
  const Clock::duration held = now - *paused_since_;
  paused_ += held;
  paused_since_.reset();
  lucent::debug("time",
                "guest clock resumes at {} ms after {} ms paused ({} ms in all)",
                std::chrono::duration_cast<std::chrono::milliseconds>(now - start_ - paused_).count(),
                std::chrono::duration_cast<std::chrono::milliseconds>(held).count(),
                std::chrono::duration_cast<std::chrono::milliseconds>(paused_).count());
}

GuestClock::Pause::Pause(GuestClock &clock) : clock_(clock) {
  clock_.pause();
}

GuestClock::Pause::~Pause() {
  clock_.resume();
}

} // namespace win32guest::time
