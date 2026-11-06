#include "win32guest/services/winsock_sockets.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/net/host_socket.hpp"
#include "win32guest/net/socket_address.hpp"
#include "win32guest/net/socket_option.hpp"
#include "win32guest/net/winsock_error.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

using abi::GuestCall;
using net::HostSocket;
using process::Process;

constexpr std::uint32_t kSocketError = 0xffffffff;
constexpr std::uint32_t kFionbio = 0x8004667e;
constexpr std::uint32_t kFionread = 0x4004667f;
// fd_set on x86: a count, then up to 64 SOCKETs.
constexpr std::uint32_t kFdSetSize = 64;
constexpr int kForever = -1;

// A failed call: the Winsock error in the thread's last error, SOCKET_ERROR (also INVALID_SOCKET)
// returned.
void fail(GuestCall &call, std::uint32_t error) {
  call.set_last_error(error);
  call.ret(kSocketError);
}

std::shared_ptr<HostSocket> socket_of(GuestCall &call, Process &process, unsigned index) {
  auto socket = process.handles().get<HostSocket>(call.arg(index));
  if (!socket) {
    call.set_last_error(kWsaENotSock);
  }
  return socket;
}

std::vector<std::uint8_t> guest_bytes(GuestCall &call, std::uint32_t address, std::uint32_t size) {
  std::vector<std::uint8_t> bytes(size);
  if (size != 0 && !call.memory().read(address, bytes)) {
    return {};
  }
  return bytes;
}

// Waits with the guest lock released until `entry` has its events; false on timeout.
bool wait_for(Process &process, pollfd entry, int timeout) {
  const process::GuestLock::Released released(process.guest_lock());
  int ready = 0;
  do {
    ready = poll(&entry, 1, timeout);
  } while (ready < 0 && errno == EINTR);
  return ready > 0;
}

int timeout_of(std::uint32_t milliseconds) {
  return milliseconds == 0 ? kForever : static_cast<int>(milliseconds);
}

// What a blocking socket waits for before it retries, and for how long in milliseconds (0: forever).
struct Readiness {
  short events;
  std::uint32_t timeout;
};

// Runs a host socket call, waiting first and retrying when a blocking socket would block.
template <class Operation>
ssize_t blocking(Process &process, const HostSocket &socket, Readiness ready, Operation operation) {
  for (;;) {
    const ssize_t result = operation();
    if (result >= 0 || errno != EAGAIN || !socket.blocking()) {
      return result;
    }
    if (!wait_for(process, {socket.descriptor(), ready.events, 0}, timeout_of(ready.timeout))) {
      errno = ETIMEDOUT;
      return -1;
    }
  }
}

// (family, type, protocol)
void socket_create(GuestCall &call, Process &process) {
  if (!process.winsock().started()) {
    fail(call, kWsaNotInitialised);
    return;
  }
  const auto family = net::host_family(call.arg(0));
  if (!family) {
    fail(call, kWsaEAfNoSupport);
    return;
  }
  const int descriptor =
      ::socket(*family, static_cast<int>(call.arg(1)) | SOCK_NONBLOCK | SOCK_CLOEXEC, static_cast<int>(call.arg(2)));
  if (descriptor < 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  const std::uint32_t handle = process.handles().insert(std::make_shared<HostSocket>(descriptor));
  lucent::debug("net", "socket({}, {}, {}) = {:#x}", call.arg(0), call.arg(1), call.arg(2), handle);
  call.ret(handle);
}

// (socket)
void close_socket(GuestCall &call, Process &process) {
  if (!socket_of(call, process, 0)) {
    call.ret(kSocketError);
    return;
  }
  process.handles().close(call.arg(0));
  call.ret(0);
}

// (socket, address, address length)
void bind_socket(GuestCall &call, Process &process) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  const auto address = net::host_address(guest_bytes(call, call.arg(1), call.arg(2)));
  if (!address) {
    fail(call, kWsaEFault);
    return;
  }
  if (::bind(socket->descriptor(), reinterpret_cast<const sockaddr *>(&address->storage), address->length) != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  call.ret(0);
}

// (socket, address, address length)
void connect_socket(GuestCall &call, Process &process) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  const auto address = net::host_address(guest_bytes(call, call.arg(1), call.arg(2)));
  if (!address) {
    fail(call, kWsaEFault);
    return;
  }
  if (::connect(socket->descriptor(), reinterpret_cast<const sockaddr *>(&address->storage), address->length) == 0) {
    call.ret(0);
    return;
  }
  if (errno != EINPROGRESS) {
    fail(call, net::winsock_error(errno));
    return;
  }
  if (!socket->blocking()) {
    fail(call, kWsaEWouldBlock);
    return;
  }
  wait_for(process, {socket->descriptor(), POLLOUT, 0}, kForever);
  int error = 0;
  socklen_t length = sizeof error;
  if (::getsockopt(socket->descriptor(), SOL_SOCKET, SO_ERROR, &error, &length) != 0) {
    error = errno;
  }
  if (error != 0) {
    fail(call, net::winsock_error(error));
    return;
  }
  call.ret(0);
}

// (socket, how): SD_RECEIVE, SD_SEND and SD_BOTH are the host's SHUT_* numbers.
void shutdown_socket(GuestCall &call, Process &process) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  if (::shutdown(socket->descriptor(), static_cast<int>(call.arg(1))) != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  call.ret(0);
}

// (socket, address, address length pointer): getsockname and getpeername.
template <auto HostName> void endpoint_name(GuestCall &call, Process &process) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  net::HostAddress address;
  address.length = sizeof address.storage;
  if (HostName(socket->descriptor(), reinterpret_cast<sockaddr *>(&address.storage), &address.length) != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  const std::vector<std::uint8_t> guest = net::guest_address(address);
  if (call.arg(2) == 0 || load32(call.memory(), call.arg(2)) < guest.size() ||
      !call.memory().write(call.arg(1), guest)) {
    fail(call, kWsaEFault);
    return;
  }
  store32(call.memory(), call.arg(2), static_cast<std::uint32_t>(guest.size()));
  call.ret(0);
}

// (socket, level, name, value, length)
void set_socket_option(GuestCall &call, Process &process, net::GuestOption guest) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  const auto option = net::host_option(guest);
  if (!option) {
    lucent::warn("net", "setsockopt level {:#x} option {:#x} is not modelled", guest.level, guest.name);
    fail(call, kWsaENoProtoOpt);
    return;
  }
  const std::vector<std::uint8_t> value = guest_bytes(call, call.arg(3), call.arg(4));
  if (value.empty()) {
    fail(call, kWsaEFault);
    return;
  }
  std::uint32_t word = 0;
  for (std::size_t i = 0; i < value.size() && i < 4; ++i) {
    word |= static_cast<std::uint32_t>(value[i]) << (8 * i);
  }
  int result = 0;
  switch (option->form) {
  case net::OptionForm::HostDefault:
    break;
  case net::OptionForm::Integer: {
    const int host = static_cast<int>(word);
    result = ::setsockopt(socket->descriptor(), option->level, option->name, &host, sizeof host);
    break;
  }
  case net::OptionForm::Linger: {
    const linger host{static_cast<int>(word & 0xffffU), static_cast<int>(word >> 16)};
    result = ::setsockopt(socket->descriptor(), option->level, option->name, &host, sizeof host);
    break;
  }
  case net::OptionForm::Milliseconds:
    // The host descriptor never blocks; the timeout bounds this layer's own waits.
    if (option->name == SO_RCVTIMEO) {
      socket->set_receive_timeout(word);
    } else {
      socket->set_send_timeout(word);
    }
    break;
  case net::OptionForm::Bytes:
    result = ::setsockopt(
        socket->descriptor(), option->level, option->name, value.data(), static_cast<socklen_t>(value.size()));
    break;
  }
  if (result != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  call.ret(0);
}

// (socket, level, name, value, length pointer)
void get_socket_option(GuestCall &call, Process &process, net::GuestOption guest) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  const auto option = net::host_option(guest);
  if (!option || option->form != net::OptionForm::Integer) {
    lucent::warn("net", "getsockopt level {:#x} option {:#x} is not modelled", guest.level, guest.name);
    fail(call, kWsaENoProtoOpt);
    return;
  }
  int host = 0;
  socklen_t length = sizeof host;
  if (::getsockopt(socket->descriptor(), option->level, option->name, &host, &length) != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  std::uint32_t value = static_cast<std::uint32_t>(host);
  if (option->name == SO_ERROR) {
    value = host == 0 ? 0 : net::winsock_error(host);
  }
  if (call.arg(4) == 0 || load32(call.memory(), call.arg(4)) < 4) {
    fail(call, kWsaEFault);
    return;
  }
  store32(call.memory(), call.arg(3), value);
  store32(call.memory(), call.arg(4), 4);
  call.ret(0);
}

// (socket, command, argument pointer)
void ioctl_socket(GuestCall &call, Process &process) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  switch (call.arg(1)) {
  case kFionbio:
    socket->set_blocking(load32(call.memory(), call.arg(2)) == 0);
    call.ret(0);
    return;
  case kFionread: {
    int pending = 0;
    if (::ioctl(socket->descriptor(), FIONREAD, &pending) != 0) {
      fail(call, net::winsock_error(errno));
      return;
    }
    store32(call.memory(), call.arg(2), static_cast<std::uint32_t>(pending));
    call.ret(0);
    return;
  }
  default:
    lucent::warn("net", "ioctlsocket command {:#x} is not modelled", call.arg(1));
    fail(call, kWsaEInval);
    return;
  }
}

// send and sendto: the guest bytes to `target`, or to the connected peer.
void transmit(GuestCall &call, Process &process, const std::optional<net::HostAddress> &target) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  const std::vector<std::uint8_t> data = guest_bytes(call, call.arg(1), call.arg(2));
  if (data.size() != call.arg(2)) {
    fail(call, kWsaEFault);
    return;
  }
  const auto flags = static_cast<int>(call.arg(3)) | MSG_NOSIGNAL;
  const ssize_t sent = blocking(process, *socket, {POLLOUT, socket->send_timeout()}, [&] {
    return target ? ::sendto(socket->descriptor(),
                             data.data(),
                             data.size(),
                             flags,
                             reinterpret_cast<const sockaddr *>(&target->storage),
                             target->length)
                  : ::send(socket->descriptor(), data.data(), data.size(), flags);
  });
  if (sent < 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  call.ret(static_cast<std::uint32_t>(sent));
}

// (socket, buffer, length, flags, address, address length)
void send_to(GuestCall &call, Process &process) {
  if (call.arg(4) == 0) {
    transmit(call, process, std::nullopt);
    return;
  }
  const auto target = net::host_address(guest_bytes(call, call.arg(4), call.arg(5)));
  if (!target) {
    fail(call, kWsaEFault);
    return;
  }
  transmit(call, process, target);
}

// (socket, buffer, length, flags)
void send_socket(GuestCall &call, Process &process) {
  transmit(call, process, std::nullopt);
}

// recv and recvfrom: a datagram longer than the buffer is truncated and reported as WSAEMSGSIZE.
void receive(GuestCall &call, Process &process, std::uint32_t address, std::uint32_t address_length) {
  const auto socket = socket_of(call, process, 0);
  if (!socket) {
    call.ret(kSocketError);
    return;
  }
  std::vector<std::uint8_t> data(call.arg(2));
  net::HostAddress from;
  iovec vector{data.data(), data.size()};
  msghdr message{};
  message.msg_name = &from.storage;
  message.msg_namelen = sizeof from.storage;
  message.msg_iov = &vector;
  message.msg_iovlen = 1;
  const ssize_t received = blocking(process, *socket, {POLLIN, socket->receive_timeout()}, [&] {
    return ::recvmsg(socket->descriptor(), &message, static_cast<int>(call.arg(3)));
  });
  if (received < 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  const auto stored = static_cast<std::uint32_t>(received);
  if (stored != 0 && !call.memory().write(call.arg(1), std::span(data).first(stored))) {
    fail(call, kWsaEFault);
    return;
  }
  if (address != 0 && address_length != 0) {
    from.length = message.msg_namelen;
    const std::vector<std::uint8_t> guest = net::guest_address(from);
    if (load32(call.memory(), address_length) < guest.size() || !call.memory().write(address, guest)) {
      fail(call, kWsaEFault);
      return;
    }
    store32(call.memory(), address_length, static_cast<std::uint32_t>(guest.size()));
  }
  if ((message.msg_flags & MSG_TRUNC) != 0) {
    fail(call, kWsaEMsgSize);
    return;
  }
  call.ret(stored);
}

// (socket, buffer, length, flags, address, address length pointer)
void receive_from(GuestCall &call, Process &process) {
  receive(call, process, call.arg(4), call.arg(5));
}

// (socket, buffer, length, flags)
void receive_socket(GuestCall &call, Process &process) {
  receive(call, process, 0, 0);
}

struct Watched {
  std::uint32_t handle;
  int descriptor;
};

// The sockets of a guest fd_set; nullopt when one is not a socket.
std::optional<std::vector<Watched>> read_set(GuestCall &call, Process &process, std::uint32_t set) {
  std::vector<Watched> sockets;
  if (set == 0) {
    return sockets;
  }
  const std::uint32_t count = std::min(load32(call.memory(), set), kFdSetSize);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t handle = load32(call.memory(), set + 4 + i * 4);
    const auto socket = process.handles().get<HostSocket>(handle);
    if (!socket) {
      return std::nullopt;
    }
    sockets.push_back({handle, socket->descriptor()});
  }
  return sockets;
}

void write_set(GuestCall &call, std::uint32_t set, const std::vector<std::uint32_t> &ready) {
  if (set == 0) {
    return;
  }
  store32(call.memory(), set, static_cast<std::uint32_t>(ready.size()));
  for (std::size_t i = 0; i < ready.size(); ++i) {
    store32(call.memory(), set + 4 + static_cast<std::uint32_t>(i * 4), ready[i]);
  }
}

// (ignored, read set, write set, except set, timeout)
void select_sockets(GuestCall &call, Process &process) {
  const std::array<std::uint32_t, 3> sets{call.arg(1), call.arg(2), call.arg(3)};
  constexpr std::array<short, 3> kEvents{POLLIN, POLLOUT, POLLPRI};
  std::array<std::vector<Watched>, 3> watched;
  std::size_t total = 0;
  for (std::size_t i = 0; i < sets.size(); ++i) {
    auto sockets = read_set(call, process, sets.at(i));
    if (!sockets) {
      fail(call, kWsaENotSock);
      return;
    }
    total += sockets->size();
    watched.at(i) = std::move(*sockets);
  }
  if (total == 0) {
    fail(call, kWsaEInval);
    return;
  }
  int timeout = kForever;
  if (call.arg(4) != 0) {
    const auto seconds = static_cast<std::int32_t>(load32(call.memory(), call.arg(4)));
    const auto microseconds = static_cast<std::int32_t>(load32(call.memory(), call.arg(4) + 4));
    timeout = static_cast<int>(seconds * 1000 + microseconds / 1000);
  }
  std::vector<pollfd> entries;
  for (std::size_t i = 0; i < watched.size(); ++i) {
    for (const Watched &socket : watched.at(i)) {
      entries.push_back({socket.descriptor, kEvents.at(i), 0});
    }
  }
  int ready = 0;
  {
    const process::GuestLock::Released released(process.guest_lock());
    do {
      ready = poll(entries.data(), entries.size(), timeout);
    } while (ready < 0 && errno == EINTR);
  }
  if (ready < 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  // A closed or failed socket reads as readable, and a failed connect shows in the except set.
  constexpr std::array<short, 3> kReady{POLLIN | POLLHUP | POLLERR, POLLOUT, POLLPRI | POLLERR};
  std::size_t entry = 0;
  std::uint32_t count = 0;
  for (std::size_t i = 0; i < watched.size(); ++i) {
    std::vector<std::uint32_t> set;
    for (const Watched &socket : watched.at(i)) {
      if ((entries.at(entry++).revents & kReady.at(i)) != 0) {
        set.push_back(socket.handle);
      }
    }
    count += static_cast<std::uint32_t>(set.size());
    write_set(call, sets.at(i), set);
  }
  call.ret(count);
}

// (socket, set): __WSAFDIsSet
void fd_is_set(GuestCall &call, Process & /*process*/) {
  const std::uint32_t set = call.arg(1);
  const std::uint32_t count = std::min(load32(call.memory(), set), kFdSetSize);
  for (std::uint32_t i = 0; i < count; ++i) {
    if (load32(call.memory(), set + 4 + i * 4) == call.arg(0)) {
      call.ret(1);
      return;
    }
  }
  call.ret(0);
}

void host_to_network_short(GuestCall &call, Process & /*process*/) {
  call.ret(htons(static_cast<std::uint16_t>(call.arg(0))));
}

void host_to_network_long(GuestCall &call, Process & /*process*/) {
  call.ret(htonl(call.arg(0)));
}

// (dotted address): BSD inet_addr, which the host's is
void internet_address(GuestCall &call, Process & /*process*/) {
  call.ret(::inet_addr(call.string_arg(0).c_str()));
}

// The calling thread's Winsock block of `kind`, made on its first use; 0 when the heap is exhausted.
std::uint32_t thread_buffer(GuestCall &call, Process &process, net::ThreadBuffer kind, std::uint32_t bytes) {
  std::uint32_t buffer = process.winsock().thread_buffer(call.thread_id(), kind);
  if (buffer == 0) {
    memory::GuestHeaps &heaps = process.heaps();
    const auto block = heaps.allocate(heaps.process_heap(), bytes, true);
    if (!block) {
      return 0;
    }
    buffer = *block;
    process.winsock().set_thread_buffer(call.thread_id(), kind, buffer);
  }
  return buffer;
}

// (address by value)
void internet_text(GuestCall &call, Process &process) {
  constexpr std::uint32_t kTextBytes = 16; // "255.255.255.255" and its terminator
  const std::uint32_t buffer = thread_buffer(call, process, net::ThreadBuffer::AddressText, kTextBytes);
  if (buffer == 0) {
    call.ret(0);
    return;
  }
  const std::uint32_t address = call.arg(0);
  const std::string text =
      std::format("{}.{}.{}.{}", address & 0xffU, (address >> 8) & 0xffU, (address >> 16) & 0xffU, address >> 24);
  copy_narrow(call.memory(), {buffer, kTextBytes}, text);
  call.ret(buffer);
}

// (name): the host's IPv4 addresses for `name`, as a hostent in the thread's own block
void host_by_name(GuestCall &call, Process &process) {
  // hostent on x86: h_name, h_aliases, h_addrtype and h_length (two shorts), h_addr_list.
  constexpr std::uint32_t kEntryBytes = 1024;
  constexpr std::uint32_t kHostentBytes = 16;
  constexpr std::size_t kMaxAddresses = 16;
  const std::string name = call.string_arg(0);
  std::vector<std::uint32_t> addresses;
  int result = 0;
  {
    const process::GuestLock::Released released(process.guest_lock());
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo *found = nullptr;
    result = ::getaddrinfo(name.c_str(), nullptr, &hints, &found);
    for (const addrinfo *entry = found; result == 0 && entry != nullptr && addresses.size() < kMaxAddresses;
         entry = entry->ai_next) {
      const std::uint32_t address = reinterpret_cast<const sockaddr_in *>(entry->ai_addr)->sin_addr.s_addr;
      if (std::ranges::find(addresses, address) == addresses.end()) {
        addresses.push_back(address);
      }
    }
    if (found != nullptr) {
      ::freeaddrinfo(found);
    }
  }
  lucent::debug("net", "gethostbyname(\"{}\"): {} address(es)", name, addresses.size());
  if (result != 0 || addresses.empty()) {
    call.set_last_error(result != 0 ? net::lookup_error(result) : kWsaNoData);
    call.ret(0);
    return;
  }
  const std::uint32_t entry = thread_buffer(call, process, net::ThreadBuffer::HostEntry, kEntryBytes);
  if (entry == 0) {
    call.set_last_error(kWsaENoBufs);
    call.ret(0);
    return;
  }
  // After the hostent: the empty alias list, the address list, the addresses, then the name.
  const std::uint32_t aliases = entry + kHostentBytes;
  const std::uint32_t list = aliases + 4;
  const std::uint32_t values = list + static_cast<std::uint32_t>((addresses.size() + 1) * 4);
  const std::uint32_t text = values + static_cast<std::uint32_t>(addresses.size() * 4);
  const memory::AddressSpace &memory = call.memory();
  store32(memory, aliases, 0);
  for (std::size_t i = 0; i < addresses.size(); ++i) {
    const auto offset = static_cast<std::uint32_t>(i * 4);
    store32(memory, values + offset, addresses[i]);
    store32(memory, list + offset, values + offset);
  }
  store32(memory, list + static_cast<std::uint32_t>(addresses.size() * 4), 0);
  copy_narrow(memory, {text, entry + kEntryBytes - text}, name);
  store32(memory, entry, text);
  store32(memory, entry + 4, aliases);
  store32(memory, entry + 8, net::kGuestInet | (4U << 16));
  store32(memory, entry + 12, list);
  call.ret(entry);
}

// (name buffer, length)
void host_name(GuestCall &call, Process & /*process*/) {
  std::array<char, 256> name{};
  if (::gethostname(name.data(), name.size() - 1) != 0) {
    fail(call, net::winsock_error(errno));
    return;
  }
  const std::string text(name.data());
  if (text.size() + 1 > call.arg(1)) {
    fail(call, kWsaEFault);
    return;
  }
  copy_narrow(call.memory(), {call.arg(0), call.arg(1)}, text);
  call.ret(0);
}

void set_socket_option_2(GuestCall &call, Process &process) {
  set_socket_option(call, process, {call.arg(1), call.arg(2)});
}

void set_socket_option_1(GuestCall &call, Process &process) {
  set_socket_option(call, process, net::winsock2_option({call.arg(1), call.arg(2)}));
}

void get_socket_option_2(GuestCall &call, Process &process) {
  get_socket_option(call, process, {call.arg(1), call.arg(2)});
}

void get_socket_option_1(GuestCall &call, Process &process) {
  get_socket_option(call, process, net::winsock2_option({call.arg(1), call.arg(2)}));
}

#define WIN32GUEST_WINSOCK(ordinal, handler, arguments)                                                                \
  imports::Service{{"wsock32.dll", "#" #ordinal}, handler, arguments}, imports::Service {                              \
    {"ws2_32.dll", "#" #ordinal}, handler, arguments                                                                   \
  }

constexpr std::array kServices{
    WIN32GUEST_WINSOCK(2, bind_socket, 3),
    WIN32GUEST_WINSOCK(3, close_socket, 1),
    WIN32GUEST_WINSOCK(4, connect_socket, 3),
    WIN32GUEST_WINSOCK(5, endpoint_name<::getpeername>, 3),
    WIN32GUEST_WINSOCK(6, endpoint_name<::getsockname>, 3),
    WIN32GUEST_WINSOCK(8, host_to_network_long, 1),
    WIN32GUEST_WINSOCK(9, host_to_network_short, 1),
    WIN32GUEST_WINSOCK(14, host_to_network_long, 1),
    WIN32GUEST_WINSOCK(15, host_to_network_short, 1),
    WIN32GUEST_WINSOCK(16, receive_socket, 4),
    WIN32GUEST_WINSOCK(17, receive_from, 6),
    WIN32GUEST_WINSOCK(18, select_sockets, 5),
    WIN32GUEST_WINSOCK(19, send_socket, 4),
    WIN32GUEST_WINSOCK(20, send_to, 6),
    WIN32GUEST_WINSOCK(22, shutdown_socket, 2),
    WIN32GUEST_WINSOCK(23, socket_create, 3),
    WIN32GUEST_WINSOCK(52, host_by_name, 1),
    WIN32GUEST_WINSOCK(57, host_name, 2),
    WIN32GUEST_WINSOCK(151, fd_is_set, 2),
    // WSOCK32 numbers these three differently, and its option calls take winsock.h's IP numbers.
    imports::Service{{"wsock32.dll", "#7"}, get_socket_option_1, 5},
    imports::Service{{"wsock32.dll", "#10"}, internet_address, 1},
    imports::Service{{"wsock32.dll", "#11"}, internet_text, 1},
    imports::Service{{"wsock32.dll", "#12"}, ioctl_socket, 3},
    imports::Service{{"wsock32.dll", "#21"}, set_socket_option_1, 5},
    imports::Service{{"ws2_32.dll", "#7"}, get_socket_option_2, 5},
    imports::Service{{"ws2_32.dll", "#10"}, ioctl_socket, 3},
    imports::Service{{"ws2_32.dll", "#11"}, internet_address, 1},
    imports::Service{{"ws2_32.dll", "#12"}, internet_text, 1},
    imports::Service{{"ws2_32.dll", "#21"}, set_socket_option_2, 5},
};

#undef WIN32GUEST_WINSOCK

} // namespace

std::span<const imports::Service> winsock_sockets() {
  return kServices;
}

} // namespace win32guest::services
