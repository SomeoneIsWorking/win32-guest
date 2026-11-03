#include "win32guest/com/apartments.hpp"

namespace win32guest::com {

Apartments::Result Apartments::initialize(std::uint32_t thread, std::uint32_t model) {
  const auto [entry, inserted] = threads_.try_emplace(thread, Apartment{model, 1});
  if (inserted) {
    return Result::First;
  }
  if (entry->second.model != model) {
    return Result::ChangedMode;
  }
  ++entry->second.count;
  return Result::Again;
}

bool Apartments::uninitialize(std::uint32_t thread) {
  const auto found = threads_.find(thread);
  if (found == threads_.end()) {
    return false;
  }
  if (--found->second.count == 0) {
    threads_.erase(found);
  }
  return true;
}

} // namespace win32guest::com
