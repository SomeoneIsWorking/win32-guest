#pragma once

#include "win32guest/kernel/kernel_object.hpp"
#include "win32guest/text/caseless.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::registry {

// The predefined keys a registry call may name instead of an opened handle.
inline constexpr std::uint32_t kClassesRoot = 0x80000000;
inline constexpr std::uint32_t kCurrentUser = 0x80000001;
inline constexpr std::uint32_t kLocalMachine = 0x80000002;
inline constexpr std::uint32_t kUsers = 0x80000003;

inline constexpr std::uint32_t kTypeSz = 1;
inline constexpr std::uint32_t kTypeExpandSz = 2;
inline constexpr std::uint32_t kTypeMultiSz = 7;

// A value as the registry stores it; strings are UTF-16LE with their terminators.
struct Value {
  std::uint32_t type;
  std::vector<std::uint8_t> data;
};

// One key: subkeys and values by name in Windows's caseless order, which is also enumeration order.
// An opened handle holds the key alive.
class Key final : public kernel::KernelObject {
public:
  // The direct subkey `name`; null when there is none.
  [[nodiscard]] std::shared_ptr<Key> subkey(std::string_view name) const;
  std::shared_ptr<Key> create_subkey(std::string_view name);
  // The value `name`, "" for the default value; null when there is none.
  [[nodiscard]] const Value *value(std::string_view name) const;
  void set_value(std::string_view name, Value value);

  [[nodiscard]] const std::map<std::string, std::shared_ptr<Key>, text::CaselessLess> &subkeys() const {
    return subkeys_;
  }
  [[nodiscard]] const std::map<std::string, Value, text::CaselessLess> &values() const {
    return values_;
  }

private:
  std::map<std::string, std::shared_ptr<Key>, text::CaselessLess> subkeys_;
  std::map<std::string, Value, text::CaselessLess> values_;
};

// The process's registry, held in memory: the four predefined roots and whatever the port seeds.
// A key no one seeded is absent, as on a Windows install where nothing wrote it. Services reach it
// under the guest lock.
class Registry {
public:
  Registry();

  // The predefined root `hkey` names; null for any other value.
  [[nodiscard]] std::shared_ptr<Key> root(std::uint32_t hkey) const;
  // The key at the backslash-separated `path` below `base`; `base` itself for an empty path, null
  // when a component is missing.
  [[nodiscard]] static std::shared_ptr<Key> open(const std::shared_ptr<Key> &base, std::string_view path);
  // The same, creating each missing component.
  static std::shared_ptr<Key> create(const std::shared_ptr<Key> &base, std::string_view path);

private:
  std::map<std::uint32_t, std::shared_ptr<Key>> roots_;
};

} // namespace win32guest::registry
