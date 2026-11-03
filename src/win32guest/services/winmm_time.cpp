#include "win32guest/services/winmm_time.hpp"

#include "win32guest/process/process.hpp"

#include <array>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kTimerNoError = 0;
constexpr std::uint32_t kTimerNoCanDo = 97;

void time_get_time(abi::GuestCall &call, process::Process &process) {
  call.ret(static_cast<std::uint32_t>(process.clock().tick_count()));
}

// The process clock already has millisecond resolution, so a period only needs to be valid.
void time_period(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0) == 0 ? kTimerNoCanDo : kTimerNoError);
}

constexpr std::array kServices{
    imports::Service{{"winmm.dll", "timeGetTime"}, time_get_time, 0},
    imports::Service{{"winmm.dll", "timeBeginPeriod"}, time_period, 1},
    imports::Service{{"winmm.dll", "timeEndPeriod"}, time_period, 1},
};

} // namespace

std::span<const imports::Service> winmm_time() {
  return kServices;
}

} // namespace win32guest::services
