#include "win32guest/services/crypt32_stores.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/kernel_object.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/security/trust_roots.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/text.h>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kX509AsnEncoding = 1;
constexpr std::uint32_t kContextBytes = 20; // CERT_CONTEXT
constexpr std::uint32_t kCryptNotFound = 0x80092004;

class CertificateStore final : public kernel::KernelObject {
public:
  std::vector<std::uint32_t> contexts; // guest blocks, each a CERT_CONTEXT then its encoding
};

// A guest CERT_CONTEXT with its encoding after it; pCertInfo is null, the decoded form is not modelled.
std::uint32_t make_context(abi::GuestCall &call,
                           process::Process &process,
                           const std::vector<std::uint8_t> &encoded,
                           std::uint32_t store) {
  const auto size = static_cast<std::uint32_t>(encoded.size());
  memory::GuestHeaps &heaps = process.heaps();
  const auto block = heaps.allocate(heaps.process_heap(), kContextBytes + size, false);
  if (!block) {
    throw std::runtime_error("no guest memory for a certificate");
  }
  const memory::AddressSpace &memory = call.memory();
  store32(memory, *block, kX509AsnEncoding);
  store32(memory, *block + 4, *block + kContextBytes);
  store32(memory, *block + 8, size);
  store32(memory, *block + 12, 0);
  store32(memory, *block + 16, store);
  if (!memory.write(*block + kContextBytes, encoded)) {
    throw std::runtime_error("a certificate block is unmapped");
  }
  return *block;
}

// (provider, store name)
void cert_open_system_store_w(abi::GuestCall &call, process::Process &process) {
  const std::string name = utf8_from_wide(call.wide_string_arg(1));
  auto store = std::make_shared<CertificateStore>();
  const std::uint32_t handle = process.handles().insert(store);
  if (lucent::text::ascii_iequals(name, "ROOT")) {
    for (const auto &encoded : security::host_trust_roots()) {
      store->contexts.push_back(make_context(call, process, encoded, handle));
    }
  }
  call.ret(handle);
}

std::shared_ptr<CertificateStore> store_of(abi::GuestCall &call, process::Process &process) {
  auto store = process.handles().get<CertificateStore>(call.arg(0));
  if (store == nullptr) {
    throw std::runtime_error("a certificate call on a handle that is no store");
  }
  return store;
}

// (store, previous context or null)
void cert_enum_certificates_in_store(abi::GuestCall &call, process::Process &process) {
  const auto store = store_of(call, process);
  auto next = store->contexts.begin();
  if (call.arg(1) != 0) {
    next = std::ranges::find(store->contexts, call.arg(1));
    if (next != store->contexts.end()) {
      ++next;
    }
  }
  if (next == store->contexts.end()) {
    call.set_last_error(kCryptNotFound);
    call.ret(0);
    return;
  }
  call.ret(*next);
}

// (context): contexts live as long as their store.
void cert_free_certificate_context(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(1);
}

// (store, flags)
void cert_close_store(abi::GuestCall &call, process::Process &process) {
  memory::GuestHeaps &heaps = process.heaps();
  for (const std::uint32_t context : store_of(call, process)->contexts) {
    static_cast<void>(heaps.free(heaps.process_heap(), context));
  }
  process.handles().close(call.arg(0));
  call.ret(1);
}

constexpr std::array kServices{
    imports::Service{{"crypt32.dll", "CertOpenSystemStoreW"}, cert_open_system_store_w, 2},
    imports::Service{{"crypt32.dll", "CertEnumCertificatesInStore"}, cert_enum_certificates_in_store, 2},
    imports::Service{{"crypt32.dll", "CertFreeCertificateContext"}, cert_free_certificate_context, 1},
    imports::Service{{"crypt32.dll", "CertCloseStore"}, cert_close_store, 2},
};

} // namespace

std::span<const imports::Service> crypt32_stores() {
  return kServices;
}

} // namespace win32guest::services
