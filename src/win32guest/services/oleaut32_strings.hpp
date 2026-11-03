#pragma once

#include "win32guest/imports/catalog.hpp"

#include <span>

namespace win32guest::services {

// OLEAUT32 BSTR allocation (exported by ordinal only).
std::span<const imports::Service> oleaut32_strings();

} // namespace win32guest::services
