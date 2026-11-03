#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// WinInet: InternetCloseHandle. No open service exists yet, so no handle names a WinInet object.
std::span<const imports::Service> wininet_client();

} // namespace win32guest::services
