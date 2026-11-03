#include "win32guest/net/host_socket.hpp"

#include <unistd.h>

namespace win32guest::net {

HostSocket::~HostSocket() {
  close(descriptor_);
}

} // namespace win32guest::net
