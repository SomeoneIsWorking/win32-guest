cmake_minimum_required(VERSION 3.24)
project(win32guest LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# A consumer that already builds x86port and Lucent provides their targets; a standalone build
# names the checkouts.
if(NOT TARGET x86port_runtime)
  set(WIN32GUEST_X86PORT_DIR "" CACHE PATH "x86port checkout")
  if(NOT WIN32GUEST_X86PORT_DIR)
    message(FATAL_ERROR "set -DWIN32GUEST_X86PORT_DIR=<x86port> (and x86port's X86PORT_JITCOMMON_DIR)")
  endif()
  add_subdirectory("${WIN32GUEST_X86PORT_DIR}" "${CMAKE_BINARY_DIR}/x86port" EXCLUDE_FROM_ALL)
endif()
if(NOT TARGET lucent::lucent)
  set(WIN32GUEST_LUCENT_DIR "" CACHE PATH "Lucent checkout")
  if(NOT WIN32GUEST_LUCENT_DIR)
    message(FATAL_ERROR "set -DWIN32GUEST_LUCENT_DIR=<lucent>")
  endif()
  add_subdirectory("${WIN32GUEST_LUCENT_DIR}" "${CMAKE_BINARY_DIR}/lucent" EXCLUDE_FROM_ALL)
endif()

add_library(win32guest STATIC
  src/win32guest/abi/guest_call.cpp
  src/win32guest/com/apartments.cpp
  src/win32guest/com/guest_vtables.cpp
  src/win32guest/com/guid.cpp
  src/win32guest/com/host_proxies.cpp
  src/win32guest/dinput/direct_input_objects.cpp
  src/win32guest/dinput/mouse_device.cpp
  src/win32guest/dinput/mouse_format.cpp
  src/win32guest/dsound/direct_sound_objects.cpp
  src/win32guest/dsound/sound_buffer.cpp
  src/win32guest/dsound/sound_output.cpp
  src/win32guest/dsound/wave_dump.cpp
  src/win32guest/dsound/wave_format.cpp
  src/win32guest/files/guest_path.cpp
  src/win32guest/files/directory_search.cpp
  src/win32guest/files/host_file.cpp
  src/win32guest/files/known_folders.cpp
  src/win32guest/files/win32_error.cpp
  src/win32guest/files/path_map.cpp
  src/win32guest/image/image_file.cpp
  src/win32guest/image/mapped_image.cpp
  src/win32guest/image/module_name.cpp
  src/win32guest/imports/catalog.cpp
  src/win32guest/imports/thunk_table.cpp
  src/win32guest/kernel/dispatcher.cpp
  src/win32guest/kernel/handle_table.cpp
  src/win32guest/kernel/object_namespace.cpp
  src/win32guest/kernel/power_supply.cpp
  src/win32guest/kernel/processor_clocks.cpp
  src/win32guest/kernel/processors.cpp
  src/win32guest/kernel/sync_objects.cpp
  src/win32guest/loader/module_loader.cpp
  src/win32guest/memory/address_space.cpp
  src/win32guest/memory/guest_heaps.cpp
  src/win32guest/memory/section.cpp
  src/win32guest/net/host_socket.cpp
  src/win32guest/net/http_transfer.cpp
  src/win32guest/net/network_adapters.cpp
  src/win32guest/net/socket_address.cpp
  src/win32guest/net/socket_option.cpp
  src/win32guest/net/winsock_error.cpp
  src/win32guest/process/environment.cpp
  src/win32guest/process/guest_code.cpp
  src/win32guest/process/guest_lock.cpp
  src/win32guest/process/turn_log.cpp
  src/win32guest/process/guest_overrides.cpp
  src/win32guest/process/guest_thread.cpp
  src/win32guest/process/process.cpp
  src/win32guest/process/static_tls.cpp
  src/win32guest/process/structured_exceptions.cpp
  src/win32guest/process/threads.cpp
  src/win32guest/process/tls_indices.cpp
  src/win32guest/registry/registry.cpp
  src/win32guest/services/advapi32_random.cpp
  src/win32guest/services/advapi32_tracing.cpp
  src/win32guest/services/critical_section.cpp
  src/win32guest/services/crypt32_stores.cpp
  src/win32guest/security/trust_roots.cpp
  src/win32guest/services/advapi32_registry.cpp
  src/win32guest/services/dinput8.cpp
  src/win32guest/services/dsound.cpp
  src/win32guest/services/guest_buffers.cpp
  src/win32guest/services/guest_files.cpp
  src/win32guest/services/keyboard_input.cpp
  src/win32guest/services/mouse_input.cpp
  src/win32guest/services/kernel32_debug.cpp
  src/win32guest/services/kernel32_directories.cpp
  src/win32guest/services/kernel32_environment.cpp
  src/win32guest/services/kernel32_exceptions.cpp
  src/win32guest/services/kernel32_file.cpp
  src/win32guest/services/kernel32_file_io.cpp
  src/win32guest/services/kernel32_file_moves.cpp
  src/win32guest/services/kernel32_file_mapping.cpp
  src/win32guest/services/kernel32_find_files.cpp
  src/win32guest/services/kernel32_handles.cpp
  src/win32guest/services/kernel32_heap.cpp
  src/win32guest/services/kernel32_locale.cpp
  src/win32guest/services/kernel32_locks.cpp
  src/win32guest/services/kernel32_paths.cpp
  src/win32guest/services/kernel32_process.cpp
  src/win32guest/services/kernel32_processors.cpp
  src/win32guest/services/kernel32_resources.cpp
  src/win32guest/services/kernel32_sync.cpp
  src/win32guest/services/kernel32_sync_objects.cpp
  src/win32guest/services/kernel32_text.cpp
  src/win32guest/services/kernel32_thread_pool.cpp
  src/win32guest/services/kernel32_threads.cpp
  src/win32guest/services/kernel32_time.cpp
  src/win32guest/services/kernel32_version.cpp
  src/win32guest/services/kernel32_virtual_memory.cpp
  src/win32guest/services/ole32_runtime.cpp
  src/win32guest/services/named_objects.cpp
  src/win32guest/services/oleaut32_strings.cpp
  src/win32guest/services/powrprof_power.cpp
  src/win32guest/services/resource_arguments.cpp
  src/win32guest/services/shell32_command_line.cpp
  src/win32guest/services/shell32_folders.cpp
  src/win32guest/services/standard_catalog.cpp
  src/win32guest/services/user32_classes.cpp
  src/win32guest/services/user32_devices.cpp
  src/win32guest/services/user32_hooks.cpp
  src/win32guest/services/user32_input.cpp
  src/win32guest/services/user32_message_box.cpp
  src/win32guest/services/user32_messages.cpp
  src/win32guest/services/user32_cursor.cpp
  src/win32guest/services/user32_monitors.cpp
  src/win32guest/services/user32_rects.cpp
  src/win32guest/services/gdi32_fonts.cpp
  src/win32guest/services/gdi32_objects.cpp
  src/win32guest/services/gdi32_text.cpp
  src/win32guest/services/gdiplus_runtime.cpp
  src/win32guest/services/host_identity.cpp
  src/win32guest/services/imm32_contexts.cpp
  src/win32guest/services/iphlpapi_adapters.cpp
  src/win32guest/services/ntdll_process.cpp
  src/win32guest/services/secur32_sspi.cpp
  src/win32guest/services/xinput.cpp
  src/win32guest/gdi/font_library.cpp
  src/win32guest/gdi/objects.cpp
  src/win32guest/gdi/text_drawing.cpp
  src/win32guest/services/user32_resources.cpp
  src/win32guest/services/user32_windows.cpp
  src/win32guest/services/window_messages.cpp
  src/win32guest/services/winmm_time.cpp
  src/win32guest/services/winhttp_client.cpp
  src/win32guest/services/wininet_client.cpp
  src/win32guest/services/winsock_addresses.cpp
  src/win32guest/services/winsock_sockets.cpp
  src/win32guest/services/winsock_startup.cpp
  src/win32guest/text/caseless.cpp
  src/win32guest/text/code_page.cpp
  src/win32guest/time/calendar.cpp
  src/win32guest/time/guest_clock.cpp
  src/win32guest/user/host_windows.cpp
  src/win32guest/user/icons.cpp
  src/win32guest/user/host_keys.cpp
  src/win32guest/user/gamepads.cpp
  src/win32guest/user/keyboard_hooks.cpp
  src/win32guest/user/keyboard_state.cpp
  src/win32guest/user/message_queues.cpp
  src/win32guest/user/mouse_clicks.cpp
  src/win32guest/user/raw_mouse.cpp
  src/win32guest/user/user_handles.cpp
  src/win32guest/user/window.cpp
  src/win32guest/user/window_classes.cpp
  src/win32guest/user/windows.cpp
)
# Guest code run by the host processor (Execution::kHostCpu).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  enable_language(ASM)
  target_sources(win32guest PRIVATE src/win32guest/process/host_code.cpp src/win32guest/process/host_cpu_entry.S)
else()
  target_sources(win32guest PRIVATE src/win32guest/process/host_code_unsupported.cpp)
endif()
# WinHTTP runs over libcurl.
find_package(CURL 7.85 QUIET)
if(NOT CURL_FOUND)
  message(FATAL_ERROR "libcurl 7.85 or newer with headers is required: sudo dnf install libcurl-devel (Fedora), "
                      "sudo apt install libcurl4-openssl-dev (Debian/Ubuntu), brew install curl (macOS)")
endif()
# Guest windows stand on SDL3 windows.
find_package(SDL3 3.2 CONFIG QUIET COMPONENTS SDL3-shared)
if(NOT SDL3_FOUND)
  message(FATAL_ERROR "SDL3 3.2 or newer with headers is required: sudo dnf install SDL3-devel (Fedora), "
                      "sudo apt install libsdl3-dev (Debian/Ubuntu), brew install sdl3 (macOS)")
endif()
# GDI's fonts: FreeType reads them; fontconfig, or Android's own matcher, finds the host's.
find_package(Freetype QUIET)
if(ANDROID)
  if(NOT Freetype_FOUND)
    message(FATAL_ERROR "FreeType is required: put android-port's native dependency prefix on CMAKE_FIND_ROOT_PATH")
  endif()
  if(ANDROID_PLATFORM_LEVEL LESS 29)
    message(FATAL_ERROR "Android's font matcher needs API level 29 or newer: set -DANDROID_PLATFORM=android-29")
  endif()
  target_sources(win32guest PRIVATE src/win32guest/gdi/host_fonts_android.cpp)
  set(WIN32GUEST_HOST_FONTS android)
else()
  find_package(Fontconfig QUIET)
  if(NOT Freetype_FOUND OR NOT Fontconfig_FOUND)
    message(FATAL_ERROR "FreeType and fontconfig with headers are required: "
                        "sudo dnf install freetype-devel fontconfig-devel (Fedora), "
                        "sudo apt install libfreetype-dev libfontconfig-dev (Debian/Ubuntu), "
                        "brew install freetype fontconfig (macOS)")
  endif()
  target_sources(win32guest PRIVATE src/win32guest/gdi/host_fonts_fontconfig.cpp)
  set(WIN32GUEST_HOST_FONTS Fontconfig::Fontconfig)
endif()
add_library(win32guest::win32guest ALIAS win32guest)
target_include_directories(win32guest PUBLIC src)
target_link_libraries(win32guest PUBLIC x86port_runtime lucent::lucent PRIVATE CURL::libcurl SDL3::SDL3-shared Freetype::Freetype ${WIN32GUEST_HOST_FONTS})
target_compile_options(win32guest PRIVATE -Wall -Wextra -Werror)

# A maintainer's build: records slices of guest threads for x86port's replay (process/slice_recording.hpp).
option(WIN32GUEST_SLICES "Build the guest thread slice recorder in" OFF)
if(WIN32GUEST_SLICES)
  target_sources(win32guest PRIVATE src/win32guest/process/slice_recording.cpp)
  target_compile_definitions(win32guest PUBLIC WIN32GUEST_SLICES)
  target_link_libraries(win32guest PRIVATE x86port_slice_recorder)
endif()

# Direct3D 9 over DXVK native, for a consumer that turns it on and puts DXVK's prefix on CMAKE_PREFIX_PATH.
option(WIN32GUEST_D3D9 "Build win32guest::d3d9 over DXVK native" OFF)
if(WIN32GUEST_D3D9)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DXVK_D3D9 QUIET IMPORTED_TARGET dxvk-d3d9)
  if(NOT DXVK_D3D9_FOUND)
    message(FATAL_ERROR "dxvk-d3d9.pc (DXVK native) is not on CMAKE_PREFIX_PATH or PKG_CONFIG_PATH; "
                        "the consumer's build provisions it")
  endif()
  add_library(win32guest_d3d9 STATIC
    src/win32guest/d3d9/adapter_modes.cpp
    src/win32guest/d3d9/bridge.cpp
    src/win32guest/d3d9/device.cpp
    src/win32guest/d3d9/device_data.cpp
    src/win32guest/d3d9/device_states.cpp
    src/win32guest/d3d9/direct3d9.cpp
    src/win32guest/d3d9/frame_capture.cpp
    src/win32guest/d3d9/locked_memory.cpp
    src/win32guest/d3d9/locks.cpp
    src/win32guest/d3d9/overwriting_draw.cpp
    src/win32guest/d3d9/parameters.cpp
    src/win32guest/d3d9/pipeline_objects.cpp
    src/win32guest/d3d9/present.cpp
    src/win32guest/d3d9/shader_code.cpp
    src/win32guest/d3d9/query_interface.cpp
    src/win32guest/d3d9/resources.cpp
    src/win32guest/d3d9/swap_chain.cpp
  )
  add_library(win32guest::d3d9 ALIAS win32guest_d3d9)
  target_link_libraries(win32guest_d3d9 PUBLIC win32guest PRIVATE PkgConfig::DXVK_D3D9)
  target_compile_options(win32guest_d3d9 PRIVATE -Wall -Wextra -Werror)
endif()
