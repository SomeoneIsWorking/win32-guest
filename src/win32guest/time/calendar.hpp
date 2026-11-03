#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace win32guest::time {

// SYSTEMTIME's fields in order: year, month, day of week, day, hour, minute, second, milliseconds.
using SystemTime = std::array<std::uint16_t, 8>;

// FILETIME (100 ns since 1601-01-01) to the Gregorian calendar and back; empty for a date
// FileTimeToSystemTime or SystemTimeToFileTime would refuse.
[[nodiscard]] std::optional<SystemTime> to_system_time(std::uint64_t file_time);
[[nodiscard]] std::optional<std::uint64_t> to_file_time(const SystemTime &time);

// FILETIME of a host time given as the interval since the Unix epoch.
[[nodiscard]] std::uint64_t file_time_from_unix(std::chrono::nanoseconds since_unix);

// The host's offset from UTC, in minutes east, at `file_time`.
[[nodiscard]] std::int32_t local_offset_minutes(std::uint64_t file_time);

} // namespace win32guest::time
