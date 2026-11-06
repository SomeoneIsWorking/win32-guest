#include "win32guest/services/iphlpapi_adapters.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/net/network_adapters.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <net/if_arp.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <stdexcept>
#include <vector>

namespace win32guest::services {
namespace {

// IP_ADAPTER_ADDRESSES_LH on x86.
constexpr std::uint32_t kAdapterBytes = 376;
constexpr std::uint32_t kAdapterIndex = 0x04;
constexpr std::uint32_t kAdapterNext = 0x08;
constexpr std::uint32_t kAdapterName = 0x0c;
constexpr std::uint32_t kAdapterFirstUnicast = 0x10;
constexpr std::uint32_t kAdapterDnsSuffix = 0x20;
constexpr std::uint32_t kAdapterDescription = 0x24;
constexpr std::uint32_t kAdapterFriendlyName = 0x28;
constexpr std::uint32_t kAdapterPhysicalAddress = 0x2c;
constexpr std::uint32_t kAdapterPhysicalLength = 0x34;
constexpr std::uint32_t kAdapterFlags = 0x38;
constexpr std::uint32_t kAdapterMtu = 0x3c;
constexpr std::uint32_t kAdapterType = 0x40;
constexpr std::uint32_t kAdapterOperStatus = 0x44;
// IP_ADAPTER_UNICAST_ADDRESS_LH on x86.
constexpr std::uint32_t kUnicastBytes = 48;
constexpr std::uint32_t kUnicastNext = 0x08;
constexpr std::uint32_t kUnicastSockaddr = 0x0c;
constexpr std::uint32_t kUnicastSockaddrLength = 0x10;
constexpr std::uint32_t kUnicastPrefixLength = 0x2c;

constexpr std::uint32_t kFamilyUnspecified = 0;
// The only flag taken: its prefix list stays empty, and a guest that walks one sees none.
constexpr std::uint32_t kFlagIncludePrefix = 0x10;
constexpr std::uint32_t kIpv4Enabled = 0x80;
constexpr std::uint32_t kIpv6Enabled = 0x100;
constexpr std::uint32_t kTypeOther = 1;
constexpr std::uint32_t kTypeEthernet = 6;
constexpr std::uint32_t kTypeLoopback = 24;
constexpr std::uint32_t kOperUp = 1;
constexpr std::uint32_t kOperDown = 2;

// The list as the guest will see it at `base`: pointers are guest addresses.
class AdapterBlock {
public:
  explicit AdapterBlock(std::uint32_t base) : base_(base) {}

  // The offset of `size` zeroed, aligned bytes.
  std::uint32_t reserve(std::uint32_t size) {
    const auto offset = static_cast<std::uint32_t>((bytes_.size() + kAlignment - 1) & ~(kAlignment - 1));
    bytes_.resize(offset + size);
    return offset;
  }
  void put(std::uint32_t offset, std::uint32_t value) {
    std::memcpy(bytes_.data() + offset, &value, sizeof(value));
  }
  // Points the field at `offset` to the block's `target`.
  void link(std::uint32_t offset, std::uint32_t target) {
    put(offset, base_ + target);
  }
  void put_bytes(std::uint32_t offset, std::span<const std::uint8_t> data) {
    std::ranges::copy(data, bytes_.begin() + offset);
  }
  [[nodiscard]] std::uint32_t text(std::string_view value) {
    const std::uint32_t offset = reserve(static_cast<std::uint32_t>(value.size()) + 1);
    std::ranges::copy(value, bytes_.begin() + offset);
    return offset;
  }
  [[nodiscard]] std::uint32_t wide_text(std::u16string_view value) {
    const auto size = static_cast<std::uint32_t>((value.size() + 1) * sizeof(char16_t));
    const std::uint32_t offset = reserve(size);
    std::memcpy(bytes_.data() + offset, value.data(), value.size() * sizeof(char16_t));
    return offset;
  }
  [[nodiscard]] std::span<const std::uint8_t> bytes() const {
    return bytes_;
  }

private:
  static constexpr std::size_t kAlignment = 8;

  std::uint32_t base_;
  std::vector<std::uint8_t> bytes_;
};

std::uint32_t adapter_type(const net::NetworkAdapter &adapter) {
  switch (adapter.hardware_type) {
  case ARPHRD_ETHER:
    return kTypeEthernet;
  case ARPHRD_LOOPBACK:
    return kTypeLoopback;
  default:
    return kTypeOther;
  }
}

std::uint32_t protocol_flags(const net::NetworkAdapter &adapter) {
  std::uint32_t flags = 0;
  for (const net::AdapterAddress &address : adapter.addresses) {
    flags |= address.address.storage.ss_family == AF_INET ? kIpv4Enabled : kIpv6Enabled;
  }
  return flags;
}

void add_unicast_list(AdapterBlock &block,
                      std::uint32_t adapter_offset,
                      const net::NetworkAdapter &adapter,
                      std::uint32_t family) {
  std::uint32_t link_field = adapter_offset + kAdapterFirstUnicast;
  for (const net::AdapterAddress &address : adapter.addresses) {
    const std::vector<std::uint8_t> guest = net::guest_address(address.address);
    std::uint16_t guest_family = 0;
    std::memcpy(&guest_family, guest.data(), sizeof(guest_family));
    if (family != kFamilyUnspecified && family != guest_family) {
      continue;
    }
    const std::uint32_t unicast = block.reserve(kUnicastBytes);
    const std::uint32_t sockaddr_offset = block.reserve(static_cast<std::uint32_t>(guest.size()));
    block.put(unicast, kUnicastBytes);
    block.link(unicast + kUnicastSockaddr, sockaddr_offset);
    block.put(unicast + kUnicastSockaddrLength, static_cast<std::uint32_t>(guest.size()));
    block.put_bytes(unicast + kUnicastPrefixLength, std::array{address.prefix_length});
    block.put_bytes(sockaddr_offset, guest);
    block.link(link_field, unicast);
    link_field = unicast + kUnicastNext;
  }
}

void add_adapters(AdapterBlock &block, std::uint32_t family) {
  std::optional<std::uint32_t> previous;
  for (const net::NetworkAdapter &adapter : net::network_adapters()) {
    const std::uint32_t offset = block.reserve(kAdapterBytes);
    if (previous) {
      block.link(*previous + kAdapterNext, offset);
    }
    previous = offset;
    block.put(offset, kAdapterBytes);
    block.put(offset + kAdapterIndex, adapter.index);
    block.put_bytes(offset + kAdapterPhysicalAddress, adapter.hardware_address);
    block.put(offset + kAdapterPhysicalLength, adapter.hardware_address_length);
    block.put(offset + kAdapterFlags, protocol_flags(adapter));
    block.put(offset + kAdapterMtu, adapter.mtu);
    block.put(offset + kAdapterType, adapter_type(adapter));
    block.put(offset + kAdapterOperStatus, adapter.running ? kOperUp : kOperDown);
    const std::u16string label = wide(adapter.name);
    block.link(offset + kAdapterName, block.text(adapter.name));
    block.link(offset + kAdapterDnsSuffix, block.wide_text(u""));
    block.link(offset + kAdapterDescription, block.wide_text(label));
    block.link(offset + kAdapterFriendlyName, block.wide_text(label));
    add_unicast_list(block, offset, adapter, family);
  }
}

// (family, flags, reserved, addresses, size in and out); returns the error itself.
void get_adapters_addresses(abi::GuestCall &call, process::Process & /*process*/) {
  const std::uint32_t family = call.arg(0);
  if ((call.arg(1) & ~kFlagIncludePrefix) != 0) {
    throw std::runtime_error(std::format("GetAdaptersAddresses flags {:#x} are not implemented", call.arg(1)));
  }
  if (family != kFamilyUnspecified && family != net::kGuestInet && family != net::kGuestInet6) {
    call.ret(kErrorInvalidParameter);
    return;
  }
  const std::uint32_t size_address = call.arg(4);
  AdapterBlock block(call.arg(3));
  add_adapters(block, family);
  const auto needed = static_cast<std::uint32_t>(block.bytes().size());
  if (needed == 0) {
    call.ret(kErrorNoData);
    return;
  }
  if (call.arg(3) == 0 || load32(call.memory(), size_address) < needed) {
    store32(call.memory(), size_address, needed);
    call.ret(kErrorBufferOverflow);
    return;
  }
  call.ret(call.memory().write(call.arg(3), block.bytes()) ? kErrorSuccess : kErrorInvalidParameter);
}

constexpr std::array kServices{
    imports::Service{{"iphlpapi.dll", "GetAdaptersAddresses"}, get_adapters_addresses, 5},
};

} // namespace

std::span<const imports::Service> iphlpapi_adapters() {
  return kServices;
}

} // namespace win32guest::services
