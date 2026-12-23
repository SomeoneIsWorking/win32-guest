#pragma once

#include "win32guest/abi/guest_call.hpp"

namespace win32guest::process {
class Process;
}

namespace win32guest::d3d9 {

// IDirect3D9's questions about the display: DXVK's answers, or ProcessOptions::display_modes and the guest's own
// screen when the port gives them.
void get_adapter_mode_count(abi::GuestCall &call, process::Process &process);
void enum_adapter_modes(abi::GuestCall &call, process::Process &process);
void get_adapter_display_mode(abi::GuestCall &call, process::Process &process);

} // namespace win32guest::d3d9
