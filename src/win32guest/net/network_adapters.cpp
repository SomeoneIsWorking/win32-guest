#include "win32guest/net/network_adapters.hpp"

#include <ifaddrs.h>
#include <linux/if_packet.h>
#include <net/if.h>
#include <netinet/in.h>

#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstring>
#include <format>
#include <fstream>
#include <memory>
#include <span>
#include <stdexcept>
#include <type_traits>

namespace win32guest::net {
namespace {

struct InterfaceListDeleter {
  void operator()(ifaddrs *list) const {
    freeifaddrs(list);
  }
};

NetworkAdapter &adapter_named(std::vector<NetworkAdapter> &adapters, const ifaddrs &entry) {
  const auto found = std::ranges::find(adapters, entry.ifa_name, &NetworkAdapter::name);
  if (found != adapters.end()) {
    return *found;
  }
  NetworkAdapter &adapter = adapters.emplace_back();
  adapter.name = entry.ifa_name;
  adapter.index = if_nametoindex(entry.ifa_name);
  adapter.running = (entry.ifa_flags & IFF_RUNNING) != 0;
  std::ifstream(std::format("/sys/class/net/{}/mtu", adapter.name)) >> adapter.mtu;
  return adapter;
}

void add_hardware_address(NetworkAdapter &adapter, const sockaddr_ll &link) {
  adapter.hardware_type = link.sll_hatype;
  adapter.hardware_address_length = std::min<std::uint32_t>(link.sll_halen, adapter.hardware_address.size());
  std::copy_n(link.sll_addr, adapter.hardware_address_length, adapter.hardware_address.begin());
}

std::uint8_t prefix_length(std::span<const std::uint8_t> mask) {
  std::uint8_t bits = 0;
  for (const std::uint8_t byte : mask) {
    bits += static_cast<std::uint8_t>(std::popcount(byte));
  }
  return bits;
}

template <class Address> void add_address(NetworkAdapter &adapter, const ifaddrs &entry, std::size_t mask_offset) {
  AdapterAddress added{};
  std::memcpy(&added.address.storage, entry.ifa_addr, sizeof(Address));
  added.address.length = sizeof(Address);
  if (entry.ifa_netmask != nullptr) {
    const auto *const mask = reinterpret_cast<const std::uint8_t *>(entry.ifa_netmask) + mask_offset;
    constexpr std::size_t kMaskBytes = std::is_same_v<Address, sockaddr_in> ? sizeof(in_addr) : sizeof(in6_addr);
    added.prefix_length = prefix_length(std::span(mask, kMaskBytes));
  }
  adapter.addresses.push_back(added);
}

} // namespace

std::vector<NetworkAdapter> network_adapters() {
  ifaddrs *raw = nullptr;
  if (getifaddrs(&raw) != 0) {
    throw std::runtime_error(std::format("getifaddrs failed with errno {}", errno));
  }
  const std::unique_ptr<ifaddrs, InterfaceListDeleter> list(raw);
  std::vector<NetworkAdapter> adapters;
  for (const ifaddrs *entry = list.get(); entry != nullptr; entry = entry->ifa_next) {
    if (entry->ifa_addr == nullptr) {
      continue;
    }
    NetworkAdapter &adapter = adapter_named(adapters, *entry);
    switch (entry->ifa_addr->sa_family) {
    case AF_PACKET:
      add_hardware_address(adapter, *reinterpret_cast<const sockaddr_ll *>(entry->ifa_addr));
      break;
    case AF_INET:
      add_address<sockaddr_in>(adapter, *entry, offsetof(sockaddr_in, sin_addr));
      break;
    case AF_INET6:
      add_address<sockaddr_in6>(adapter, *entry, offsetof(sockaddr_in6, sin6_addr));
      break;
    default:
      break;
    }
  }
  return adapters;
}

} // namespace win32guest::net
