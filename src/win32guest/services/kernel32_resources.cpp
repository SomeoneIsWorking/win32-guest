#include "win32guest/services/kernel32_resources.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/resource_arguments.hpp"

#include <array>

namespace win32guest::services {
namespace {

// (module, name, type)
void find_resource(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const image::MappedImage *module = resource_module(process, call.arg(0));
  if (module == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const auto found = module->find_resource(resource_key(call, 2, wide_strings), resource_key(call, 1, wide_strings));
  if (!found) {
    call.set_last_error(kErrorResourceNameNotFound);
    call.ret(0);
    return;
  }
  call.ret(found->entry);
}

void find_resource_a(abi::GuestCall &call, process::Process &process) {
  find_resource(call, process, false);
}

void find_resource_w(abi::GuestCall &call, process::Process &process) {
  find_resource(call, process, true);
}

std::optional<X86pPeResource> resource_arg(abi::GuestCall &call, process::Process &process) {
  const image::MappedImage *module = resource_module(process, call.arg(0));
  auto found = module == nullptr ? std::nullopt : module->resource_at(call.arg(1));
  if (!found) {
    call.set_last_error(kErrorInvalidHandle);
  }
  return found;
}

// A resource's HGLOBAL is its data in the mapped image, so locking it returns the same address.
void load_resource(abi::GuestCall &call, process::Process &process) {
  const auto found = resource_arg(call, process);
  call.ret(found ? found->data : 0);
}

void size_of_resource(abi::GuestCall &call, process::Process &process) {
  const auto found = resource_arg(call, process);
  call.ret(found ? found->size : 0);
}

void lock_resource(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(call.arg(0));
}

// Obsolete since Win32: always FALSE.
void free_resource(abi::GuestCall &call, process::Process & /*process*/) {
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "FindResourceA"}, find_resource_a, 3},
    imports::Service{{"kernel32.dll", "FindResourceW"}, find_resource_w, 3},
    imports::Service{{"kernel32.dll", "LoadResource"}, load_resource, 2},
    imports::Service{{"kernel32.dll", "SizeofResource"}, size_of_resource, 2},
    imports::Service{{"kernel32.dll", "LockResource"}, lock_resource, 1},
    imports::Service{{"kernel32.dll", "FreeResource"}, free_resource, 1},
};

} // namespace

std::span<const imports::Service> kernel32_resources() {
  return kServices;
}

} // namespace win32guest::services
