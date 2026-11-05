#pragma once

#include <cstdint>
#include <vector>

namespace win32guest::security {

// The host's trusted root certificates, DER-encoded; empty when no known CA bundle exists.
[[nodiscard]] std::vector<std::vector<std::uint8_t>> host_trust_roots();

} // namespace win32guest::security
