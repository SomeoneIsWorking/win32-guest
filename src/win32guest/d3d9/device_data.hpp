#pragma once

#include "win32guest/d3d9/method_marshal.hpp"

namespace win32guest::d3d9 {

// The methods that set the states DeviceStates keeps, and those that change them out of its sight.
void set_render_state(abi::GuestCall &call, process::Process &process);
void set_sampler_state(abi::GuestCall &call, process::Process &process);
void set_texture(abi::GuestCall &call, process::Process &process);
void set_stream_source_freq(abi::GuestCall &call, process::Process &process);
void create_device(abi::GuestCall &call, process::Process &process);
void reset(abi::GuestCall &call, process::Process &process);
void begin_state_block(abi::GuestCall &call, process::Process &process);
void end_state_block(abi::GuestCall &call, process::Process &process);
void apply_state_block(abi::GuestCall &call, process::Process &process);

// The IDirect3DDevice9 methods whose guest data is an array sized by its own rule: shader token
// streams, vertex declarations, shader constants, Clear's rectangles and the user-pointer draws.
void create_vertex_shader(abi::GuestCall &call, process::Process &process);
void create_pixel_shader(abi::GuestCall &call, process::Process &process);
void create_vertex_declaration(abi::GuestCall &call, process::Process &process);
void set_vertex_shader_constant_f(abi::GuestCall &call, process::Process &process);
void get_vertex_shader_constant_f(abi::GuestCall &call, process::Process &process);
void set_vertex_shader_constant_i(abi::GuestCall &call, process::Process &process);
void get_vertex_shader_constant_i(abi::GuestCall &call, process::Process &process);
void set_vertex_shader_constant_b(abi::GuestCall &call, process::Process &process);
void get_vertex_shader_constant_b(abi::GuestCall &call, process::Process &process);
void set_pixel_shader_constant_f(abi::GuestCall &call, process::Process &process);
void get_pixel_shader_constant_f(abi::GuestCall &call, process::Process &process);
void set_pixel_shader_constant_i(abi::GuestCall &call, process::Process &process);
void get_pixel_shader_constant_i(abi::GuestCall &call, process::Process &process);
void set_pixel_shader_constant_b(abi::GuestCall &call, process::Process &process);
void get_pixel_shader_constant_b(abi::GuestCall &call, process::Process &process);
void clear(abi::GuestCall &call, process::Process &process);
void draw_primitive_up(abi::GuestCall &call, process::Process &process);
void draw_indexed_primitive_up(abi::GuestCall &call, process::Process &process);
void query_get_data(abi::GuestCall &call, process::Process &process);

} // namespace win32guest::d3d9
