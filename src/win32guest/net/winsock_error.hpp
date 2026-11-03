#pragma once

#include <cstdint>

namespace win32guest::net {

// The WSAE* code Winsock reports for a host socket errno.
[[nodiscard]] std::uint32_t winsock_error(int host_errno);

} // namespace win32guest::net
