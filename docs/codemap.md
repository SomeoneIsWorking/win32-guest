# Codemap

Dependency direction: `services -> process -> loader, kernel, memory, files, text, time, user ->
image, imports, abi -> x86port`. Lucent (logging, text) may be used anywhere; nothing reads the
environment.

| Module | Owns | Entry point |
|---|---|---|
| `memory/address_space` | the 4 GiB guest reservation as one contiguous `X86pMem`; Win32 allocations on 64 KiB boundaries, each page free, reserved or committed with its recorded protection (committed is host read/write); placement at a base, bottom-up from 0x10000000, or top-down below 0x7fff0000; VirtualQuery runs; checked guest reads and writes | `memory::AddressSpace` |
| `memory/guest_heaps` | HeapCreate heaps and the process heap: best-fit blocks with coalescing over 16 MiB chunks | `memory::GuestHeaps` |
| `image/` | PE32 files on disk, images mapped through x86port `pe_image`, module name keys | `image::ImageFile`, `image::MappedImage`, `image::module_key` |
| `imports/catalog` | the host services a process can bind to, each with its stdcall argument count | `imports::Catalog`, `imports::Service` |
| `imports/thunk_table` | the INT3 guest range standing for host code: one address per bound import, and the return-to-host address | `imports::ThunkTable` |
| `loader/module_loader` | mapping the executable and the guest DLLs it reaches, binding imports to guest exports (following forwarders) or thunks, host-owned module handles, GetProcAddress, LoadLibrary, DllMain order | `loader::ModuleLoader` |
| `abi/guest_call` | one guest call into a host service: arguments, string arguments, last error and thread id from the TEB, the EAX result | `abi::GuestCall` |
| `process/guest_thread` | one guest thread: CPU (Windows FPU start state), stack, TEB, JIT engine; nested host-to-guest calls | `process::GuestThread::call` |
| `process/process` | one process: composition of every owner, the PEB, the command line, DllMain attach, the entry point, exit | `process::Process` |
| `process/environment`, `process/tls_indices` | the environment block; TLS slot allocation | `process::Environment`, `process::TlsIndices` |
| `process/static_tls` | PE TLS directories of the start-up images: indices, each thread's TLS array (TEB+0x2C), callbacks | `process::StaticTls` |
| `kernel/dispatcher` | the one lock waitable state changes under; waits on one or all of several objects | `kernel::Dispatcher` |
| `kernel/sync_objects` | events, recursive mutexes, semaphores | `kernel::Event`, `kernel::Mutex`, `kernel::Semaphore` |
| `kernel/handle_table`, `kernel/object_namespace` | guest handles to kernel objects; named objects | `kernel::HandleTable`, `kernel::ObjectNamespace` |
| `files/` | guest drive mounts to host paths, case-insensitively, and back; GetFullPathName's rule | `files::PathMap`, `files::full_path` |
| `text/code_page` | code pages 1252, 437 and UTF-8 to and from UTF-16 | `text::to_utf16`, `text::from_utf16` |
| `time/` | the process clock (file time, 10 MHz counter, ticks); SYSTEMTIME and the host time zone offset | `time::GuestClock`, `time::to_system_time` |
| `user/desktop` | the monitor size and cursor position | `user::Desktop` |
| `services/guest_buffers` | the Win32 buffer conventions services share: character buffers, text conversions, guest scalars | `services::copy_narrow`, `services::load32` |
| `services/kernel32_*`, `services/user32_*` | host services, one file per DLL concern | each file's `kernel32_<concern>()` |
| `services/standard_catalog` | every service file, in one catalog | `services::standard_catalog` |
