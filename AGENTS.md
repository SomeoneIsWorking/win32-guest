# win32-guest — agent guidance

[docs/codemap.md](docs/codemap.md) maps the modules; [docs/project-state.md](docs/project-state.md)
says what is implemented.

- Title-neutral: nothing here names a game. A port's choices (mounts, host-owned modules, screen
  size) arrive through `ProcessOptions`.
- A host service lives in the `services/` file for its DLL and concern, registered in that file's
  `kServices` with its stdcall argument count; the thread does the return. A service that cannot
  honour a call throws, which stops the run naming the import.
- State a service changes lives in its owner (`kernel/`, `memory/`, `process/`), reached through
  `process::Process`. Waitable object state changes only under `kernel::Dispatcher`.
- Guest instruction gaps belong to x86port.
- There is no test suite here; changes are proven in a consuming port's running product.

- Per-operation cost metering is missing and needs building: Lucent `lucent::perf` scopes (`OperationMeter`) reporting the run-end lines of the re-harness `perf-units` skill.
