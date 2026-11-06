#include "win32guest/services/secur32_sspi.hpp"

#include "win32guest/process/process.hpp"

#include <array>
#include <stdexcept>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kTableVersion = 1; // SECURITY_SUPPORT_PROVIDER_INTERFACE_VERSION

// SecurityFunctionTableA; the first dword is its version, not a method.
constexpr std::array kTable{
    imports::Service{{"secur32.dll", "SecurityFunctionTableVersion"}, nullptr, 0},
    imports::Service{{"secur32.dll", "EnumerateSecurityPackagesA"}, nullptr, 2},
    imports::Service{{"secur32.dll", "QueryCredentialsAttributesA"}, nullptr, 3},
    imports::Service{{"secur32.dll", "AcquireCredentialsHandleA"}, nullptr, 9},
    imports::Service{{"secur32.dll", "FreeCredentialsHandle"}, nullptr, 1},
    imports::Service{{"secur32.dll", "SecurityFunctionTableReserved2"}, nullptr, 0},
    imports::Service{{"secur32.dll", "InitializeSecurityContextA"}, nullptr, 12},
    imports::Service{{"secur32.dll", "AcceptSecurityContext"}, nullptr, 9},
    imports::Service{{"secur32.dll", "CompleteAuthToken"}, nullptr, 2},
    imports::Service{{"secur32.dll", "DeleteSecurityContext"}, nullptr, 1},
    imports::Service{{"secur32.dll", "ApplyControlToken"}, nullptr, 2},
    imports::Service{{"secur32.dll", "QueryContextAttributesA"}, nullptr, 3},
    imports::Service{{"secur32.dll", "ImpersonateSecurityContext"}, nullptr, 1},
    imports::Service{{"secur32.dll", "RevertSecurityContext"}, nullptr, 1},
    imports::Service{{"secur32.dll", "MakeSignature"}, nullptr, 4},
    imports::Service{{"secur32.dll", "VerifySignature"}, nullptr, 4},
    imports::Service{{"secur32.dll", "FreeContextBuffer"}, nullptr, 1},
    imports::Service{{"secur32.dll", "QuerySecurityPackageInfoA"}, nullptr, 2},
    imports::Service{{"secur32.dll", "SecurityFunctionTableReserved3"}, nullptr, 0},
    imports::Service{{"secur32.dll", "SecurityFunctionTableReserved4"}, nullptr, 0},
    imports::Service{{"secur32.dll", "ExportSecurityContext"}, nullptr, 4},
    imports::Service{{"secur32.dll", "ImportSecurityContextA"}, nullptr, 4},
    imports::Service{{"secur32.dll", "AddCredentialsA"}, nullptr, 8},
    imports::Service{{"secur32.dll", "SecurityFunctionTableReserved8"}, nullptr, 0},
    imports::Service{{"secur32.dll", "QuerySecurityContextToken"}, nullptr, 2},
    imports::Service{{"secur32.dll", "EncryptMessage"}, nullptr, 4},
    imports::Service{{"secur32.dll", "DecryptMessage"}, nullptr, 4},
    imports::Service{{"secur32.dll", "SetContextAttributesA"}, nullptr, 4},
};

// (): the process's one table.
void init_security_interface_a(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t table = process.security_tables().vtable(process.memory(), process.thunks(), kTable);
  if (!process.memory().write32(table, kTableVersion)) {
    throw std::runtime_error("cannot write the SSPI function table");
  }
  call.ret(table);
}

constexpr std::array kServices{
    imports::Service{{"secur32.dll", "InitSecurityInterfaceA"}, init_security_interface_a, 0},
};

} // namespace

std::span<const imports::Service> secur32_sspi() {
  return kServices;
}

} // namespace win32guest::services
