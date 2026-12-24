#include "win32guest/imports/thunk_table.hpp"

#include <lucent/log.h>

#include <map>
#include <stdexcept>
#include <vector>

namespace win32guest::imports {
namespace {

constexpr std::uint8_t kInt3 = 0xcc;

} // namespace

ThunkTable::ThunkTable(memory::AddressSpace &space, const Catalog &catalog) : catalog_(catalog) {
  thunks_.reserve(kCapacity);
  const std::uint32_t bytes = kCapacity * kStride;
  const auto base = space.commit_top_down(bytes);
  if (!base) {
    throw std::runtime_error("no guest room for the import thunk range");
  }
  base_ = *base;
  const std::vector<std::uint8_t> fill(bytes, kInt3);
  if (!space.write(base_, fill)) {
    throw std::runtime_error("cannot fill the import thunk range");
  }
}

std::uint32_t ThunkTable::bind(ImportName name) {
  std::string key = import_key(name);
  if (auto found = by_key_.find(key); found != by_key_.end()) {
    return found->second;
  }
  if (thunks_.size() + kReserved >= kCapacity) {
    throw std::runtime_error("import thunk range is full binding " + key);
  }
  thunks_.push_back({std::string(name.dll), std::string(name.symbol), catalog_.find(name)});
  bound_.store(static_cast<std::uint32_t>(thunks_.size()), std::memory_order_release);
  const std::uint32_t address = base_ + static_cast<std::uint32_t>(thunks_.size() - 1 + kReserved) * kStride;
  by_key_.emplace(std::move(key), address);
  return address;
}

Thunk *ThunkTable::at(std::uint32_t address) {
  if (!contains(address) || address % kStride != base_ % kStride || address - base_ < kReserved * kStride) {
    return nullptr;
  }
  const std::uint32_t index = (address - base_) / kStride - kReserved;
  return index < bound_.load(std::memory_order_acquire) ? thunks_.data() + index : nullptr;
}

void ThunkTable::report() const {
  std::map<std::string, std::vector<const Thunk *>> missing;
  std::size_t implemented = 0;
  for (const Thunk &thunk : thunks_) {
    if (thunk.service == nullptr) {
      missing[thunk.dll].push_back(&thunk);
    } else {
      ++implemented;
    }
  }
  for (const auto &[dll, thunks] : missing) {
    std::string symbols;
    for (const Thunk *thunk : thunks) {
      symbols += " " + thunk->symbol;
    }
    lucent::warn("imports", "unimplemented {} {} imports:{}", thunks.size(), dll, symbols);
  }
  lucent::info("imports", "{} imports bound to host thunks, {} implemented", thunks_.size(), implemented);
}

} // namespace win32guest::imports
