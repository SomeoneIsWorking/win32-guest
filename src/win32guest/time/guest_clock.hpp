#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

namespace win32guest::time {

// The one source of time the guest sees, so no two guest-visible clocks can drift apart. The
// counters since the process started (performance counter, tick count) stand still while the host
// holds the guest paused (a Pause scope), so a game measures no step across a host dialog; the wall
// clock (file time, system and local time) stays the host's.
class GuestClock {
public:
  static constexpr std::uint64_t kPerformanceFrequency = 10'000'000;

  GuestClock();

  // FILETIME: 100 ns intervals since 1601-01-01 UTC.
  [[nodiscard]] std::uint64_t file_time() const;
  // Ticks of kPerformanceFrequency since the process started, less the time paused.
  [[nodiscard]] std::uint64_t performance_counter() const;
  // Milliseconds since the process started, less the time paused; GetTickCount takes the low 32 bits.
  [[nodiscard]] std::uint64_t tick_count() const;
  // file_time() when the process started.
  [[nodiscard]] std::uint64_t start_file_time() const {
    return start_file_time_;
  }

  // The counters stand still from construction to destruction; scopes may nest.
  class Pause {
  public:
    explicit Pause(GuestClock &clock);
    ~Pause();
    Pause(const Pause &) = delete;
    Pause &operator=(const Pause &) = delete;
    Pause(Pause &&) = delete;
    Pause &operator=(Pause &&) = delete;

  private:
    GuestClock &clock_;
  };

private:
  using Clock = std::chrono::steady_clock;

  // Host time since the start that the guest's counters have run.
  [[nodiscard]] Clock::duration running() const;
  void pause();
  void resume();

  Clock::time_point start_;
  std::uint64_t start_file_time_;
  mutable std::mutex mutex_;
  Clock::duration paused_{};                      // closed pauses
  std::optional<Clock::time_point> paused_since_; // the open pause
  std::uint32_t pause_depth_ = 0;
};

} // namespace win32guest::time
