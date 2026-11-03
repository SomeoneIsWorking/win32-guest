#include "win32guest/services/winsock_startup.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint16_t kHighestVersion = 0x0202; // 2.2: the low byte is the major version
constexpr std::uint16_t kLowestVersion = 0x0101;
constexpr std::uint32_t kWsaVerNotSupported = 10092;
constexpr std::uint32_t kWsaNotInitialised = 10093;
constexpr std::uint32_t kErrorNoAccess = 998;
// WSADATA on x86: two versions, szDescription[257], szSystemStatus[129], two counts, a pointer.
constexpr std::uint32_t kWsaDataBytes = 400;
constexpr std::uint32_t kWsaDataDescription = 4;
constexpr std::uint32_t kWsaDataStatus = 4 + 257;
constexpr std::uint32_t kWsaDataMaxSockets = 4 + 257 + 129;
constexpr std::uint16_t kMaxSockets = 32767;
constexpr std::string_view kDescription = "WinSock 2.0";
constexpr std::string_view kStatus = "Running";

// A version word's (major, minor) as one comparable number.
std::uint32_t rank(std::uint16_t version) {
  return ((version & 0xffU) << 8) | (version >> 8);
}

// (requested version, WSADATA)
void wsa_startup(abi::GuestCall &call, process::Process &process) {
  const auto requested = static_cast<std::uint16_t>(call.arg(0));
  if (rank(requested) < rank(kLowestVersion)) {
    call.ret(kWsaVerNotSupported);
    return;
  }
  const std::uint16_t version = rank(requested) < rank(kHighestVersion) ? requested : kHighestVersion;
  std::vector<std::uint8_t> data(kWsaDataBytes, 0);
  data[0] = static_cast<std::uint8_t>(version);
  data[1] = static_cast<std::uint8_t>(version >> 8);
  data[2] = static_cast<std::uint8_t>(kHighestVersion);
  data[3] = static_cast<std::uint8_t>(kHighestVersion >> 8);
  std::ranges::copy(kDescription, data.begin() + kWsaDataDescription);
  std::ranges::copy(kStatus, data.begin() + kWsaDataStatus);
  data[kWsaDataMaxSockets] = static_cast<std::uint8_t>(kMaxSockets);
  data[kWsaDataMaxSockets + 1] = static_cast<std::uint8_t>(kMaxSockets >> 8);
  if (!call.memory().write(call.arg(1), data)) {
    call.ret(kErrorNoAccess);
    return;
  }
  process.winsock().start();
  call.ret(0);
}

void wsa_cleanup(abi::GuestCall &call, process::Process &process) {
  if (!process.winsock().stop()) {
    call.set_last_error(kWsaNotInitialised);
    call.ret(0xffffffff);
    return;
  }
  call.ret(0);
}

void wsa_get_last_error(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.last_error());
}

void wsa_set_last_error(abi::GuestCall &call, process::Process & /*process*/) {
  call.set_last_error(call.arg(0));
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"wsock32.dll", "#115"}, wsa_startup, 2},
    imports::Service{{"wsock32.dll", "#116"}, wsa_cleanup, 0},
    imports::Service{{"wsock32.dll", "#111"}, wsa_get_last_error, 0},
    imports::Service{{"wsock32.dll", "#112"}, wsa_set_last_error, 1},
    imports::Service{{"ws2_32.dll", "#115"}, wsa_startup, 2},
    imports::Service{{"ws2_32.dll", "#116"}, wsa_cleanup, 0},
    imports::Service{{"ws2_32.dll", "#111"}, wsa_get_last_error, 0},
    imports::Service{{"ws2_32.dll", "#112"}, wsa_set_last_error, 1},
};

} // namespace

std::span<const imports::Service> winsock_startup() {
  return kServices;
}

} // namespace win32guest::services
