#pragma once

#include "win32guest/image/image_file.hpp"
#include "win32guest/imports/catalog.hpp"
#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/loader/module_loader.hpp"
#include "win32guest/memory/address_space.hpp"
#include "win32guest/process/guest_thread.hpp"

#include <cstdint>
#include <optional>

namespace win32guest::process {

// One guest Win32 process: its address space, import thunks, mapped modules, process environment
// block and main thread. Host services reach the process through the Process& they are handed.
class Process {
public:
  static constexpr std::uint32_t kProcessId = 0x1000;
  static constexpr std::uint32_t kMainThreadId = 0x1004;

  // Maps `executable` and the guest DLLs it reaches beside it, binding every import.
  Process(const image::ImageFile &executable, const imports::Catalog &catalog);

  // Runs each guest DLL's entry point for process attach, then the executable's entry point, until
  // the process exits. Returns the exit code. Throws std::runtime_error when guest execution stops.
  std::uint32_t run();

  void request_exit(std::uint32_t code) {
    exit_code_ = code;
  }
  [[nodiscard]] bool exit_requested() const {
    return exit_code_.has_value();
  }

  [[nodiscard]] memory::AddressSpace &memory() {
    return space_;
  }
  [[nodiscard]] imports::ThunkTable &thunks() {
    return thunks_;
  }
  [[nodiscard]] const loader::ModuleLoader &modules() const {
    return loader_;
  }
  [[nodiscard]] const image::MappedImage &executable() const {
    return executable_;
  }
  [[nodiscard]] std::uint32_t peb() const {
    return peb_;
  }

private:
  static std::uint32_t make_peb(memory::AddressSpace &space, const image::MappedImage &executable);

  memory::AddressSpace space_;
  imports::ThunkTable thunks_;
  loader::ModuleLoader loader_;
  const image::MappedImage &executable_;
  std::uint32_t peb_;
  GuestThread main_thread_;
  std::optional<std::uint32_t> exit_code_;
};

} // namespace win32guest::process
