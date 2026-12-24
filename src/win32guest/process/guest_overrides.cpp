#include "win32guest/process/guest_overrides.hpp"

#include <lucent/log.h>

#include <format>
#include <stdexcept>
#include <utility>

namespace win32guest::process {

void GuestOverrides::require_free(std::uint32_t address) const {
  if (by_address_.contains(address) || natives_.contains(address)) {
    throw std::invalid_argument(std::format("a second override at {:#010x}", address));
  }
}

void GuestOverrides::add(GuestOverride entry, const EntryCode &code) {
  const std::uint32_t address = entry.address;
  require_free(address);
  by_address_.emplace(address, Entry{std::move(entry), code});
}

void GuestOverrides::add(const NativeFunction &function) {
  require_free(function.address);
  natives_.emplace(function.address, function.leaf);
}

const GuestOverride *GuestOverrides::enter(std::uint32_t address) {
  const auto found = by_address_.find(address);
  if (found == by_address_.end()) {
    return nullptr;
  }
  ++found->second.calls;
  return &found->second.override_;
}

void GuestOverrides::report() const {
  for (const auto &[address, entry] : by_address_) {
    lucent::info(
        "override", "{}!{} at {:#010x}: {} calls", entry.override_.module, entry.override_.name, address, entry.calls);
  }
}

} // namespace win32guest::process
