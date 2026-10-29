#pragma once

#include <chrono>
#include <cstdint>

namespace win32guest::time {

// The one source of time the guest sees, so no two guest-visible clocks can drift apart.
class GuestClock {
public:
  static constexpr std::uint64_t kPerformanceFrequency = 10'000'000;

  GuestClock();

  // FILETIME: 100 ns intervals since 1601-01-01 UTC.
  [[nodiscard]] std::uint64_t file_time() const;
  // Ticks of kPerformanceFrequency since the process started.
  [[nodiscard]] std::uint64_t performance_counter() const;
  // Milliseconds since the process started; GetTickCount takes the low 32 bits.
  [[nodiscard]] std::uint64_t tick_count() const;
  // file_time() when the process started.
  [[nodiscard]] std::uint64_t start_file_time() const {
    return start_file_time_;
  }

private:
  std::chrono::steady_clock::time_point start_;
  std::uint64_t start_file_time_;
};

} // namespace win32guest::time
