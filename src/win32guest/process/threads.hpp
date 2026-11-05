#pragma once

#include "win32guest/kernel/sync_objects.hpp"
#include "win32guest/process/guest_thread.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <thread>
#include <vector>

namespace win32guest::process {

class Process;

// The process's guest threads, the main thread first. Each later thread runs on its own host
// thread, under the guest lock like every other: thread attach, its start routine, thread detach,
// then its object is signaled with the exit code. Every member is used under the guest lock, except
// join().
class Threads {
public:
  static constexpr std::uint32_t kMainThreadId = 0x1004;

  explicit Threads(Process &process);
  ~Threads();
  Threads(const Threads &) = delete;
  Threads &operator=(const Threads &) = delete;
  Threads(Threads &&) = delete;
  Threads &operator=(Threads &&) = delete;

  [[nodiscard]] GuestThread &main() {
    return *main_;
  }
  // The running thread `id` names; throws std::logic_error for any other id.
  [[nodiscard]] GuestThread &running(std::uint32_t id);
  // The object of thread `id`, running or exited; null for an unknown id.
  [[nodiscard]] std::shared_ptr<kernel::Thread> object(std::uint32_t id) const;

  struct Start {
    std::uint32_t routine;
    std::uint32_t parameter;
    std::uint32_t stack_bytes;
    bool suspended;
  };
  // CreateThread: the new thread's object; it starts at once unless `suspended`.
  std::shared_ptr<kernel::Thread> create(const Start &start);
  // What a thread does between its attach and detach; returns its exit code.
  using Routine = std::function<std::uint32_t(GuestThread &)>;
  // A thread the thread pool owns, running host code that calls into the guest.
  std::shared_ptr<kernel::Thread> create_worker(Routine routine);

  // The TEBs of the running threads.
  [[nodiscard]] std::vector<std::uint32_t> tebs() const;
  // Threads that have not exited, the main thread included.
  [[nodiscard]] std::size_t live() const {
    return live_;
  }
  // Holds `thread` while SuspendThread has it suspended, the guest lock released.
  void wait_runnable(const GuestThread &thread);
  // Waits for every host thread to end; the caller must not hold the guest lock.
  void join();

private:
  struct Record {
    std::unique_ptr<GuestThread> thread;
    std::shared_ptr<kernel::Thread> object;
    std::jthread host;
  };

  std::shared_ptr<kernel::Thread> launch(Routine routine, std::uint32_t stack_bytes, bool suspended);
  void body(Record &record, const Routine &routine);

  Process &process_;
  std::map<std::uint32_t, Record> records_;
  GuestThread *main_ = nullptr;
  std::uint32_t next_id_ = kMainThreadId;
  std::size_t live_ = 0;
};

} // namespace win32guest::process
