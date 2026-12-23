#pragma once

#include "win32guest/kernel/kernel_object.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace win32guest::files {

// An open host file behind a guest file handle: its descriptor, with its own position, closed with
// the object. Each call returns 0 or the host errno.
class HostFile final : public kernel::KernelObject {
public:
  // CreateFile's dwCreationDisposition.
  enum class Disposition : std::uint8_t { CreateNew, CreateAlways, OpenExisting, OpenAlways, TruncateExisting };
  struct Access {
    bool read;
    bool write;
  };
  struct Opened {
    std::shared_ptr<HostFile> file; // null on failure
    int error = 0;
    bool existed = false;
  };
  enum class Origin : std::uint8_t { Begin, Current, End };
  struct Stat {
    std::uint64_t size;
    bool directory;
    bool writable;
    std::uint64_t access_file_time;
    std::uint64_t write_file_time;
  };

  struct Request {
    std::filesystem::path host;
    std::string guest;
    Access access;
    Disposition disposition;
    // Opens a directory itself (FILE_FLAG_BACKUP_SEMANTICS), for its times and attributes.
    bool directory;
  };
  static Opened open(const Request &request);
  // The status of a host path that need not be open.
  static int stat(const std::filesystem::path &path, Stat &out);

  HostFile(int descriptor, std::string guest_path, Access access)
      : descriptor_(descriptor), guest_path_(std::move(guest_path)), access_(access) {}
  ~HostFile() override;

  int read(std::span<std::uint8_t> bytes, std::size_t &done) const;
  // The next `size` bytes, or those up to the file's end, set aside for one reader: the position moves past them, so
  // that they can be read with read_at while others use the file. False for what has no size to divide (a device).
  struct Part {
    std::uint64_t offset;
    std::size_t size;
  };
  [[nodiscard]] bool take_part(std::size_t size, Part &part) const;
  // Reads at `offset`, leaving the position alone.
  int read_at(std::uint64_t offset, std::span<std::uint8_t> bytes, std::size_t &done) const;
  int write(std::span<const std::uint8_t> bytes, std::size_t &done) const;
  // Moves the position; `position` is where it lands.
  int seek(std::int64_t distance, Origin origin, std::uint64_t &position) const;
  // SetEndOfFile: the file ends at the current position.
  [[nodiscard]] int truncate_here() const;
  // Extends the file to `size` bytes, as a file mapping larger than the file does.
  [[nodiscard]] int grow(std::uint64_t size) const;
  [[nodiscard]] int sync() const;
  int status(Stat &out) const;
  [[nodiscard]] const std::string &guest_path() const {
    return guest_path_;
  }
  [[nodiscard]] Access access() const {
    return access_;
  }
  // A second descriptor of the same open file, for a file mapping that outlives the handle.
  int duplicate(int &out) const;

private:
  int descriptor_;
  std::string guest_path_;
  Access access_;
};

} // namespace win32guest::files
