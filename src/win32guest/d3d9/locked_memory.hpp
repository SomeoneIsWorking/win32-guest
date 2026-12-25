#pragma once

#include "win32guest/process/process.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace win32guest::d3d9 {

// What a lock does with the guest's copy: fill it from DXVK's memory on lock, write it back on
// unlock.
struct LockCopies {
  bool in;
  bool out;
};

// The guest's view of locked DXVK memory. DXVK hands out host pointers the guest cannot address, so
// each lock gets a block of guest memory the guest reads and writes until its unlock. Locks of one
// subresource nest; an unlock closes the newest.
class LockedMemory {
public:
  // A guest object and its subresource (buffer 0, a level, or a face and level).
  using Key = std::pair<std::uint32_t, std::uint32_t>;

  // The guest address standing for `bytes` of DXVK memory at `host`. A guest may lock more than there is and writes
  // only what fits; `asked` is then the size of its block, and no more than `bytes` of it is ever copied.
  std::uint32_t open(process::Process &process,
                     Key key,
                     std::uint8_t *host,
                     std::uint32_t bytes,
                     LockCopies copies,
                     std::uint32_t asked = 0);
  // Copies the newest lock of `key` back as it asks and frees its block; false when none is open.
  bool close(process::Process &process, Key key);

private:
  struct Open {
    std::uint8_t *host;
    std::uint32_t address;
    std::uint32_t bytes;
    bool copy_out;
  };

  std::optional<std::uint32_t> heap_;
  std::map<Key, std::vector<Open>> open_;
};

} // namespace win32guest::d3d9
