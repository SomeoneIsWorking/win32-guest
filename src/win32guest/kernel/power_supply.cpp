#include "win32guest/kernel/power_supply.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace win32guest::kernel {
namespace {

constexpr std::uint64_t kMicroPerMilli = 1000;

std::optional<std::string> text(const std::filesystem::path &file) {
  std::ifstream in(file);
  std::string value;
  if (!(in >> value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<std::uint64_t> number(const std::filesystem::path &file) {
  std::ifstream in(file);
  std::uint64_t value = 0;
  if (!(in >> value)) {
    return std::nullopt;
  }
  return value;
}

// Energy in mWh: energy_* directly, or charge_* (uAh) at the present voltage (uV).
std::optional<std::uint32_t> energy_mwh(const std::filesystem::path &supply, const std::string &which) {
  if (const auto energy = number(supply / ("energy_" + which))) {
    return static_cast<std::uint32_t>(*energy / kMicroPerMilli);
  }
  const auto charge = number(supply / ("charge_" + which));
  const auto voltage = number(supply / "voltage_now");
  if (!charge || !voltage) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(*charge * *voltage / kMicroPerMilli / kMicroPerMilli / kMicroPerMilli);
}

} // namespace

PowerSupply host_power_supply() {
  PowerSupply supply{true, false, false, false, 0, 0, 0};
  bool mains_seen = false;
  bool mains_online = false;
  std::error_code error;
  for (const auto &entry : std::filesystem::directory_iterator("/sys/class/power_supply", error)) {
    const std::filesystem::path &path = entry.path();
    const std::string type = text(path / "type").value_or("");
    if (type == "Mains") {
      mains_seen = true;
      mains_online = mains_online || number(path / "online").value_or(0) != 0;
      continue;
    }
    if (type != "Battery" || text(path / "scope").value_or("System") == "Device" ||
        number(path / "present").value_or(1) == 0) {
      continue;
    }
    const std::string status = text(path / "status").value_or("Unknown");
    supply.battery_present = true;
    supply.charging = status == "Charging";
    supply.discharging = status == "Discharging";
    supply.max_capacity_mwh += energy_mwh(path, "full").value_or(0);
    supply.remaining_capacity_mwh += energy_mwh(path, "now").value_or(0);
    const auto power = number(path / "power_now");
    const auto rate = static_cast<std::int32_t>(power.value_or(0) / kMicroPerMilli);
    supply.rate_mw += supply.discharging ? -rate : rate;
  }
  if (mains_seen) {
    supply.ac_online = mains_online;
  } else if (supply.battery_present) {
    supply.ac_online = !supply.discharging;
  }
  return supply;
}

} // namespace win32guest::kernel
