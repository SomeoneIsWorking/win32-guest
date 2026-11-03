#pragma once

#include "win32guest/imports/catalog.hpp"

namespace win32guest::services {

// DirectInput 8: DirectInput8Create and the methods of IDirectInput8W and its system mouse.
void add_dinput8_services(imports::Catalog &catalog);

} // namespace win32guest::services
