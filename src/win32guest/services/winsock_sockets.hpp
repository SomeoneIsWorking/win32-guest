#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// Winsock sockets over host sockets, by WSOCK32 and WS2_32 ordinal: create, bind, options,
// ioctlsocket, send and receive, select, byte order and the host name.
std::span<const imports::Service> winsock_sockets();

} // namespace win32guest::services
