# win32-guest

A 32-bit Windows process for retail game executables, run on x86port without Wine: the guest
address space, PE loading, import binding to host services, guest threads, kernel objects and the
Win32 API surface those executables call. Title-neutral; a port supplies the executable, its drive
mounts and the modules it wants host-owned.

```cmake
add_subdirectory(<win32-guest> win32guest EXCLUDE_FROM_ALL)   # after x86port and Lucent
target_link_libraries(<port> PRIVATE win32guest::win32guest)
```

```cpp
win32guest::image::ImageFile exe(path);
win32guest::process::Process process(exe, win32guest::services::standard_catalog(), options);
const std::uint32_t exit_code = process.run();
```

Built with Clang (`CMAKE_CXX_COMPILER_ID=Clang`), C++20, `-Werror`; `.clang-format` and
`.clang-tidy` are the style. See [docs/codemap.md](docs/codemap.md) for where each concept lives and
[docs/project-state.md](docs/project-state.md) for what works.

Built with AI assistance (Claude and other LLMs).
