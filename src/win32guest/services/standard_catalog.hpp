#pragma once

#include "win32guest/imports/catalog.hpp"

namespace win32guest::services {

// Every host service this library implements, registered once.
imports::Catalog standard_catalog();

} // namespace win32guest::services
