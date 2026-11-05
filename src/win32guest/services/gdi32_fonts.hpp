#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/gdi/objects.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/process/process.hpp"

#include <memory>
#include <span>

namespace win32guest::services {

// Font registration, logical fonts and text metrics.
std::span<const imports::Service> gdi32_fonts();

// The font selected in the DC of argument 0; null with the error set for a bad DC.
std::shared_ptr<gdi::Font> selected_font(abi::GuestCall &call, process::Process &process);

} // namespace win32guest::services
