#include "win32guest/services/advapi32_tracing.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kRegistrationHandle = 1;
constexpr std::uint32_t kGuidRegistrationBytes = 8; // TRACE_GUID_REGISTRATION
constexpr std::uint32_t kGuidRegistrationHandle = 4;

// (callback, context, control guid, guid count, TRACE_GUID_REGISTRATIONs, mof path, mof name, handle)
void register_trace_guids_w(abi::GuestCall &call, process::Process & /*process*/) {
  const memory::AddressSpace &memory = call.memory();
  for (std::uint32_t index = 0; index < call.arg(3); ++index) {
    store32(memory, call.arg(4) + index * kGuidRegistrationBytes + kGuidRegistrationHandle, kRegistrationHandle);
  }
  store64(memory, call.arg(7), kRegistrationHandle);
  call.ret(kErrorSuccess);
}

// (TRACEHANDLE, two words)
void unregister_trace_guids(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(kErrorSuccess);
}

// Only a provider's enable callback or an enabled provider reaches these.
void enabled_provider_only(abi::GuestCall & /*call*/, process::Process & /*process*/) {
  throw std::logic_error("a trace provider acted as enabled, and no session enables one");
}

constexpr std::array kServices{
    imports::Service{{"advapi32.dll", "RegisterTraceGuidsW"}, register_trace_guids_w, 8},
    imports::Service{{"advapi32.dll", "UnregisterTraceGuids"}, unregister_trace_guids, 2},
    imports::Service{{"advapi32.dll", "TraceEvent"}, enabled_provider_only, 3},
    imports::Service{{"advapi32.dll", "GetTraceLoggerHandle"}, enabled_provider_only, 1},
    imports::Service{{"advapi32.dll", "GetTraceEnableLevel"}, enabled_provider_only, 2},
    imports::Service{{"advapi32.dll", "GetTraceEnableFlags"}, enabled_provider_only, 2},
};

} // namespace

std::span<const imports::Service> advapi32_tracing() {
  return kServices;
}

} // namespace win32guest::services
