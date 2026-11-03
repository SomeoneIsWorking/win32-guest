#pragma once

#include "win32guest/abi/guest_call.hpp"
#include "win32guest/image/mapped_image.hpp"

#include <cstdint>

namespace win32guest::process {
class Process;
}

namespace win32guest::services {

// The module an HMODULE or HINSTANCE argument names: 0 is the executable; null for a module host
// services provide, which has no resources, or an unknown handle.
const image::MappedImage *resource_module(process::Process &process, std::uint32_t handle);

// FindResource's key rule for argument `index`: an integer ID (MAKEINTRESOURCE), "#<decimal>" as
// that ID, or a name.
image::ResourceKey resource_key(const abi::GuestCall &call, unsigned index, bool wide_strings);

} // namespace win32guest::services
