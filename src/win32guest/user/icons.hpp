#pragma once

#include "win32guest/image/mapped_image.hpp"
#include "win32guest/user/user_handles.hpp"

#include <cstdint>
#include <map>
#include <tuple>

namespace win32guest::user {

enum class IconKind : std::uint8_t { Icon, Cursor };

// A loaded icon or cursor: the resource it came from. Module 0 is the system's stock set.
class Icon final : public UserObject {
public:
  Icon(IconKind kind, std::uint32_t module, image::ResourceKey name)
      : kind_(kind), module_(module), name_(std::move(name)) {}

  [[nodiscard]] IconKind kind() const {
    return kind_;
  }
  [[nodiscard]] std::uint32_t module() const {
    return module_;
  }
  [[nodiscard]] const image::ResourceKey &name() const {
    return name_;
  }

private:
  IconKind kind_;
  std::uint32_t module_;
  image::ResourceKey name_;
};

// LoadIcon and LoadCursor's shared handles: one per resource, kept for the process's life.
class Icons {
public:
  std::uint32_t shared(UserHandles &handles, IconKind kind, std::uint32_t module, const image::ResourceKey &name);

private:
  std::map<std::tuple<IconKind, std::uint32_t, image::ResourceKey>, std::uint32_t> loaded_;
};

} // namespace win32guest::user
