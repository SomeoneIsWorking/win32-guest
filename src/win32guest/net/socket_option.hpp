#pragma once

#include <cstdint>
#include <optional>

namespace win32guest::net {

// How a socket option's value is laid out on each side.
enum class OptionForm : std::uint8_t {
  Integer,      // a guest DWORD or BOOL, a host int
  Linger,       // two guest u_shorts, the host's two ints
  Milliseconds, // a guest DWORD of milliseconds, a host timeval
  Bytes,        // the same bytes on both sides (ip_mreq)
  HostDefault,  // SO_EXCLUSIVEADDRUSE: what a host socket already does without SO_REUSEADDR
};

struct HostOption {
  int level;
  int name;
  OptionForm form;
};

// A Winsock option as setsockopt and getsockopt name it.
struct GuestOption {
  std::uint32_t level;
  std::uint32_t name;
};

// WSOCK32's get/setsockopt take winsock.h's IPPROTO_IP option numbers, which winsock2.h renumbered;
// this is the Winsock 2 option they name.
[[nodiscard]] GuestOption winsock2_option(GuestOption winsock1);

// The host option for a Winsock option; nullopt for one not modelled.
[[nodiscard]] std::optional<HostOption> host_option(GuestOption option);

} // namespace win32guest::net
