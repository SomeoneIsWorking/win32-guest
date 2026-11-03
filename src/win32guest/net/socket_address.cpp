#include "win32guest/net/socket_address.hpp"

#include <netinet/in.h>

#include <algorithm>
#include <cstring>

namespace win32guest::net {
namespace {

// sockaddr_in and sockaddr_in6 have the same layout on both sides; only the family value differs.
constexpr std::size_t kInetBytes = sizeof(sockaddr_in);
constexpr std::size_t kInet6Bytes = sizeof(sockaddr_in6);

std::uint16_t family_of(std::span<const std::uint8_t> guest) {
  return static_cast<std::uint16_t>(guest[0] | (guest[1] << 8));
}

} // namespace

std::optional<int> host_family(std::uint32_t guest_family) {
  switch (guest_family) {
  case kGuestInet:
    return AF_INET;
  case kGuestInet6:
    return AF_INET6;
  default:
    return std::nullopt;
  }
}

std::optional<HostAddress> host_address(std::span<const std::uint8_t> guest) {
  if (guest.size() < 2) {
    return std::nullopt;
  }
  const auto family = host_family(family_of(guest));
  const std::size_t bytes = family == AF_INET ? kInetBytes : kInet6Bytes;
  if (!family || guest.size() < bytes) {
    return std::nullopt;
  }
  HostAddress host;
  std::memcpy(&host.storage, guest.data(), bytes);
  host.storage.ss_family = static_cast<sa_family_t>(*family);
  host.length = static_cast<socklen_t>(bytes);
  return host;
}

std::vector<std::uint8_t> guest_address(const HostAddress &host) {
  const std::size_t bytes = std::min<std::size_t>(host.length, sizeof host.storage);
  std::vector<std::uint8_t> guest(bytes);
  std::memcpy(guest.data(), &host.storage, bytes);
  if (bytes >= 2) {
    const std::uint16_t family = host.storage.ss_family == AF_INET6 ? kGuestInet6 : kGuestInet;
    guest[0] = static_cast<std::uint8_t>(family);
    guest[1] = static_cast<std::uint8_t>(family >> 8);
  }
  return guest;
}

} // namespace win32guest::net
