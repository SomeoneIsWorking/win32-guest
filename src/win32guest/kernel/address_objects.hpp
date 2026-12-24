#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace win32guest::kernel {

// Host objects standing for guest structures the guest names by address, as a CRITICAL_SECTION or
// an SRWLOCK; one is made the first time an address is used.
template <class T> class AddressObjects {
public:
  // `arguments` make the object.
  template <class... Arguments> [[nodiscard]] std::shared_ptr<T> at(std::uint32_t address, Arguments... arguments) {
    std::shared_ptr<T> &slot = objects_[address];
    if (slot == nullptr) {
      slot = std::make_shared<T>(arguments...);
    }
    return slot;
  }
  // The structure was initialised again or deleted: its next use starts a fresh object.
  void reset(std::uint32_t address) {
    objects_.erase(address);
  }

private:
  std::unordered_map<std::uint32_t, std::shared_ptr<T>> objects_;
};

} // namespace win32guest::kernel
