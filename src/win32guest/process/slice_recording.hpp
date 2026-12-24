#pragma once

#include "win32guest/imports/thunk_table.hpp"
#include "win32guest/memory/address_space.hpp"

#include "cpu.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace win32guest::process {

// Records slices of guest threads for x86port's slice_replay (x86port tools/slice/slice_recorder.h). Only in a build
// made with WIN32GUEST_SLICES, and then only when the variable of that name is set: `DIRECTORY:CALLS:ID[,ID...]`, the
// thread ids in hexadecimal. Each SIGUSR2 records one slice of CALLS host calls of each of those threads, from its
// next host call on, into DIRECTORY. While it is set no host call is a leaf, so each comes through the dispatch.
class SliceRecording {
public:
  // Null when the variable is not set; throws std::runtime_error when it is malformed.
  static std::unique_ptr<SliceRecording> from_environment(const memory::AddressSpace &space);

  // The thread is dispatching the host call at cpu.eip, `thunk` when it is an import. True in the recording child.
  // `started` is set where the child begins, whose caller then gives the thread an engine of its own.
  bool begin_call(const X86pCpu &cpu, std::uint32_t thread, bool &started);
  // Whether the recording child answers this call itself, with 0, because it has no GPU to draw with.
  static bool answers(const imports::Thunk &thunk);

private:
  struct Target {
    explicit Target(std::uint32_t thread_id) : thread(thread_id) {}
    std::uint32_t thread;
    std::atomic<std::uint32_t> requests_seen = 0;
  };
  SliceRecording(const memory::AddressSpace &space, std::filesystem::path directory, std::uint32_t calls)
      : space_(space), directory_(std::move(directory)), calls_(calls) {}

  const memory::AddressSpace &space_;
  std::filesystem::path directory_;
  std::uint32_t calls_;
  std::vector<std::unique_ptr<Target>> targets_;
  bool recording_ = false;
};

} // namespace win32guest::process
