#include "win32guest/net/socket_option.hpp"

#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#include <array>

namespace win32guest::net {
namespace {

constexpr std::uint32_t kSolSocket = 0xffff;
constexpr std::uint32_t kIpProtoIp = 0;
constexpr std::uint32_t kIpProtoTcp = 6;

struct Entry {
  GuestOption guest;
  HostOption host;
};

constexpr std::array kOptions{
    Entry{{kSolSocket, 0x0004}, {SOL_SOCKET, SO_REUSEADDR, OptionForm::Integer}},
    Entry{{kSolSocket, 0xfffffffb}, {SOL_SOCKET, SO_REUSEADDR, OptionForm::HostDefault}},
    Entry{{kSolSocket, 0x0008}, {SOL_SOCKET, SO_KEEPALIVE, OptionForm::Integer}},
    Entry{{kSolSocket, 0x0020}, {SOL_SOCKET, SO_BROADCAST, OptionForm::Integer}},
    Entry{{kSolSocket, 0x0080}, {SOL_SOCKET, SO_LINGER, OptionForm::Linger}},
    Entry{{kSolSocket, 0x1001}, {SOL_SOCKET, SO_SNDBUF, OptionForm::Integer}},
    Entry{{kSolSocket, 0x1002}, {SOL_SOCKET, SO_RCVBUF, OptionForm::Integer}},
    Entry{{kSolSocket, 0x1005}, {SOL_SOCKET, SO_SNDTIMEO, OptionForm::Milliseconds}},
    Entry{{kSolSocket, 0x1006}, {SOL_SOCKET, SO_RCVTIMEO, OptionForm::Milliseconds}},
    Entry{{kSolSocket, 0x1007}, {SOL_SOCKET, SO_ERROR, OptionForm::Integer}},
    Entry{{kSolSocket, 0x1008}, {SOL_SOCKET, SO_TYPE, OptionForm::Integer}},
    Entry{{kIpProtoIp, 3}, {IPPROTO_IP, IP_TOS, OptionForm::Integer}},
    Entry{{kIpProtoIp, 4}, {IPPROTO_IP, IP_TTL, OptionForm::Integer}},
    Entry{{kIpProtoIp, 9}, {IPPROTO_IP, IP_MULTICAST_IF, OptionForm::Bytes}},
    Entry{{kIpProtoIp, 10}, {IPPROTO_IP, IP_MULTICAST_TTL, OptionForm::Integer}},
    Entry{{kIpProtoIp, 11}, {IPPROTO_IP, IP_MULTICAST_LOOP, OptionForm::Integer}},
    Entry{{kIpProtoIp, 12}, {IPPROTO_IP, IP_ADD_MEMBERSHIP, OptionForm::Bytes}},
    Entry{{kIpProtoIp, 13}, {IPPROTO_IP, IP_DROP_MEMBERSHIP, OptionForm::Bytes}},
    Entry{{kIpProtoTcp, 1}, {IPPROTO_TCP, TCP_NODELAY, OptionForm::Integer}},
};

} // namespace

GuestOption winsock2_option(GuestOption winsock1) {
  // winsock.h IP_MULTICAST_IF (2) through IP_DONTFRAGMENT (9), in order.
  constexpr std::array<std::uint32_t, 8> kWinsock2Names{9, 10, 11, 12, 13, 4, 3, 14};
  if (winsock1.level != kIpProtoIp || winsock1.name < 2 || winsock1.name > 9) {
    return winsock1;
  }
  return {winsock1.level, kWinsock2Names.at(winsock1.name - 2)};
}

std::optional<HostOption> host_option(GuestOption option) {
  for (const Entry &entry : kOptions) {
    if (entry.guest.level == option.level && entry.guest.name == option.name) {
      return entry.host;
    }
  }
  return std::nullopt;
}

} // namespace win32guest::net
