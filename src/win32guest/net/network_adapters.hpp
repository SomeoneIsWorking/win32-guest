#pragma once

#include "win32guest/net/socket_address.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace win32guest::net {

struct AdapterAddress {
  HostAddress address;
  std::uint8_t prefix_length;
};

// One host network interface as IP Helper describes an adapter.
struct NetworkAdapter {
  std::string name;
  std::uint32_t index = 0;
  std::uint32_t mtu = 0;
  std::uint16_t hardware_type = 0; // ARPHRD_*
  bool running = false;
  std::array<std::uint8_t, 8> hardware_address{};
  std::uint32_t hardware_address_length = 0;
  std::vector<AdapterAddress> addresses;
};

// The host's interfaces in the order it lists them. Throws std::runtime_error when it cannot.
[[nodiscard]] std::vector<NetworkAdapter> network_adapters();

} // namespace win32guest::net
