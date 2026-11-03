# Project state

| Capability | State | Evidence |
|---|---|---|
| PE loading, import binding, forwarders, DllMain order | verified | Borderlands 2 retail: every guest DLL attaches |
| Run-time LoadLibrary with nested DllMain | verified | bifrost.dll loads d3dx9_43.dll from its DllMain |
| Heaps, TLS, critical sections, interlocked, SList | partial | single guest thread only |
| Events, mutexes, semaphores, waits | partial | single guest thread: an unsatisfiable infinite wait throws |
| Time, environment, paths, code pages, version, modules | partial | what the Borderlands 2 boot has reached |
| Virtual memory (Virtual*, memory status, system info), static TLS with callbacks | partial | Borderlands 2 retail boot past its CRT start-up; a module with TLS loaded after start is refused |
| Directory creation and removal, WINMM timers, CommandLineToArgvW | partial | Borderlands 2 retail boot reaches CreateThread |
| File handles, threads, USER32 windows, GDI, D3D9, audio, input | missing | — |

Current focus: whatever the consuming port's boot reaches next.
