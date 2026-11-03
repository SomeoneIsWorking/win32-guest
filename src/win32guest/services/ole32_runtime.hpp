#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// OLE32 COM initialisation, task memory and GUID services.
std::span<const imports::Service> ole32_runtime();

} // namespace win32guest::services
