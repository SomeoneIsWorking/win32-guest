#include "win32guest/services/standard_catalog.hpp"

#include "win32guest/services/advapi32_random.hpp"
#include "win32guest/services/advapi32_registry.hpp"
#include "win32guest/services/advapi32_tracing.hpp"
#include "win32guest/services/crypt32_stores.hpp"
#include "win32guest/services/dinput8.hpp"
#include "win32guest/services/dsound.hpp"
#include "win32guest/services/gdi32_fonts.hpp"
#include "win32guest/services/gdi32_objects.hpp"
#include "win32guest/services/gdi32_text.hpp"
#include "win32guest/services/gdiplus_runtime.hpp"
#include "win32guest/services/host_identity.hpp"
#include "win32guest/services/imm32_contexts.hpp"
#include "win32guest/services/iphlpapi_adapters.hpp"
#include "win32guest/services/kernel32_debug.hpp"
#include "win32guest/services/kernel32_directories.hpp"
#include "win32guest/services/kernel32_environment.hpp"
#include "win32guest/services/kernel32_exceptions.hpp"
#include "win32guest/services/kernel32_file.hpp"
#include "win32guest/services/kernel32_file_io.hpp"
#include "win32guest/services/kernel32_file_mapping.hpp"
#include "win32guest/services/kernel32_file_moves.hpp"
#include "win32guest/services/kernel32_find_files.hpp"
#include "win32guest/services/kernel32_handles.hpp"
#include "win32guest/services/kernel32_heap.hpp"
#include "win32guest/services/kernel32_locale.hpp"
#include "win32guest/services/kernel32_locks.hpp"
#include "win32guest/services/kernel32_paths.hpp"
#include "win32guest/services/kernel32_process.hpp"
#include "win32guest/services/kernel32_processors.hpp"
#include "win32guest/services/kernel32_resources.hpp"
#include "win32guest/services/kernel32_sync.hpp"
#include "win32guest/services/kernel32_sync_objects.hpp"
#include "win32guest/services/kernel32_text.hpp"
#include "win32guest/services/kernel32_thread_pool.hpp"
#include "win32guest/services/kernel32_threads.hpp"
#include "win32guest/services/kernel32_time.hpp"
#include "win32guest/services/kernel32_version.hpp"
#include "win32guest/services/kernel32_virtual_memory.hpp"
#include "win32guest/services/ntdll_process.hpp"
#include "win32guest/services/ole32_runtime.hpp"
#include "win32guest/services/oleaut32_strings.hpp"
#include "win32guest/services/powrprof_power.hpp"
#include "win32guest/services/secur32_sspi.hpp"
#include "win32guest/services/shell32_command_line.hpp"
#include "win32guest/services/shell32_folders.hpp"
#include "win32guest/services/user32_classes.hpp"
#include "win32guest/services/user32_cursor.hpp"
#include "win32guest/services/user32_devices.hpp"
#include "win32guest/services/user32_hooks.hpp"
#include "win32guest/services/user32_input.hpp"
#include "win32guest/services/user32_message_box.hpp"
#include "win32guest/services/user32_messages.hpp"
#include "win32guest/services/user32_monitors.hpp"
#include "win32guest/services/user32_rects.hpp"
#include "win32guest/services/user32_resources.hpp"
#include "win32guest/services/user32_windows.hpp"
#include "win32guest/services/winhttp_client.hpp"
#include "win32guest/services/wininet_client.hpp"
#include "win32guest/services/winmm_time.hpp"
#include "win32guest/services/winsock_addresses.hpp"
#include "win32guest/services/winsock_sockets.hpp"
#include "win32guest/services/winsock_startup.hpp"
#include "win32guest/services/xinput.hpp"

namespace win32guest::services {

imports::Catalog standard_catalog() {
  imports::Catalog catalog;
  catalog.add(advapi32_random());
  catalog.add(advapi32_tracing());
  catalog.add(crypt32_stores());
  catalog.add(advapi32_registry());
  add_dinput8_services(catalog);
  add_dsound_services(catalog);
  catalog.add(kernel32_debug());
  catalog.add(kernel32_directories());
  catalog.add(kernel32_environment());
  catalog.add(kernel32_exceptions());
  catalog.add(kernel32_file());
  catalog.add(kernel32_file_mapping());
  catalog.add(kernel32_file_io());
  catalog.add(kernel32_file_moves());
  catalog.add(kernel32_find_files());
  catalog.add(kernel32_handles());
  catalog.add(kernel32_heap());
  catalog.add(kernel32_locale());
  catalog.add(kernel32_locks());
  catalog.add(kernel32_paths());
  catalog.add(kernel32_process());
  catalog.add(kernel32_processors());
  catalog.add(kernel32_resources());
  catalog.add(kernel32_sync());
  catalog.add(kernel32_sync_objects());
  catalog.add(kernel32_text());
  catalog.add(kernel32_thread_pool());
  catalog.add(kernel32_threads());
  catalog.add(kernel32_time());
  catalog.add(kernel32_version());
  catalog.add(kernel32_virtual_memory());
  catalog.add(ole32_runtime());
  catalog.add(oleaut32_strings());
  catalog.add(powrprof_power());
  catalog.add(shell32_command_line());
  catalog.add(shell32_folders());
  catalog.add(user32_classes());
  catalog.add(user32_devices());
  catalog.add(user32_hooks());
  catalog.add(user32_input());
  catalog.add(user32_message_box());
  catalog.add(user32_messages());
  catalog.add(user32_cursor());
  catalog.add(user32_monitors());
  catalog.add(user32_rects());
  catalog.add(gdi32_fonts());
  catalog.add(gdi32_objects());
  catalog.add(gdi32_text());
  catalog.add(gdiplus_runtime());
  catalog.add(host_identity());
  catalog.add(imm32_contexts());
  catalog.add(iphlpapi_adapters());
  catalog.add(ntdll_process());
  catalog.add(secur32_sspi());
  catalog.add(xinput());
  catalog.add(user32_resources());
  catalog.add(user32_windows());
  catalog.add(winmm_time());
  catalog.add(winhttp_client());
  catalog.add(wininet_client());
  catalog.add(winsock_startup());
  catalog.add(winsock_addresses());
  catalog.add(winsock_sockets());
  return catalog;
}

} // namespace win32guest::services
