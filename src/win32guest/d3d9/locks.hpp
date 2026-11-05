#pragma once

#include "win32guest/d3d9/method_marshal.hpp"

namespace win32guest::d3d9 {

// The lock methods, whose DXVK pointers the guest reaches through LockedMemory.
void lock_vertex_buffer(abi::GuestCall &call, process::Process &process);
void unlock_vertex_buffer(abi::GuestCall &call, process::Process &process);
void lock_index_buffer(abi::GuestCall &call, process::Process &process);
void unlock_index_buffer(abi::GuestCall &call, process::Process &process);
void lock_surface(abi::GuestCall &call, process::Process &process);
void unlock_surface(abi::GuestCall &call, process::Process &process);
void lock_texture(abi::GuestCall &call, process::Process &process);
void unlock_texture(abi::GuestCall &call, process::Process &process);
void lock_cube_texture(abi::GuestCall &call, process::Process &process);
void unlock_cube_texture(abi::GuestCall &call, process::Process &process);
void lock_volume(abi::GuestCall &call, process::Process &process);
void unlock_volume(abi::GuestCall &call, process::Process &process);
void lock_volume_texture(abi::GuestCall &call, process::Process &process);
void unlock_volume_texture(abi::GuestCall &call, process::Process &process);

} // namespace win32guest::d3d9
