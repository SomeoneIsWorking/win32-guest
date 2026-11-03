#pragma once

#include <sys/socket.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace win32guest::net {

// Winsock's address families where they differ from the host's.
inline constexpr std::uint16_t kGuestInet = 2;
inline constexpr std::uint16_t kGuestInet6 = 23;

// The host family for a guest family; nullopt for one the host sockets do not take.
[[nodiscard]] std::optional<int> host_family(std::uint32_t guest_family);

struct HostAddress {
  sockaddr_storage storage{};
  socklen_t length = 0;
};

// A guest sockaddr as the host's; nullopt for an unsupported family or a short length.
[[nodiscard]] std::optional<HostAddress> host_address(std::span<const std::uint8_t> guest);
// The guest sockaddr bytes of a host address.
[[nodiscard]] std::vector<std::uint8_t> guest_address(const HostAddress &host);

} // namespace win32guest::net
