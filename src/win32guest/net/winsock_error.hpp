#pragma once

#include <cstdint>

namespace win32guest::net {

// The WSAE* code Winsock reports for a host socket errno.
[[nodiscard]] std::uint32_t winsock_error(int host_errno);
// The WSA* code for a failed host lookup's EAI_* result.
[[nodiscard]] std::uint32_t lookup_error(int result);

} // namespace win32guest::net
