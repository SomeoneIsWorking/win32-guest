#include "win32guest/files/host_file.hpp"

#include "win32guest/time/calendar.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>

namespace win32guest::files {
namespace {

int open_flags(HostFile::Access access, HostFile::Disposition disposition) {
  int flags = O_CLOEXEC;
  if (access.read && access.write) {
    flags |= O_RDWR;
  } else if (access.write) {
    flags |= O_WRONLY;
  } else {
    flags |= O_RDONLY;
  }
  switch (disposition) {
  case HostFile::Disposition::CreateNew:
    return flags | O_CREAT | O_EXCL;
  case HostFile::Disposition::CreateAlways:
    return flags | O_CREAT | O_TRUNC;
  case HostFile::Disposition::OpenAlways:
    return flags | O_CREAT;
  case HostFile::Disposition::TruncateExisting:
    return flags | O_TRUNC;
  case HostFile::Disposition::OpenExisting:
    return flags;
  }
  return flags;
}

std::uint64_t file_time(const timespec &time) {
  return time::file_time_from_unix(std::chrono::seconds(time.tv_sec) + std::chrono::nanoseconds(time.tv_nsec));
}

void fill(const struct stat &host, HostFile::Stat &out) {
  out.size = static_cast<std::uint64_t>(host.st_size);
  out.directory = S_ISDIR(host.st_mode);
  out.writable = (host.st_mode & S_IWUSR) != 0;
  out.access_file_time = file_time(host.st_atim);
  out.write_file_time = file_time(host.st_mtim);
}

constexpr mode_t kCreateMode = 0644;

} // namespace

HostFile::Opened HostFile::open(const Request &request) {
  struct stat before{};
  const bool existed = ::stat(request.host.c_str(), &before) == 0;
  if (existed && S_ISDIR(before.st_mode) && (!request.directory || request.access.write)) {
    return {nullptr, EISDIR, true};
  }
  const int descriptor = ::open(request.host.c_str(), open_flags(request.access, request.disposition), kCreateMode);
  if (descriptor < 0) {
    return {nullptr, errno, existed};
  }
  return {std::make_shared<HostFile>(descriptor, request.guest, request.access), 0, existed};
}

int HostFile::stat(const std::filesystem::path &path, Stat &out) {
  struct stat host{};
  if (::stat(path.c_str(), &host) != 0) {
    return errno;
  }
  fill(host, out);
  return 0;
}

HostFile::~HostFile() {
  ::close(descriptor_);
}

int HostFile::duplicate(int &out) const {
  out = fcntl(descriptor_, F_DUPFD_CLOEXEC, 0);
  return out < 0 ? errno : 0;
}

int HostFile::read(std::span<std::uint8_t> bytes, std::size_t &done) const {
  done = 0;
  while (done < bytes.size()) {
    const ssize_t count = ::read(descriptor_, bytes.data() + done, bytes.size() - done);
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count < 0) {
      return errno;
    }
    if (count == 0) {
      return 0;
    }
    done += static_cast<std::size_t>(count);
  }
  return 0;
}

bool HostFile::take_part(std::size_t size, Part &part) const {
  struct stat host{};
  const off_t position = ::lseek(descriptor_, 0, SEEK_CUR);
  if (position < 0 || ::fstat(descriptor_, &host) != 0 || !S_ISREG(host.st_mode)) {
    return false;
  }
  const std::uint64_t left = host.st_size > position ? static_cast<std::uint64_t>(host.st_size - position) : 0;
  part = {static_cast<std::uint64_t>(position), static_cast<std::size_t>(std::min<std::uint64_t>(size, left))};
  return ::lseek(descriptor_, static_cast<off_t>(part.size), SEEK_CUR) >= 0;
}

int HostFile::read_at(std::uint64_t offset, std::span<std::uint8_t> bytes, std::size_t &done) const {
  done = 0;
  while (done < bytes.size()) {
    const ssize_t count =
        ::pread(descriptor_, bytes.data() + done, bytes.size() - done, static_cast<off_t>(offset + done));
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count < 0) {
      return errno;
    }
    if (count == 0) {
      return 0;
    }
    done += static_cast<std::size_t>(count);
  }
  return 0;
}

int HostFile::write(std::span<const std::uint8_t> bytes, std::size_t &done) const {
  done = 0;
  while (done < bytes.size()) {
    const ssize_t count = ::write(descriptor_, bytes.data() + done, bytes.size() - done);
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count < 0) {
      return errno;
    }
    done += static_cast<std::size_t>(count);
  }
  return 0;
}

int HostFile::seek(std::int64_t distance, Origin origin, std::uint64_t &position) const {
  const int whence = origin == Origin::Begin ? SEEK_SET : (origin == Origin::Current ? SEEK_CUR : SEEK_END);
  const off_t landed = ::lseek(descriptor_, static_cast<off_t>(distance), whence);
  if (landed < 0) {
    return errno;
  }
  position = static_cast<std::uint64_t>(landed);
  return 0;
}

int HostFile::grow(std::uint64_t size) const {
  return ::ftruncate(descriptor_, static_cast<off_t>(size)) != 0 ? errno : 0;
}

int HostFile::truncate_here() const {
  const off_t here = ::lseek(descriptor_, 0, SEEK_CUR);
  if (here < 0 || ::ftruncate(descriptor_, here) != 0) {
    return errno;
  }
  return 0;
}

int HostFile::sync() const {
  return ::fsync(descriptor_) == 0 ? 0 : errno;
}

int HostFile::status(Stat &out) const {
  struct stat host{};
  if (::fstat(descriptor_, &host) != 0) {
    return errno;
  }
  fill(host, out);
  return 0;
}

} // namespace win32guest::files
