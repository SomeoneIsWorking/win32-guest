# Project state

| Capability | State | Evidence |
|---|---|---|
| PE loading, import binding, forwarders, DllMain order | verified | Borderlands 2 retail: every guest DLL attaches |
| Run-time LoadLibrary with nested DllMain | verified | bifrost.dll loads d3dx9_43.dll from its DllMain |
| Guest threads: CreateThread, ExitThread, suspension, thread attach and detach, one running at a time under the guest lock | partial | Borderlands 2 retail starts its 16-thread pool, and the workers block on their work events |
| Heaps, TLS, critical sections and SRW locks with contention, interlocked, SList | partial | what the Borderlands 2 boot has reached; condition variables missing |
| Events, mutexes, semaphores, waits | partial | an infinite wait no other live thread can satisfy throws |
| Structured exceptions: RaiseException, RtlUnwind | partial | MSVC SetThreadName's `__try/__except` resumes in its handler; CPU faults are not raised yet |
| Time, environment, paths, code pages, version, modules | partial | what the Borderlands 2 boot has reached |
| Virtual memory (Virtual*, memory status, system info), static TLS with callbacks | partial | Borderlands 2 retail boot past its CRT start-up; a module with TLS loaded after start is refused |
| Directory creation and removal, WINMM timers, CommandLineToArgvW | partial | Borderlands 2 retail boot reaches CreateThread |
| File handles and attributes on read-only-by-default mounts, PE resources, Winsock start-up, COM initialisation and task memory | partial | Borderlands 2 retail boot reads its files and RCDATA resource; CoCreateInstance has no class registry and returns REGDB_E_CLASSNOTREG; overlapped I/O is refused |
| Known folders (SHGetFolderPath), directory enumeration (FindFirstFile/Ex, FindNextFile, FindClose) | partial | Borderlands 2 retail boot gets My Documents, made on the port's writable profile mount, and builds its `My Games\Borderlands 2` config paths there; its one search, `Binaries\Win32\*.mdmp`, finds nothing as on a clean install; a search with matches has not run in a product yet |
| Registry reads (RegOpenKey/Ex, RegQueryValueEx, RegEnumKeyEx, RegQueryInfoKey, RegCloseKey; ANSI forms) over an in-memory registry with nothing seeded | partial | Borderlands 2's PhysXLoader finds no `NVIDIA Corporation\PhysX\Runtimes` or `Ageia Technologies` key, as on a clean install, and loads the install's own PhysXCore; nothing writes the registry yet |
| Pagefile-backed file mappings (CreateFileMappingA, MapViewOfFile, UnmapViewOfFile), named through the object namespace | partial | Borderlands 2's PhysXCore DllMain creates and maps its named 24-byte section; file-backed mappings throw, and no second view of one section has run in a product yet |
| Port service state (`HostExtension`) | verified | Borderlands 2's host steam_api.dll answers `SteamAPI_Init` from its own extension |
| WinHTTP synchronous sessions over the host network (libcurl), BSTRs, power information (processor clocks, battery state) | partial | Borderlands 2 retail boot opens its WinHTTP session and registers its secure-failure callback, reads its processor clocks and AC state, and allocates BSTRs; no request has been sent in a product yet; asynchronous sessions and named proxies are refused |
| Direct3D 9 over DXVK native (`win32guest::d3d9`): guest COM proxies, IDirect3D9 queries | partial | Borderlands 2 retail creates IDirect3D9 twice through DXVK 3.1.1 on the host GPU, reads the adapter count, identifier, caps, display mode and two format checks, and releases the first; CreateDevice, QueryInterface and GetAdapterMonitor are not written |
| Winsock sockets over host sockets: socket, bind, options, ioctlsocket, send/recv(from), select, inet_addr/ntoa, gethostbyname, gethostname | partial | Borderlands 2 retail creates its UDP socket (`socket(2, 2, 17)`), sets SO_REUSEADDR, makes it non-blocking and resolves its own host name (`gethostbyname("fedora"): 2 address(es)`); no datagram has been sent or received in a product yet; connect, listen and accept are not written |
| USER32 windows over SDL3: icons and cursors, window classes, top-level windows on host windows (hidden mode keeps them unmapped), Windows 10 frame geometry, window longs, activation and focus, per-thread message queues, Peek/Get/Dispatch/Post, DefWindowProcW, guest window procedures called back on the owning thread | partial | Borderlands 2 retail registers `LaunchUnrealUWindowsClient`, creates its 960x540 window with style 0xcb0000 (client 954x511), which receives WM_GETMINMAXINFO, WM_NCCREATE, WM_CREATE, WM_SIZE and WM_MOVE in its own procedure, and boots on for four minutes; child windows, windows off the main thread and key translation throw; no host input is delivered yet |
| GDI, audio, input | missing | — |

Current focus: whatever the consuming port's boot reaches next.
