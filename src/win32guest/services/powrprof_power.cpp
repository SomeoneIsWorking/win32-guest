#include "win32guest/services/powrprof_power.hpp"

#include "win32guest/kernel/power_supply.hpp"
#include "win32guest/kernel/processor_clocks.hpp"
#include "win32guest/kernel/processors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <format>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kSystemBatteryState = 5;
constexpr std::uint32_t kProcessorInformation = 11;
constexpr std::uint32_t kProcessorPowerPolicyCurrent = 22;
constexpr std::uint32_t kStatusSuccess = 0;
constexpr std::uint32_t kStatusBufferTooSmall = 0xc0000023;
constexpr std::uint32_t kStatusNotSupported = 0xc00000bb;
// SYSTEM_BATTERY_STATE: four BOOLEANs, three spare bytes and a tag, then six DWORDs.
constexpr std::uint32_t kBatteryStateBytes = 32;
constexpr std::uint32_t kBatteryUnknownTime = 0xffffffff;
// PROCESSOR_POWER_INFORMATION: Number, MaxMhz, CurrentMhz, MhzLimit, MaxIdleState, CurrentIdleState.
constexpr std::uint32_t kPowerInformationBytes = 24;

std::uint32_t battery_state(abi::GuestCall &call) {
  if (call.arg(3) == 0 || call.arg(4) < kBatteryStateBytes) {
    return kStatusBufferTooSmall;
  }
  const kernel::PowerSupply supply = kernel::host_power_supply();
  const std::uint32_t out = call.arg(3);
  const std::array<std::uint8_t, 8> flags{
      supply.ac_online, supply.battery_present, supply.charging, supply.discharging, 0, 0, 0, 0};
  if (!call.memory().write(out, flags)) {
    throw std::runtime_error("SYSTEM_BATTERY_STATE is unmapped");
  }
  const std::array<std::uint32_t, 6> fields{supply.max_capacity_mwh,
                                            supply.remaining_capacity_mwh,
                                            static_cast<std::uint32_t>(supply.rate_mw),
                                            supply.discharging ? kBatteryUnknownTime : 0,
                                            0,
                                            0};
  for (std::size_t field = 0; field < fields.size(); ++field) {
    store32(call.memory(), out + 8 + static_cast<std::uint32_t>(field * 4), fields.at(field));
  }
  return kStatusSuccess;
}

std::uint32_t processor_information(abi::GuestCall &call) {
  const std::uint32_t count = kernel::guest_processors().count;
  if (call.arg(3) == 0 || call.arg(4) < count * kPowerInformationBytes) {
    return kStatusBufferTooSmall;
  }
  const std::vector<kernel::ProcessorClock> clocks = kernel::processor_clocks(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t entry = call.arg(3) + i * kPowerInformationBytes;
    const kernel::ProcessorClock &clock = clocks.at(i);
    const std::array<std::uint32_t, 6> fields{i, clock.max_mhz, clock.current_mhz, clock.limit_mhz, 0, 0};
    for (std::size_t field = 0; field < fields.size(); ++field) {
      store32(call.memory(), entry + static_cast<std::uint32_t>(field * 4), fields.at(field));
    }
  }
  return kStatusSuccess;
}

// (level, input, input bytes, output, output bytes): an NTSTATUS.
void call_nt_power_information(abi::GuestCall &call, process::Process & /*process*/) {
  switch (call.arg(0)) {
  case kSystemBatteryState:
    call.ret(battery_state(call));
    return;
  case kProcessorInformation:
    call.ret(processor_information(call));
    return;
  case kProcessorPowerPolicyCurrent:
    // The legacy processor policy; no host has an equivalent to report.
    call.ret(kStatusNotSupported);
    return;
  default:
    throw std::runtime_error(std::format("CallNtPowerInformation level {} is not modelled", call.arg(0)));
  }
}

constexpr std::array kServices{
    imports::Service{{"powrprof.dll", "CallNtPowerInformation"}, call_nt_power_information, 5},
};

} // namespace

std::span<const imports::Service> powrprof_power() {
  return kServices;
}

} // namespace win32guest::services
