#include "win32guest/user/icons.hpp"

namespace win32guest::user {

std::uint32_t Icons::shared(UserHandles &handles, IconKind kind, std::uint32_t module, const image::ResourceKey &name) {
  const auto key = std::make_tuple(kind, module, name);
  const auto found = loaded_.find(key);
  if (found != loaded_.end()) {
    return found->second;
  }
  const std::uint32_t handle = handles.insert(std::make_shared<Icon>(kind, module, name));
  loaded_.emplace(key, handle);
  return handle;
}

} // namespace win32guest::user
