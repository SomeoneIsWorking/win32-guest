#pragma once

#include "win32guest/d3d9/method_marshal.hpp"

namespace win32guest::d3d9 {

// IDirect3DDevice9::Present, reading the back buffer first when a tool waits for a frame.
void present(abi::GuestCall &call, process::Process &process);

} // namespace win32guest::d3d9
