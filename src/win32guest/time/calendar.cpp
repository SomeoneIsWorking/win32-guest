#include "win32guest/time/calendar.hpp"

#include <chrono>
#include <ctime>

namespace win32guest::time {
namespace {

constexpr std::uint64_t kPerMillisecond = 10'000;
constexpr std::uint64_t kPerDay = 86'400'000ULL * kPerMillisecond;
constexpr std::uint64_t kUnixEpochFileTime = 116444736000000000ULL;
// Days from 1601-01-01 to 1970-01-01.
constexpr std::int64_t kUnixEpochDays = 134774;

} // namespace

std::uint64_t file_time_from_unix(std::chrono::nanoseconds since_unix) {
  return kUnixEpochFileTime + static_cast<std::uint64_t>(since_unix.count() / 100);
}

std::optional<SystemTime> to_system_time(std::uint64_t file_time) {
  if (file_time >= 0x8000000000000000ULL) {
    return std::nullopt;
  }
  const auto days = static_cast<std::int64_t>(file_time / kPerDay);
  const std::chrono::year_month_day date{std::chrono::sys_days{std::chrono::days{days - kUnixEpochDays}}};
  const std::chrono::weekday weekday{std::chrono::sys_days{std::chrono::days{days - kUnixEpochDays}}};
  const std::uint64_t in_day = (file_time % kPerDay) / kPerMillisecond;
  return SystemTime{static_cast<std::uint16_t>(static_cast<int>(date.year())),
                    static_cast<std::uint16_t>(static_cast<unsigned>(date.month())),
                    static_cast<std::uint16_t>(weekday.c_encoding()),
                    static_cast<std::uint16_t>(static_cast<unsigned>(date.day())),
                    static_cast<std::uint16_t>(in_day / 3'600'000),
                    static_cast<std::uint16_t>(in_day / 60'000 % 60),
                    static_cast<std::uint16_t>(in_day / 1'000 % 60),
                    static_cast<std::uint16_t>(in_day % 1'000)};
}

std::optional<std::uint64_t> to_file_time(const SystemTime &time) {
  const std::chrono::year_month_day date{
      std::chrono::year{time[0]}, std::chrono::month{time[1]}, std::chrono::day{time[3]}};
  if (time[0] < 1601 || time[0] > 30827 || !date.ok() || time[4] > 23 || time[5] > 59 || time[6] > 59 ||
      time[7] > 999) {
    return std::nullopt;
  }
  const std::int64_t days = std::chrono::sys_days{date}.time_since_epoch().count() + kUnixEpochDays;
  const std::uint64_t in_day = ((time[4] * 60ULL + time[5]) * 60ULL + time[6]) * 1000ULL + time[7];
  return static_cast<std::uint64_t>(days) * kPerDay + in_day * kPerMillisecond;
}

std::int32_t local_offset_minutes(std::uint64_t file_time) {
  const auto seconds = static_cast<std::time_t>(
      (static_cast<std::int64_t>(file_time) - static_cast<std::int64_t>(kUnixEpochFileTime)) / 10'000'000);
  std::tm local{};
  localtime_r(&seconds, &local);
  return static_cast<std::int32_t>(local.tm_gmtoff / 60);
}

} // namespace win32guest::time
