# win32-guest — agent guidance

Read [docs/codemap.md](docs/codemap.md) before adding anything, and
[docs/project-state.md](docs/project-state.md) for what is implemented.

- Title-neutral: nothing here names a game. A port's choices (mounts, host-owned modules, screen
  size) arrive through `ProcessOptions`.
- One owner per Win32 concept. A host service lives in the `services/` file for its DLL and
  concern, registered in that file's `kServices` with its stdcall argument count; the thread does
  the return. A service that cannot honour a call throws, which stops the run naming the import —
  never a plausible default.
- State a service changes lives in its owner (`kernel/`, `memory/`, `process/`), reached through
  `process::Process`. Waitable object state changes only under `kernel::Dispatcher`.
- Guest instruction gaps are x86port work, made in its dev checkout and proven in a consuming port.
- Proven only in a consuming port's running product; there is no test suite here.
