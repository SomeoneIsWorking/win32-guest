#include "win32guest/services/kernel32_resources.hpp"

#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <charconv>
#include <string>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorInvalidHandle = 6;
constexpr std::uint32_t kErrorResourceNameNotFound = 1814;
// A name or type argument below this is an integer ID (MAKEINTRESOURCE).
constexpr std::uint32_t kIntegerResourceLimit = 0x10000;

// HMODULE 0 is the executable; a module host services provide has no resources.
const image::MappedImage *module_of(process::Process &process, std::uint32_t handle) {
  return handle == 0 ? &process.executable() : process.modules().image_at(handle);
}

// FindResource's key rule: an integer ID, "#<decimal>" as that ID, or a name.
image::ResourceKey key_arg(abi::GuestCall &call, unsigned index, bool wide_strings) {
  if (call.arg(index) < kIntegerResourceLimit) {
    return static_cast<std::uint16_t>(call.arg(index));
  }
  std::u16string name = wide_strings ? call.wide_string_arg(index) : wide(utf8_from_ansi(call.string_arg(index)));
  if (name.size() > 1 && name[0] == u'#') {
    const std::string digits(name.begin() + 1, name.end());
    std::uint16_t id = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
    if (error == std::errc() && end == digits.data() + digits.size()) {
      return id;
    }
  }
  return name;
}

// (module, name, type)
void find_resource(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const image::MappedImage *module = module_of(process, call.arg(0));
  if (module == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const auto found = module->find_resource(key_arg(call, 2, wide_strings), key_arg(call, 1, wide_strings));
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
  const image::MappedImage *module = module_of(process, call.arg(0));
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
