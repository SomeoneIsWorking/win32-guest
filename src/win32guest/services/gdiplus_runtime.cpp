#include "win32guest/services/gdiplus_runtime.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <stdexcept>

namespace win32guest::services {
namespace {

using process::Process;

constexpr std::uint32_t kStatusOk = 0;
constexpr std::uint32_t kStatusUnsupportedVersion = 17;
constexpr std::uint32_t kSupportedVersion = 1;
constexpr std::uint32_t kStartupToken = 1;

// (token out, GdiplusStartupInput, GdiplusStartupOutput)
void gdiplus_startup(abi::GuestCall &call, Process & /*process*/) {
  const memory::AddressSpace &memory = call.memory();
  if (call.arg(2) != 0) {
    throw std::runtime_error("GdiplusStartup's output hooks are not modelled");
  }
  if (load32(memory, call.arg(1)) != kSupportedVersion) {
    call.ret(kStatusUnsupportedVersion);
    return;
  }
  store32(memory, call.arg(0), kStartupToken);
  call.ret(kStatusOk);
}

// (size)
void gdip_alloc(abi::GuestCall &call, Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  call.ret(heaps.allocate(heaps.process_heap(), call.arg(0), false).value_or(0));
}

// (block)
void gdip_free(abi::GuestCall &call, Process &process) {
  if (call.arg(0) != 0) {
    memory::GuestHeaps &heaps = process.heaps();
    heaps.free(heaps.process_heap(), call.arg(0));
  }
}

constexpr std::array kServices{
    imports::Service{{"gdiplus.dll", "GdiplusStartup"}, gdiplus_startup, 3},
    imports::Service{{"gdiplus.dll", "GdipAlloc"}, gdip_alloc, 1},
    imports::Service{{"gdiplus.dll", "GdipFree"}, gdip_free, 1},
};

} // namespace

std::span<const imports::Service> gdiplus_runtime() {
  return kServices;
}

} // namespace win32guest::services
