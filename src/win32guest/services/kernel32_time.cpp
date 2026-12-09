#include "win32guest/services/kernel32_time.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/time/calendar.hpp"

#include <array>
#include <chrono>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

void get_system_time_as_file_time(abi::GuestCall &call, process::Process &process) {
  store64(call.memory(), call.arg(0), process.clock().file_time());
  call.ret(0);
}

void query_performance_counter(abi::GuestCall &call, process::Process &process) {
  store64(call.memory(), call.arg(0), process.clock().performance_counter());
  call.ret(1);
}

void query_performance_frequency(abi::GuestCall &call, process::Process & /*process*/) {
  store64(call.memory(), call.arg(0), time::GuestClock::kPerformanceFrequency);
  call.ret(1);
}

void get_tick_count(abi::GuestCall &call, process::Process &process) {
  call.ret(static_cast<std::uint32_t>(process.clock().tick_count()));
}

void get_tick_count64(abi::GuestCall &call, process::Process &process) {
  const std::uint64_t ticks = process.clock().tick_count();
  call.cpu().reg[kX86pEdx] = static_cast<std::uint32_t>(ticks >> 32);
  call.ret(static_cast<std::uint32_t>(ticks));
}

std::uint64_t load64(abi::GuestCall &call, std::uint32_t address) {
  return load32(call.memory(), address) | (static_cast<std::uint64_t>(load32(call.memory(), address + 4)) << 32);
}

time::SystemTime load_system_time(abi::GuestCall &call, std::uint32_t address) {
  time::SystemTime fields{};
  std::array<std::uint8_t, 16> bytes{};
  if (!call.memory().read(address, bytes)) {
    throw std::runtime_error("SYSTEMTIME is unmapped");
  }
  for (std::size_t i = 0; i < fields.size(); ++i) {
    fields[i] = static_cast<std::uint16_t>(bytes[i * 2] | (bytes[i * 2 + 1] << 8));
  }
  return fields;
}

void store_system_time(abi::GuestCall &call, std::uint32_t address, const time::SystemTime &fields) {
  std::array<std::uint8_t, 16> bytes{};
  for (std::size_t i = 0; i < fields.size(); ++i) {
    bytes[i * 2] = static_cast<std::uint8_t>(fields[i]);
    bytes[i * 2 + 1] = static_cast<std::uint8_t>(fields[i] >> 8);
  }
  if (!call.memory().write(address, bytes)) {
    throw std::runtime_error("SYSTEMTIME is unmapped");
  }
}

std::uint64_t to_local(std::uint64_t utc) {
  return utc + static_cast<std::uint64_t>(static_cast<std::int64_t>(time::local_offset_minutes(utc)) * 600'000'000LL);
}

std::uint64_t to_utc(std::uint64_t local) {
  return local -
         static_cast<std::uint64_t>(static_cast<std::int64_t>(time::local_offset_minutes(local)) * 600'000'000LL);
}

// A file time the clock or a valid SYSTEMTIME produced, which is always in range.
time::SystemTime in_range(std::uint64_t file_time) {
  if (auto fields = time::to_system_time(file_time)) {
    return *fields;
  }
  throw std::logic_error("a clock or SYSTEMTIME file time out of SYSTEMTIME's range");
}

void get_system_time(abi::GuestCall &call, process::Process &process) {
  store_system_time(call, call.arg(0), in_range(process.clock().file_time()));
  call.ret(0);
}

void get_local_time(abi::GuestCall &call, process::Process &process) {
  store_system_time(call, call.arg(0), in_range(to_local(process.clock().file_time())));
  call.ret(0);
}

void file_time_to_system_time(abi::GuestCall &call, process::Process & /*process*/) {
  const auto fields = time::to_system_time(load64(call, call.arg(0)));
  if (fields) {
    store_system_time(call, call.arg(1), *fields);
  }
  call.ret(fields ? 1 : 0);
}

void system_time_to_file_time(abi::GuestCall &call, process::Process & /*process*/) {
  const auto file_time = time::to_file_time(load_system_time(call, call.arg(0)));
  if (file_time) {
    store64(call.memory(), call.arg(1), *file_time);
  }
  call.ret(file_time ? 1 : 0);
}

void file_time_to_local_file_time(abi::GuestCall &call, process::Process & /*process*/) {
  store64(call.memory(), call.arg(1), to_local(load64(call, call.arg(0))));
  call.ret(1);
}

void local_file_time_to_file_time(abi::GuestCall &call, process::Process & /*process*/) {
  store64(call.memory(), call.arg(1), to_utc(load64(call, call.arg(0))));
  call.ret(1);
}

void system_time_to_tz_specific_local_time(abi::GuestCall &call, process::Process & /*process*/) {
  if (call.arg(0) != 0) {
    throw std::runtime_error("SystemTimeToTzSpecificLocalTime with an explicit time zone is not implemented");
  }
  const auto utc = time::to_file_time(load_system_time(call, call.arg(1)));
  if (utc) {
    store_system_time(call, call.arg(2), in_range(to_local(*utc)));
  }
  call.ret(utc ? 1 : 0);
}

// TIME_ZONE_INFORMATION for the host's current offset, with no daylight rule.
void get_time_zone_information(abi::GuestCall &call, process::Process &process) {
  std::vector<std::uint8_t> info(172, 0);
  if (!call.memory().write(call.arg(0), info)) {
    throw std::runtime_error("TIME_ZONE_INFORMATION is unmapped");
  }
  const std::int32_t bias = -time::local_offset_minutes(process.clock().file_time());
  store32(call.memory(), call.arg(0), static_cast<std::uint32_t>(bias));
  copy_wide(call.memory(), {call.arg(0) + 4, 32}, u"Local Standard Time");
  copy_wide(call.memory(), {call.arg(0) + 88, 32}, u"Local Daylight Time");
  call.ret(0); // TIME_ZONE_ID_UNKNOWN
}

// Creation, exit, kernel and user times; guest time is all user time, measured on the guest clock.
void get_times(abi::GuestCall &call, process::Process &process) {
  store64(call.memory(), call.arg(1), process.clock().start_file_time());
  store64(call.memory(), call.arg(2), 0);
  store64(call.memory(), call.arg(3), 0);
  store64(call.memory(), call.arg(4), process.clock().performance_counter());
  call.ret(1);
}

// Sleep(0) gives the rest of the slice to any thread that is ready, as Windows does. A longer sleep is
// a wait on no object, so process exit ends it as ExitProcess ends a sleeping thread.
void pause(abi::GuestCall &call, process::Process &process, std::uint32_t milliseconds) {
  if (milliseconds == 0) {
    static_cast<void>(process.guest_lock().yield());
    return;
  }
  static_cast<void>(process.wait(
      {.objects = {}, .all = false, .timeout = std::chrono::milliseconds(milliseconds), .thread = call.thread_id()}));
}

void sleep(abi::GuestCall &call, process::Process &process) {
  pause(call, process, call.arg(0));
  call.ret(0);
}

// No APC is ever queued to a guest thread, so an alertable sleep is an ordinary one.
void sleep_ex(abi::GuestCall &call, process::Process &process) {
  pause(call, process, call.arg(0));
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "GetSystemTimeAsFileTime"}, get_system_time_as_file_time, 1},
    imports::Service{{"kernel32.dll", "QueryPerformanceCounter"}, query_performance_counter, 1},
    imports::Service{{"kernel32.dll", "QueryPerformanceFrequency"}, query_performance_frequency, 1},
    imports::Service{{"kernel32.dll", "GetTickCount"}, get_tick_count, 0},
    imports::Service{{"kernel32.dll", "Sleep"}, sleep, 1},
    imports::Service{{"kernel32.dll", "SleepEx"}, sleep_ex, 2},
    imports::Service{{"kernel32.dll", "GetTickCount64"}, get_tick_count64, 0},
    imports::Service{{"kernel32.dll", "GetSystemTime"}, get_system_time, 1},
    imports::Service{{"kernel32.dll", "GetLocalTime"}, get_local_time, 1},
    imports::Service{{"kernel32.dll", "FileTimeToSystemTime"}, file_time_to_system_time, 2},
    imports::Service{{"kernel32.dll", "SystemTimeToFileTime"}, system_time_to_file_time, 2},
    imports::Service{{"kernel32.dll", "FileTimeToLocalFileTime"}, file_time_to_local_file_time, 2},
    imports::Service{{"kernel32.dll", "LocalFileTimeToFileTime"}, local_file_time_to_file_time, 2},
    imports::Service{{"kernel32.dll", "SystemTimeToTzSpecificLocalTime"}, system_time_to_tz_specific_local_time, 3},
    imports::Service{{"kernel32.dll", "GetTimeZoneInformation"}, get_time_zone_information, 1},
    imports::Service{{"kernel32.dll", "GetThreadTimes"}, get_times, 5},
    imports::Service{{"kernel32.dll", "GetProcessTimes"}, get_times, 5},
};

} // namespace

std::span<const imports::Service> kernel32_time() {
  return kServices;
}

} // namespace win32guest::services
