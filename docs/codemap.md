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
| `imports/thunk_table` | the INT3 guest range standing for host code: one address per bound import, the return-to-host address and the exception-handler return address | `imports::ThunkTable` |
| `loader/module_loader` | mapping the executable and the guest DLLs it reaches, binding imports to guest exports (following forwarders) or thunks, host-owned module handles, GetProcAddress, LoadLibrary, DllMain order | `loader::ModuleLoader` |
| `abi/guest_call` | one guest call into a host service: arguments, string arguments, last error and thread id from the TEB, the EAX result, or a transfer when the service set EIP and ESP itself | `abi::GuestCall` |
| `process/guest_lock` | the one lock a guest thread holds to run guest code or a host service, taken in arrival order; released around blocking waits | `process::GuestLock` |
| `process/guest_code` | the process's one JIT engine, shared by every thread, the running thread being the run's user | `process::GuestCode` |
| `process/guest_thread` | one guest thread: CPU (Windows FPU start state), stack, TEB, its ExitThread request; nested host-to-guest calls, yielding the guest lock when a run budget is spent | `process::GuestThread::call` |
| `process/threads` | the guest threads: the main thread, CreateThread's host threads with thread attach and detach, suspension, the join at process exit | `process::Threads` |
| `process/structured_exceptions` | x86 SEH over the FS:[0] chain: RaiseException dispatch with its state on the guest stack, handler returns, RtlUnwind | `process::StructuredExceptions` |
| `process/process` | one process: composition of every owner, the PEB, the command line, DllMain process and thread attach, the entry point, a thread's blocking wait, exit and the first thread failure | `process::Process` |
| `process/environment`, `process/tls_indices` | the environment block; TLS slot allocation | `process::Environment`, `process::TlsIndices` |
| `process/static_tls` | PE TLS directories of the start-up images: indices, each thread's TLS array (TEB+0x2C), callbacks | `process::StaticTls` |
| `kernel/dispatcher` | the one lock waitable state changes under; waits on one or all of several objects | `kernel::Dispatcher` |
| `kernel/sync_objects` | events, recursive mutexes, semaphores, SRW locks, thread objects with their suspend count | `kernel::Event`, `kernel::Mutex`, `kernel::Semaphore`, `kernel::SrwLock`, `kernel::Thread` |
| `kernel/address_objects` | host objects for guest structures named by address (CRITICAL_SECTION, SRWLOCK) | `kernel::AddressObjects` |
| `kernel/processors` | the processor count and affinity mask the guest sees | `kernel::guest_processors` |
| `kernel/handle_table`, `kernel/object_namespace` | guest handles to kernel objects; named objects | `kernel::HandleTable`, `kernel::ObjectNamespace` |
| `files/` | guest drive mounts to host paths, case-insensitively, and back; GetFullPathName's rule | `files::PathMap`, `files::full_path` |
| `text/code_page` | code pages 1252, 437 and UTF-8 to and from UTF-16 | `text::to_utf16`, `text::from_utf16` |
| `time/` | the process clock (file time, 10 MHz counter, ticks); SYSTEMTIME and the host time zone offset | `time::GuestClock`, `time::to_system_time` |
| `user/desktop` | the monitor size and cursor position | `user::Desktop` |
| `services/guest_buffers` | the Win32 buffer conventions services share: character buffers, text conversions, guest scalars | `services::copy_narrow`, `services::load32` |
| `services/kernel32_*`, `services/user32_*` | host services, one file per DLL concern | each file's `kernel32_<concern>()` |
| `services/standard_catalog` | every service file, in one catalog | `services::standard_catalog` |
