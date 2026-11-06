#include "win32guest/services/winsock_addresses.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/net/socket_address.hpp"
#include "win32guest/net/winsock_error.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kSocketError = 0xffffffff;

// ADDRINFOA on x86.
constexpr std::uint32_t kAddrInfoBytes = 32;
constexpr std::uint32_t kInfoFlags = 0x00;
constexpr std::uint32_t kInfoFamily = 0x04;
constexpr std::uint32_t kInfoSocketType = 0x08;
constexpr std::uint32_t kInfoProtocol = 0x0c;
constexpr std::uint32_t kInfoAddressLength = 0x10;
constexpr std::uint32_t kInfoCanonicalName = 0x14;
constexpr std::uint32_t kInfoAddress = 0x18;
constexpr std::uint32_t kInfoNext = 0x1c;

// AI_* flags where Windows and the host number them differently.
struct LookupFlag {
  std::uint32_t guest;
  int host;
};
constexpr std::array kLookupFlags{
    LookupFlag{0x01, AI_PASSIVE},
    LookupFlag{0x02, AI_CANONNAME},
    LookupFlag{0x04, AI_NUMERICHOST},
    LookupFlag{0x08, AI_NUMERICSERV},
    LookupFlag{0x100, AI_ALL},
    LookupFlag{0x400, AI_ADDRCONFIG},
    LookupFlag{0x800, AI_V4MAPPED},
};

struct HostLookupDeleter {
  void operator()(addrinfo *list) const {
    ::freeaddrinfo(list);
  }
};
using HostLookup = std::unique_ptr<addrinfo, HostLookupDeleter>;

// "a.b.c.d[:port]" or "addr" and "[addr]:port", with the IPv6 scope when it has one.
std::optional<std::string> address_text(const net::HostAddress &host) {
  std::array<char, INET6_ADDRSTRLEN> text{};
  if (host.storage.ss_family == AF_INET) {
    const auto &inet = reinterpret_cast<const sockaddr_in &>(host.storage);
    if (inet_ntop(AF_INET, &inet.sin_addr, text.data(), text.size()) == nullptr) {
      return std::nullopt;
    }
    const std::uint16_t port = ntohs(inet.sin_port);
    return port == 0 ? std::string(text.data()) : std::format("{}:{}", text.data(), port);
  }
  const auto &inet6 = reinterpret_cast<const sockaddr_in6 &>(host.storage);
  if (inet_ntop(AF_INET6, &inet6.sin6_addr, text.data(), text.size()) == nullptr) {
    return std::nullopt;
  }
  std::string address = text.data();
  if (inet6.sin6_scope_id != 0) {
    address += std::format("%{}", inet6.sin6_scope_id);
  }
  const std::uint16_t port = ntohs(inet6.sin6_port);
  return port == 0 ? address : std::format("[{}]:{}", address, port);
}

// (address, its length, protocol info, text, text length in and out)
void wsa_address_to_string_w(abi::GuestCall &call, process::Process & /*process*/) {
  std::vector<std::uint8_t> guest(call.arg(1));
  const auto host = call.memory().read(call.arg(0), guest) ? net::host_address(guest) : std::nullopt;
  const auto text = host ? address_text(*host) : std::nullopt;
  if (!text) {
    call.set_last_error(kWsaEInval);
    call.ret(kSocketError);
    return;
  }
  const std::u16string characters = wide(*text);
  const auto needed = static_cast<std::uint32_t>(characters.size()) + 1;
  const std::uint32_t capacity = load32(call.memory(), call.arg(4));
  store32(call.memory(), call.arg(4), needed);
  if (capacity < needed) {
    call.set_last_error(kWsaEFault);
    call.ret(kSocketError);
    return;
  }
  copy_wide(call.memory(), {call.arg(3), capacity}, characters);
  call.ret(0);
}

// A guest ADDRINFOA as host hints; nullopt for a family the host sockets do not take.
std::optional<addrinfo> host_hints(const abi::GuestCall &call, std::uint32_t address) {
  addrinfo hints{};
  const std::uint32_t flags = load32(call.memory(), address + kInfoFlags);
  for (const LookupFlag &flag : kLookupFlags) {
    hints.ai_flags |= (flags & flag.guest) != 0 ? flag.host : 0;
  }
  const std::uint32_t family = load32(call.memory(), address + kInfoFamily);
  if (family != 0) {
    const auto host = net::host_family(family);
    if (!host) {
      return std::nullopt;
    }
    hints.ai_family = *host;
  }
  hints.ai_socktype = static_cast<int>(load32(call.memory(), address + kInfoSocketType));
  hints.ai_protocol = static_cast<int>(load32(call.memory(), address + kInfoProtocol));
  return hints;
}

// The whole result in one block at `base`: each entry, then its address and canonical name.
std::vector<std::uint8_t> guest_lookup(const addrinfo *list, std::uint32_t base) {
  std::vector<std::uint8_t> block;
  const auto put = [&block](std::uint32_t offset, std::uint32_t value) {
    std::memcpy(block.data() + offset, &value, sizeof(value));
  };
  std::optional<std::uint32_t> previous;
  for (const addrinfo *entry = list; entry != nullptr; entry = entry->ai_next) {
    net::HostAddress host;
    std::memcpy(&host.storage, entry->ai_addr, entry->ai_addrlen);
    host.length = entry->ai_addrlen;
    const std::vector<std::uint8_t> address = net::guest_address(host);
    const std::string name = entry->ai_canonname == nullptr ? std::string() : entry->ai_canonname;
    const auto offset = static_cast<std::uint32_t>(block.size());
    const std::uint32_t address_offset = offset + kAddrInfoBytes;
    const auto name_offset = address_offset + static_cast<std::uint32_t>(address.size());
    block.resize((name_offset + name.size() + 1 + 3) & ~std::size_t{3});
    put(offset + kInfoFamily, entry->ai_family == AF_INET ? net::kGuestInet : net::kGuestInet6);
    put(offset + kInfoSocketType, static_cast<std::uint32_t>(entry->ai_socktype));
    put(offset + kInfoProtocol, static_cast<std::uint32_t>(entry->ai_protocol));
    put(offset + kInfoAddressLength, static_cast<std::uint32_t>(address.size()));
    put(offset + kInfoAddress, base + address_offset);
    std::ranges::copy(address, block.begin() + address_offset);
    if (entry->ai_canonname != nullptr) {
      std::ranges::copy(name, block.begin() + name_offset);
      put(offset + kInfoCanonicalName, base + name_offset);
    }
    if (previous) {
      put(*previous + kInfoNext, base + offset);
    }
    previous = offset;
  }
  return block;
}

// (node, service, hints, result); the WSA code is both the return value and the last error.
void get_addr_info(abi::GuestCall &call, process::Process &process) {
  const auto finish = [&call](std::uint32_t error) {
    call.set_last_error(error);
    call.ret(error);
  };
  const std::optional<std::string> node =
      call.arg(0) == 0 ? std::nullopt : std::optional<std::string>(call.string_arg(0));
  const std::optional<std::string> service =
      call.arg(1) == 0 ? std::nullopt : std::optional<std::string>(call.string_arg(1));
  const auto hints = call.arg(2) == 0 ? std::optional<addrinfo>(addrinfo{}) : host_hints(call, call.arg(2));
  if (!hints) {
    finish(kWsaEAfNoSupport);
    return;
  }
  addrinfo *found = nullptr;
  int result = 0;
  {
    const process::GuestLock::Released released(process.guest_lock());
    result = ::getaddrinfo(node ? node->c_str() : nullptr, service ? service->c_str() : nullptr, &*hints, &found);
  }
  const HostLookup lookup(found);
  lucent::debug("net", "getaddrinfo(\"{}\", \"{}\") -> {}", node.value_or(""), service.value_or(""), result);
  if (result != 0) {
    finish(net::lookup_error(result));
    return;
  }
  const auto size = static_cast<std::uint32_t>(guest_lookup(lookup.get(), 0).size());
  const auto block = process.heaps().allocate(process.heaps().process_heap(), size, true);
  if (!block || !call.memory().write(*block, guest_lookup(lookup.get(), *block))) {
    finish(kErrorNotEnoughMemory);
    return;
  }
  store32(call.memory(), call.arg(3), *block);
  finish(0);
}

// (list): the list is the one block get_addr_info made.
void free_addr_info(abi::GuestCall &call, process::Process &process) {
  if (call.arg(0) != 0) {
    static_cast<void>(process.heaps().free(process.heaps().process_heap(), call.arg(0)));
  }
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"ws2_32.dll", "WSAAddressToStringW"}, wsa_address_to_string_w, 5},
    imports::Service{{"ws2_32.dll", "getaddrinfo"}, get_addr_info, 4},
    imports::Service{{"ws2_32.dll", "freeaddrinfo"}, free_addr_info, 1},
};

} // namespace

std::span<const imports::Service> winsock_addresses() {
  return kServices;
}

} // namespace win32guest::services
