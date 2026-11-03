#pragma once

#include <cstdint>
#include <optional>

namespace win32guest::kernel {

// The host's system power source as SYSTEM_BATTERY_STATE reports it; device batteries (a mouse, a
// pad) are not system batteries.
struct PowerSupply {
  bool ac_online;
  bool battery_present;
  bool charging;
  bool discharging;
  std::uint32_t max_capacity_mwh;
  std::uint32_t remaining_capacity_mwh;
  std::int32_t rate_mw; // negative while discharging
};

// Linux /sys/class/power_supply; a machine without a system battery is on AC.
[[nodiscard]] PowerSupply host_power_supply();

} // namespace win32guest::kernel
