#include "win32guest/services/advapi32_registry.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/registry/registry.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <lucent/log.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

using abi::GuestCall;
using process::Process;
using registry::Key;

// The key a registry argument names: a predefined root or an opened key handle; null otherwise.
std::shared_ptr<Key> key_of(Process &process, std::uint32_t hkey) {
  if (auto root = process.registry().root(hkey)) {
    return root;
  }
  return process.handles().get<Key>(hkey);
}

// A narrow name argument as host UTF-8; a null pointer is the empty name.
std::string narrow_name(const GuestCall &call, unsigned index) {
  return call.arg(index) == 0 ? std::string{} : utf8_from_ansi(call.string_arg(index));
}

bool is_string(std::uint32_t type) {
  return type == registry::kTypeSz || type == registry::kTypeExpandSz || type == registry::kTypeMultiSz;
}

// The bytes the narrow API returns for a value: strings in the ANSI code page, the rest as stored.
std::vector<std::uint8_t> narrow_data(const registry::Value &value) {
  if (!is_string(value.type)) {
    return value.data;
  }
  std::u16string units(value.data.size() / 2, u'\0');
  std::copy_n(value.data.begin(), units.size() * 2, reinterpret_cast<std::uint8_t *>(units.data()));
  const std::string text = ansi(utf8_from_wide(units));
  return {text.begin(), text.end()};
}

void open_key(GuestCall &call, Process &process, const std::string &path, std::uint32_t result) {
  if (result == 0) {
    call.ret(kErrorInvalidParameter);
    return;
  }
  store32(call.memory(), result, 0);
  const std::shared_ptr<Key> base = key_of(process, call.arg(0));
  if (!base) {
    call.ret(kErrorInvalidHandle);
    return;
  }
  const std::shared_ptr<Key> key = registry::Registry::open(base, path);
  lucent::debug("registry", "open {:#x}\\{}: {}", call.arg(0), path, key ? "found" : "absent");
  if (!key) {
    call.ret(kErrorFileNotFound);
    return;
  }
  store32(call.memory(), result, process.handles().insert(key));
  call.ret(kErrorSuccess);
}

// (key, subkey, options, access, result)
void reg_open_key_ex_a(GuestCall &call, Process &process) {
  open_key(call, process, narrow_name(call, 1), call.arg(4));
}

// (key, subkey, result): an empty subkey hands back the key itself.
void reg_open_key_a(GuestCall &call, Process &process) {
  const std::string path = narrow_name(call, 1);
  if (path.empty() && call.arg(2) != 0 && key_of(process, call.arg(0))) {
    store32(call.memory(), call.arg(2), call.arg(0));
    call.ret(kErrorSuccess);
    return;
  }
  open_key(call, process, path, call.arg(2));
}

// (key)
void reg_close_key(GuestCall &call, Process &process) {
  const std::uint32_t hkey = call.arg(0);
  if (process.registry().root(hkey)) {
    call.ret(kErrorSuccess);
    return;
  }
  if (!process.handles().get<Key>(hkey)) {
    call.ret(kErrorInvalidHandle);
    return;
  }
  process.handles().close(hkey);
  call.ret(kErrorSuccess);
}

// (key, value name, reserved, type, data, data size)
void reg_query_value_ex_a(GuestCall &call, Process &process) {
  const std::uint32_t data = call.arg(4);
  const std::uint32_t size = call.arg(5);
  const std::shared_ptr<Key> key = key_of(process, call.arg(0));
  if (!key) {
    call.ret(kErrorInvalidHandle);
    return;
  }
  if (data != 0 && size == 0) {
    call.ret(kErrorInvalidParameter);
    return;
  }
  const std::string name = narrow_name(call, 1);
  const registry::Value *value = key->value(name);
  lucent::debug("registry", "query {:#x} \"{}\": {}", call.arg(0), name, value ? "found" : "absent");
  if (value == nullptr) {
    call.ret(kErrorFileNotFound);
    return;
  }
  const std::vector<std::uint8_t> bytes = narrow_data(*value);
  if (call.arg(3) != 0) {
    store32(call.memory(), call.arg(3), value->type);
  }
  if (size == 0) {
    call.ret(kErrorSuccess);
    return;
  }
  const std::uint32_t capacity = load32(call.memory(), size);
  store32(call.memory(), size, static_cast<std::uint32_t>(bytes.size()));
  if (data == 0) {
    call.ret(kErrorSuccess);
    return;
  }
  if (capacity < bytes.size()) {
    call.ret(kErrorMoreData);
    return;
  }
  if (!call.memory().write(data, bytes)) {
    call.ret(kErrorNoAccess);
    return;
  }
  call.ret(kErrorSuccess);
}

// (key, index, name, name chars, reserved, class, class chars, last write time)
void reg_enum_key_ex_a(GuestCall &call, Process &process) {
  const std::shared_ptr<Key> key = key_of(process, call.arg(0));
  if (!key) {
    call.ret(kErrorInvalidHandle);
    return;
  }
  const std::uint32_t index = call.arg(1);
  if (call.arg(2) == 0 || call.arg(3) == 0) {
    call.ret(kErrorInvalidParameter);
    return;
  }
  if (index >= key->subkeys().size()) {
    call.ret(kErrorNoMoreItems);
    return;
  }
  const std::string name = ansi(std::next(key->subkeys().begin(), index)->first);
  const std::uint32_t capacity = load32(call.memory(), call.arg(3));
  if (name.size() >= capacity) {
    call.ret(kErrorMoreData);
    return;
  }
  const Copied copied = copy_narrow(call.memory(), {call.arg(2), capacity}, name);
  store32(call.memory(), call.arg(3), copied.length);
  if (call.arg(5) != 0 && call.arg(6) != 0) {
    copy_narrow(call.memory(), {call.arg(5), load32(call.memory(), call.arg(6))}, "");
    store32(call.memory(), call.arg(6), 0);
  }
  if (call.arg(7) != 0) {
    store64(call.memory(), call.arg(7), 0);
  }
  call.ret(kErrorSuccess);
}

// (key, class, class chars, reserved, subkeys, longest subkey, longest class, values, longest value
// name, longest value data, security descriptor size, last write time)
void reg_query_info_key_a(GuestCall &call, Process &process) {
  const std::shared_ptr<Key> key = key_of(process, call.arg(0));
  if (!key) {
    call.ret(kErrorInvalidHandle);
    return;
  }
  std::size_t longest_subkey = 0;
  for (const auto &entry : key->subkeys()) {
    longest_subkey = std::max(longest_subkey, ansi(entry.first).size());
  }
  std::size_t longest_name = 0;
  std::size_t longest_data = 0;
  for (const auto &[name, value] : key->values()) {
    longest_name = std::max(longest_name, ansi(name).size());
    longest_data = std::max(longest_data, narrow_data(value).size());
  }
  if (call.arg(1) != 0 && call.arg(2) != 0) {
    copy_narrow(call.memory(), {call.arg(1), load32(call.memory(), call.arg(2))}, "");
    store32(call.memory(), call.arg(2), 0);
  }
  const std::array<std::pair<unsigned, std::size_t>, 7> counts{{
      {4, key->subkeys().size()},
      {5, longest_subkey},
      {6, 0},
      {7, key->values().size()},
      {8, longest_name},
      {9, longest_data},
      {10, 0},
  }};
  for (const auto &[index, count] : counts) {
    if (call.arg(index) != 0) {
      store32(call.memory(), call.arg(index), static_cast<std::uint32_t>(count));
    }
  }
  if (call.arg(11) != 0) {
    store64(call.memory(), call.arg(11), 0);
  }
  call.ret(kErrorSuccess);
}

constexpr std::array kServices{
    imports::Service{{"advapi32.dll", "RegOpenKeyExA"}, reg_open_key_ex_a, 5},
    imports::Service{{"advapi32.dll", "RegOpenKeyA"}, reg_open_key_a, 3},
    imports::Service{{"advapi32.dll", "RegCloseKey"}, reg_close_key, 1},
    imports::Service{{"advapi32.dll", "RegQueryValueExA"}, reg_query_value_ex_a, 6},
    imports::Service{{"advapi32.dll", "RegEnumKeyExA"}, reg_enum_key_ex_a, 8},
    imports::Service{{"advapi32.dll", "RegQueryInfoKeyA"}, reg_query_info_key_a, 12},
};

} // namespace

std::span<const imports::Service> advapi32_registry() {
  return kServices;
}

} // namespace win32guest::services
