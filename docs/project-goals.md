# Project goals

## G001: retail Windows executables run on x86port without Wine

A port runs the player's own 32-bit Windows game executable through x86port, with win32-guest as its
Windows process: address space, PE loading, imports bound to host services, guest threads, kernel
objects and the Win32 API surface the executable calls.

Success: a consuming port boots its retail executable to its own menus and play on Linux and macOS,
with every unmodelled call stopping the run by name.

Constraints and non-goals: title-neutral (a port's choices arrive through `ProcessOptions`); no Wine,
Proton or Windows system DLLs beyond the redistributables a game ships; no test suite of its own,
changes are proven in a consuming port's running product.

## G002: host services cost no more than the work they model

A guest that is idle on Windows is idle here: waits, locks and handoffs do no work beyond what their
state change requires, measured in load-independent units (`perf-units`).
