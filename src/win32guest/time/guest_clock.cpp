#include "win32guest/time/guest_clock.hpp"

namespace win32guest::time {
namespace {

// 1601-01-01 to 1970-01-01 in 100 ns intervals.
constexpr std::uint64_t kUnixEpochFileTime = 116444736000000000ULL;

} // namespace

GuestClock::GuestClock() : start_(std::chrono::steady_clock::now()), start_file_time_(file_time()) {}

std::uint64_t GuestClock::file_time() const {
  const auto since_unix = std::chrono::system_clock::now().time_since_epoch();
  return kUnixEpochFileTime +
         static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(since_unix).count() / 100);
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
