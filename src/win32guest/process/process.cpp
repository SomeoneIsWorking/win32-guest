#include "win32guest/process/process.hpp"

#include <lucent/log.h>

#include <array>
#include <stdexcept>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kDllProcessAttach = 1;
// PEB fields; the OS version is Windows 7 SP1, the oldest the retail titles we run support.
constexpr std::uint32_t kPebImageBase = 0x08;
constexpr std::uint32_t kPebOsMajor = 0xa4;
constexpr std::uint32_t kPebOsMinor = 0xa8;
constexpr std::uint32_t kPebOsBuild = 0xac;
constexpr std::uint32_t kPebOsPlatform = 0xb0;
constexpr std::uint32_t kPlatformWin32Nt = 2;

} // namespace

Process::Process(const image::ImageFile &executable, const imports::Catalog &catalog)
    : thunks_(space_, catalog), loader_(space_, executable.path().parent_path(), thunks_),
      executable_(loader_.load_executable(executable)), peb_(make_peb(space_, executable_)),
      main_thread_(*this, kMainThreadId) {
}

std::uint32_t Process::make_peb(memory::AddressSpace &space, const image::MappedImage &executable) {
  const auto peb = space.commit_anywhere(memory::kPageSize);
  if (!peb) {
    throw std::runtime_error("no guest room for the PEB");
  }
  const std::array<std::pair<std::uint32_t, std::uint32_t>, 5> fields{{
      {kPebImageBase, executable.base()},
      {kPebOsMajor, 6},
      {kPebOsMinor, 1},
      {kPebOsBuild, 7601},
      {kPebOsPlatform, kPlatformWin32Nt},
  }};
  for (const auto &[offset, value] : fields) {
    if (!space.write32(*peb + offset, value)) {
      throw std::runtime_error("cannot write the PEB");
    }
  }
  return *peb;
}

std::uint32_t Process::run() {
  const auto &modules = loader_.modules();
  // Dependencies are mapped after their importers, so attach in reverse mapping order.
  for (auto module = modules.rbegin(); module != modules.rend() && !exit_requested(); ++module) {
    const image::MappedImage &dll = **module;
    if (&dll == &executable_ || dll.entry() == 0) {
      continue;
    }
    lucent::info("process", "DllMain {} at {:#010x}", dll.name(), dll.entry());
    const std::array<std::uint32_t, 3> args{dll.base(), kDllProcessAttach, 0};
    if (main_thread_.call(dll.entry(), args) == 0 && !exit_requested()) {
      throw std::runtime_error(dll.name() + " refused process attach");
    }
  }
  if (!exit_requested()) {
    lucent::info("process", "entry {} at {:#010x}", executable_.name(), executable_.entry());
    const std::uint32_t result = main_thread_.call(executable_.entry(), {});
    if (!exit_requested()) {
      request_exit(result);
    }
  }
  lucent::info("process", "exit code {:#x}", *exit_code_);
  return *exit_code_;
}

} // namespace win32guest::process
