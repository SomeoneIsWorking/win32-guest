# Codemap

Dependency direction: `services -> process -> loader, files, dinput, dsound, com, net, registry, memory, text, time, user
-> kernel, image, imports, abi -> x86port`; `user` and `dsound` link SDL3; `files` builds its handles on `kernel::KernelObject`. Lucent (logging, text) may be used anywhere; nothing reads the
environment. `net` links libcurl. `d3d9` is the optional `win32guest::d3d9` target (`WIN32GUEST_D3D9`), which links DXVK native's `dxvk-d3d9` from the consumer's prefix; it sits beside `services`.

| Module | Owns | Entry point |
|---|---|---|
| `memory/address_space` | the 4 GiB guest reservation as one contiguous `X86pMem`; Win32 allocations on 64 KiB boundaries, each page free, reserved or committed with its recorded protection (committed is host read/write); placement at a base, bottom-up from 0x10000000, or top-down below 0x7fff0000; VirtualQuery runs; mapped views, each a MAP_SHARED mapping of a section's memory into the reservation; checked guest reads and writes | `memory::AddressSpace` |
| `memory/section` | a file mapping: zero-filled host shared memory (memfd) for a pagefile-backed one, a duplicate of the file's descriptor for a file-backed one; whether writable views share their writes | `memory::Section` |
| `memory/guest_heaps` | HeapCreate heaps and the process heap: best-fit blocks with coalescing over 16 MiB chunks | `memory::GuestHeaps` |
| `image/` | PE32 files on disk, images mapped through x86port `pe_image`, module name keys | `image::ImageFile`, `image::MappedImage`, `image::module_key` |
| `imports/catalog` | the host services a process can bind to, each with its stdcall argument count | `imports::Catalog`, `imports::Service` |
| `imports/thunk_table` | the INT3 guest range standing for host code: one address per bound import, the return-to-host address and the exception-handler return address | `imports::ThunkTable` |
| `loader/module_loader` | mapping the executable and the guest DLLs it reaches, binding imports to guest exports (following forwarders) or thunks, host-owned module handles, GetProcAddress, LoadLibrary, DllMain order | `loader::ModuleLoader` |
| `abi/win32_errors` | every Win32 error code a service sets or returns | `kError…` |
| `abi/hresults` | the COM result codes services return; HRESULT_FROM_WIN32 | `kSOk`, `kE…`, `hresult_from_win32` |
| `abi/guest_call` | one guest call into a host service: arguments, string arguments, last error and thread id from the TEB, the EAX result, or a transfer when the service set EIP and ESP itself | `abi::GuestCall` |
| `process/guest_lock` | the one lock a guest thread holds to run guest code or a host service, taken in arrival order; released around blocking waits | `process::GuestLock` |
| `process/turn_log` | `LUCENT_DEBUG=sched`: the guest lock's turns once a second: per thread its turns and held share; per release reason (run budget, the service and guest caller it blocked in, signalled or timed out) the time in the wait, queued, the lock free before the turn (hand-off latency) and before a returning thread asked (idle on timers), and the turns that followed | `process::TurnLog` |
| `process/guest_code` | the process's one JIT engine, shared by every thread, the running thread being the run's user; the optional block-entry profile and its report, and the optional perf map (`/tmp/perf-<pid>.map`) of each translation's host range | `process::GuestCode` |
| `process/guest_thread` | one guest thread: CPU (Windows FPU start state), stack, TEB, its ExitThread request; nested host-to-guest calls (member functions with ECX too), with structures a service passes on the guest stack (`StackBlock`), yielding the guest lock when a run budget is spent | `process::GuestThread::call`, `call_member` (__thiscall) |
| `process/threads` | the guest threads: the main thread, CreateThread's host threads and thread pool workers (named `guest-<id>` for `perf --per-thread`) with thread attach and detach, suspension, the join at process exit | `process::Threads` |
| `process/structured_exceptions` | x86 SEH over the FS:[0] chain: RaiseException dispatch with its state on the guest stack, handler returns, RtlUnwind | `process::StructuredExceptions` |
| `process/guest_overrides` | host code owning a guest function from its entry address, as a port names it in `ProcessOptions::overrides`; the dispatch beside the thunks (`GuestThread::run_override`) | `process::GuestOverride`, `process::GuestOverrides` |
| `process/host_event_filter` | the port's first look at each host event on the main thread with the guest lock held: a hotkey it takes, or a host dialog whose own event loop pauses the guest | `process::HostEventFilter`, `ProcessOptions::host_event_filters` |
| `process/host_extension` | the port's own service state, handed over in `ProcessOptions::extensions` and found by type | `process::HostExtension`, `Process::extension` |
| `process/process` | one process: composition of every owner, the PEB, the command line, DllMain process and thread attach, the entry point, a thread's blocking wait, exit and the first thread failure | `process::Process` |
| `process/environment`, `process/tls_indices` | the environment block; TLS slot allocation | `process::Environment`, `process::TlsIndices` |
| `process/static_tls` | PE TLS directories of the start-up images: indices, each thread's TLS array (TEB+0x2C), callbacks | `process::StaticTls` |
| `kernel/dispatcher` | the one lock waitable state changes under; waits on one or all of several objects | `kernel::Dispatcher` |
| `kernel/sync_objects` | events, recursive mutexes, semaphores, SRW locks, thread objects with their suspend count; `LUCENT_DEBUG=sync` (in `services/kernel32_sync_objects`) logs each infinite wait, the objects it names, its return address and its wake | `kernel::Event`, `kernel::Mutex`, `kernel::Semaphore`, `kernel::SrwLock`, `kernel::Thread` |
| `kernel/address_objects` | host objects for guest structures named by address (CRITICAL_SECTION, SRWLOCK) | `kernel::AddressObjects` |
| `security/trust_roots` | the host's CA bundle as DER certificates | `security::host_trust_roots` |
| `kernel/processors` | the processor count and affinity mask the guest sees | `kernel::guest_processors` |
| `kernel/processor_clocks` | each host processor's maximum, current and limit clock (Linux cpufreq, else /proc/cpuinfo) | `kernel::processor_clocks` |
| `kernel/power_supply` | the host's system power source: AC, system battery (device batteries excluded), capacity and rate | `kernel::host_power_supply` |
| `kernel/handle_table`, `kernel/object_namespace` | guest handles to kernel objects; named objects | `kernel::HandleTable`, `kernel::ObjectNamespace` |
| `gdi/objects` | the GDI handle namespace, logical fonts, DIB sections with guest-memory pixels, device contexts and stock objects | `gdi::GdiHandles`, `gdi::DeviceContext`, `gdi::Bitmap`, `gdi::Font` |
| `gdi/font_library` | fonts a guest can name (AddFontResourceEx files, then the host's through fontconfig), metrics under GDI's height rule, ABC spacing, covered Unicode ranges, glyphs and advances by FreeType | `gdi::FontLibrary` |
| `gdi/text_drawing` | a run of glyphs drawn into a 32-bit DIB section, with the DC's alignment and background | `gdi::draw_text` |
| `files/path_map` | guest drive mounts to host paths, case-insensitively, and back, from directory listings kept while the directory is unchanged; each mount read-only unless the port marks it writable; GetFullPathName's rule; `LUCENT_DEBUG=paths` logs each lookup | `files::PathMap`, `files::full_path` |
| `files/host_file` | an open file or directory handle over a host file: create dispositions, reads, writes, seeks, truncation and growth, status and file times, the descriptor duplicated for a file mapping | `files::HostFile` |
| `files/win32_error` | errno to the Win32 error codes | `files::win32_error` |
| `files/known_folders` | the guest's standard folders (Windows, system32, Program Files, the "Player" profile and its Documents and AppData) by name and by CSIDL; the environment block and the directory services use them | `files::known_folder`, `files::kProfileFolder` |
| `files/directory_search` | a FindFirstFile handle: one directory's matching entries in NTFS order, with "." and ".." off a drive root; FindFirstFile's wildcard rule | `files::DirectorySearch`, `files::WildcardPattern` |
| `registry/registry` | the process registry in memory: the four predefined roots, keys and typed values by caseless name, empty unless seeded; an opened key is a kernel handle | `registry::Registry`, `registry::Key` |
| `com/apartments` | each thread's COM initialisation count and apartment model | `com::Apartments` |
| `com/guest_vtables` | guest vtables whose slots are the thunks of a slot table of catalog services, one per table | `com::GuestVtables` |
| `com/guid` | GUIDs in memory layout, compile-time literals, guest loads and the registry text form | `com::Guid`, `com::guid` |
| `com/host_proxies` | guest objects standing for host COM objects: one 8-byte proxy per live host object, its cell reused when the host object goes | `com::HostProxies` |
| `net/winsock` | the Winsock start-up count; the block each thread's inet_ntoa and gethostbyname results live in | `net::Winsock` |
| `net/host_socket` | a SOCKET over a non-blocking host socket: Winsock's blocking mode and SO_RCVTIMEO/SO_SNDTIMEO, which bound the layer's own waits | `net::HostSocket` |
| `net/socket_address` | Winsock sockaddr (IPv4, IPv6 at family 23) to and from the host's | `net::host_address`, `net::guest_address` |
| `net/socket_option` | Winsock socket options to the host's, with the value form each takes; WSOCK32's winsock.h IP option numbers | `net::host_option`, `net::winsock2_option` |
| `net/winsock_error` | errno to WSAE* | `net::winsock_error` |
| `net/http_transfer` | one HTTP or HTTPS exchange over the host network through libcurl: WinHTTP's redirect policy, no content decoding, the host's certificate store, failures in WinHTTP's terms | `net::perform` |
| `net/winhttp_handles` | WinHTTP session, connection and request handles and a request's state: sent, body arriving, answered, read | `net::HttpSession`, `net::HttpRequest` |
| `text/caseless` | Windows's caseless name order (environment variables, registry names) | `text::CaselessLess` |
| `text/code_page` | code pages 1252, 437 and UTF-8 to and from UTF-16 | `text::to_utf16`, `text::from_utf16` |
| `time/` | the process clock (file time, 10 MHz counter, ticks), whose counters stand still while a host pause scope holds the guest (`LUCENT_DEBUG=time` logs each pause); SYSTEMTIME and the host time zone offset | `time::GuestClock`, `time::GuestClock::Pause`, `time::to_system_time` |
| `user/desktop`, `user/geometry` | the one monitor (its HMONITOR and rectangle, which is also the work area), the cursor position and the accessibility shortcut settings; POINT and RECT | `user::Desktop`, `user::Rect` |
| `user/user_handles` | USER handles (HWND, HICON, HCURSOR), a namespace apart from kernel handles | `user::UserHandles` |
| `user/icons` | LoadIcon and LoadCursor's shared handles, one per resource or stock ID | `user::Icons` |
| `user/window_classes` | registered window classes by caseless name and by atom | `user::WindowClasses` |
| `user/window` | one guest window: class, procedure, styles, text, rectangle, window longs and extra bytes, its host window; the non-client frame rule (AdjustWindowRectEx at Windows 10 metrics) | `user::Window`, `user::frame_insets` |
| `user/windows` | the HWNDs, the host window behind each, their Z order, and which window is active, focused, foreground and capturing | `user::Windows` |
| `user/device_notifications` | RegisterDeviceNotification registrations, as USER handles | `user::DeviceNotification` |
| `user/message_queues` | each thread's posted messages and quit request; the wait a poster wakes | `user::MessageQueues` |
| `user/host_windows` | SDL3 video on the main thread: host windows (unmapped in hidden mode), sized to the guest client area and placed by the host, their window events and the mouse's motion, wheel and button changes, less the events a port's filter takes; the event wait and its wake | `user::HostWindows` |
| `user/gamepads` | the host's gamepads in XInput's four slots, SDL buttons and axes to XINPUT state, rumble | `user::Gamepads` |
| `user/host_keys` | SDL scancodes to Windows virtual keys and set-1 scan codes (a 104/105-key keyboard, NumLock-on numpad); a key's character under the host layout and the modifiers, as TranslateMessage gives it | `user::windows_key`, `user::key_character` |
| `user/keyboard_state` | the 256 key-state bytes (down, toggled), a side's modifier moving its two-sided key; the asynchronous state the host moves and the one the guest's taken key messages move | `user::Keyboard`, `user::KeyStates` |
| `user/keyboard_hooks` | WH_KEYBOARD_LL hooks as USER handles, each with its procedure and installing thread; the chain, newest first | `user::KeyboardHooks`, `user::KeyboardHook` |
| `user/raw_mouse` | the host mouse's changes, numbered in order, fanned out to the sinks listening | `user::RawMouse`, `user::MouseSink` |
| `dinput/mouse_format` | a guest DIDATAFORMAT matched against the system mouse's objects (three relative axes, five buttons) as DirectInput matches them | `dinput::load_mouse_format` |
| `dinput/mouse_device` | GUID_SysMouse: data format, buffer size, cooperative level, foreground-bound acquisition listening to the raw mouse, buffered records with overflow, input lost on leaving the foreground; exclusive mode, absolute axes and immediate state are not modelled | `dinput::MouseDevice` |
| `dinput/direct_input_objects` | the guest's IDirectInput8W and device objects with their reference counts | `dinput::DirectInputObjects` |
| `dsound/wave_format` | WAVEFORMATEX and WAVEFORMATEXTENSIBLE from guest memory: PCM 8/16/32-bit and float, one to eight channels; the primary buffer's start format | `dsound::load_wave_format`, `dsound::primary_start_format` |
| `dsound/sound_output` | the host playback device one IDirectSound8 opens: SDL3's default playback device, or SDL's dummy driver (silent, still real-time) for a silent process or when none opens; `LUCENT_DEBUG=audio` logs the driver and format | `dsound::SoundOutput` |
| `dsound/sound_buffer` | a secondary sound buffer: its ring in guest memory read from the play cursor by SDL's audio thread as the device needs data (an SDL audio stream SDL mixes), play, stop, looping, cursors, volume, frequency and pan (applied to the frames it feeds); `LUCENT_DEBUG=audio` logs seconds played and peak level | `dsound::SoundBuffer` |
| `dsound/wave_dump` | a WAV file of what a sound buffer played, written while `LUCENT_DEBUG=audio-dump` is on at the buffer's creation, into `ProcessOptions::audio_dump_directory` | `dsound::WaveDump` |
| `dsound/direct_sound_objects` | the guest's IDirectSound8 objects, primary and secondary buffers with their reference counts, buffer memory allocation | `dsound::DirectSoundObjects` |
| `services/dsound` | DirectSound 8's slot tables (IDirectSound8, IDirectSoundBuffer8), the class constructor CoCreateInstance calls and the DirectSoundCreate and DirectSoundCreate8 exports, which `ProcessOptions::refuse_direct_sound_create` fails with DSERR_NODRIVER | `services::add_dsound_services`, `services::create_direct_sound` |
| `services/window_messages` | SendMessage on the owning thread, DestroyWindow's messages, activation and focus messages, host window events as the messages Windows sends, host key changes to `keyboard_input`, host mouse changes to the raw mouse, PostMessage's queueing, guest RECT, POINT and class arguments | `services::send_message`, `services::deliver_host_events` |
| `services/keyboard_input` | a host key change to the guest: queued for the first low-level hook's thread and passed through the chain there (KBDLLHOOKSTRUCT on its stack) inside its message retrieval, or straight on; a key no hook eats moves the key state and is posted as WM_KEY*/WM_SYSKEY* to the focus window, or the active window when none has focus | `services::route_key`, `services::run_keyboard_hooks` |
| `services/resource_arguments` | the HMODULE and resource name or ID arguments FindResource, LoadIcon and LoadCursor share | `services::resource_key` |
| `services/guest_buffers` | the Win32 buffer conventions services share: character buffers, text conversions, guest scalars | `services::copy_narrow`, `services::load32` |
| `services/named_objects` | the Create*/Open* name argument and the rule that a named create opens the live object with ERROR_ALREADY_EXISTS | `services::object_name`, `services::create_object` |
| `services/guest_files` | a file service's path argument resolved to its mount, the missing-path error, the read-only refusal, file attributes and WIN32_FILE_ATTRIBUTE_DATA | `services::resolve_path`, `services::may_write` |
| `services/advapi32_*`, `services/crypt32_stores`, `services/gdiplus_runtime`, `services/host_identity`, `services/imm32_contexts`, `services/iphlpapi_adapters`, `services/ntdll_process`, `services/secur32_sspi`, `services/xinput`, `services/kernel32_*`, `services/user32_*`, `services/shell32_*`, `services/ole32_*`, `services/oleaut32_*`, `services/winsock_*` (WSOCK32 and WS2_32 by ordinal, each DLL's own numbering), `services/winhttp_*`, `services/wininet_*`, `services/gdi32_*`, `services/powrprof_*`, `services/dinput8` (DirectInput8Create and the IDirectInput8W and system mouse slot tables; game controllers are XInput's, so the controller class enumerates none) | host services, one file per DLL concern | each file's `<dll>_<concern>()` |
| `d3d9/bridge` (target `win32guest::d3d9`, DXVK native) | the guest's Direct3D 9: DXVK objects as guest proxies, `Direct3DCreate9` and each interface's slot table in vtable order | `d3d9::Bridge`, `d3d9::add_d3d9_services` |
| `d3d9/method_marshal` | one guest stdcall COM call onto the DXVK method: scalars, pointer-free structures copied in and out, interfaces to and from their proxies; the only header that sees DXVK's Windows types | `d3d9::Forward`, `d3d9::Argument` |
| `d3d9/direct3d9` | IDirect3D9: adapter, mode, format and caps queries, CreateDevice | `interface_slots<IDirect3D9>` |
| `d3d9/parameters` | the hand-marshalled structures: D3DPRESENT_PARAMETERS and D3DDEVICE_CREATION_PARAMETERS with their windows, host and guest window handles | `d3d9::host_window`, `d3d9::guest_window` |
| `d3d9/query_interface` | the slot table each IID names, for QueryInterface on any interface | `d3d9::slots_for` |
| `d3d9/device`, `d3d9/swap_chain`, `d3d9/resources`, `d3d9/pipeline_objects` | the slot tables of IDirect3DDevice9, the swap chain, the resources (surfaces, volumes, buffers, textures) and the state block, declaration, shader and query objects | `interface_slots<I>` |
| `d3d9/device_data` | the device methods whose guest data is an array sized by its own rule: shader token streams to the end token (comments and instructions by their lengths, shader model 2 and later), vertex declarations to D3DDECL_END, shader constants per register, Clear's rectangles, the user-pointer draws by primitive type | `d3d9::create_vertex_shader` and the other array handlers |
| `d3d9/present`, `d3d9/frame_capture` | Present with the back-buffer read a host tool asks for; the frame count and the next frame handed from Present to that tool | `d3d9::FrameCapture`, `Bridge::frames` |
| `d3d9/locked_memory` | a guest block for each open lock of DXVK memory, filled on lock and written back on unlock as the lock flags ask; nested locks of a subresource | `d3d9::LockedMemory` |
| `d3d9/locks` | Lock/LockRect/LockBox and their unlocks: the locked region's byte size from the format (bytes per pixel or per 4x4 block) and the pitches DXVK returns | `d3d9::lock_texture` and the other lock handlers |
| `services/standard_catalog` | every service file, in one catalog | `services::standard_catalog` |
