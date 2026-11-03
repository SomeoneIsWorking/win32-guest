#include "win32guest/time/guest_clock.hpp"

#include "win32guest/time/calendar.hpp"

namespace win32guest::time {

GuestClock::GuestClock() : start_(std::chrono::steady_clock::now()), start_file_time_(file_time()) {}

std::uint64_t GuestClock::file_time() const {
  return file_time_from_unix(
      std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()));
}

std::uint64_t GuestClock::performance_counter() const {
  const auto elapsed = std::chrono::steady_clock::now() - start_;
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count() / 100);
}

std::uint64_t GuestClock::tick_count() const {
  const auto elapsed = std::chrono::steady_clock::now() - start_;
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}

} // namespace win32guest::time
