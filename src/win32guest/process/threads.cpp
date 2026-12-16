#include "win32guest/process/threads.hpp"

#include "win32guest/process/process.hpp"

#if defined(__linux__)
#include <pthread.h>
#endif

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace win32guest::process {
namespace {

constexpr std::uint32_t kThreadIdStride = 4;
constexpr std::uint32_t kDllThreadAttach = 2;
constexpr std::uint32_t kDllThreadDetach = 3;

// Names the calling host thread after its guest thread id, as `perf --per-thread` and debuggers
// show it: the ids follow the guest's creation order, so two runs name the same threads alike.
void name_host_thread(std::uint32_t id) {
#if defined(__linux__)
  const std::string name = std::format("guest-{:x}", id); // at most 15 characters
  static_cast<void>(pthread_setname_np(pthread_self(), name.c_str()));
#else
  static_cast<void>(id);
#endif
}

} // namespace

Threads::Threads(Process &process) : process_(process) {
  Record &record = records_[next_id_];
  record.thread = std::make_unique<GuestThread>(
      process_, GuestThread::Shape{.id = next_id_, .stack_bytes = GuestThread::kDefaultStackBytes});
  record.object = std::make_shared<kernel::Thread>(next_id_, false);
  main_ = record.thread.get();
  next_id_ += kThreadIdStride;
  live_ = 1;
}

Threads::~Threads() = default;

GuestThread &Threads::running(std::uint32_t id) {
  const auto found = records_.find(id);
  if (found == records_.end() || found->second.thread == nullptr) {
    throw std::logic_error(std::format("thread {:#x} is not running", id));
  }
  return *found->second.thread;
}

std::shared_ptr<kernel::Thread> Threads::object(std::uint32_t id) const {
  const auto found = records_.find(id);
  return found == records_.end() ? nullptr : found->second.object;
}

std::vector<std::uint32_t> Threads::tebs() const {
  std::vector<std::uint32_t> found;
  for (const auto &[id, record] : records_) {
    if (record.thread != nullptr) {
      found.push_back(record.thread->teb());
    }
  }
  return found;
}

std::shared_ptr<kernel::Thread> Threads::create(const Start &start) {
  const auto object = launch(
      [start](GuestThread &thread) {
        const std::array args{start.parameter};
        return thread.call(start.routine, args);
      },
      start.stack_bytes,
      start.suspended);
  lucent::info("threads", "thread {:#x} created at {:#010x}", object->id(), start.routine);
  return object;
}

std::shared_ptr<kernel::Thread> Threads::create_worker(Routine routine) {
  const auto object = launch(std::move(routine), GuestThread::kDefaultStackBytes, false);
  lucent::info("threads", "thread {:#x} created as a pool worker", object->id());
  return object;
}

std::shared_ptr<kernel::Thread> Threads::launch(Routine routine, std::uint32_t stack_bytes, bool suspended) {
  if (process_.exit_requested()) {
    throw std::runtime_error("CreateThread while the process exits");
  }
  const std::uint32_t id = next_id_;
  next_id_ += kThreadIdStride;
  Record &record = records_[id];
  record.thread =
      std::make_unique<GuestThread>(process_,
                                    GuestThread::Shape{
                                        .id = id,
                                        .stack_bytes = std::max(stack_bytes, GuestThread::kDefaultStackBytes),
                                    });
  record.object = std::make_shared<kernel::Thread>(id, suspended);
  ++live_;
  record.host = std::jthread([this, &record, routine = std::move(routine)] {
    body(record, routine);
  });
  return record.object;
}

void Threads::body(Record &record, const Routine &routine) {
  const std::lock_guard running(process_.guest_lock());
  GuestThread &thread = *record.thread;
  name_host_thread(thread.id());
  TurnLog::name_thread(thread.id());
  std::uint32_t code = 0;
  try {
    wait_runnable(thread);
    if (!process_.exit_requested()) {
      process_.notify_thread(thread, kDllThreadAttach);
    }
    if (!process_.exit_requested() && !thread.exiting()) {
      code = routine(thread);
    }
    code = thread.take_exit().value_or(code);
    if (!process_.exit_requested()) {
      process_.notify_thread(thread, kDllThreadDetach);
    }
  } catch (const std::exception &failure) {
    process_.fail(std::format("thread {:#x}: {}", thread.id(), failure.what()));
  }
  // A thread the process exit ended takes the process's exit code, as on Windows.
  code = process_.exit_code().value_or(code);
  lucent::info("threads", "thread {:#x} exited with {:#x}", thread.id(), code);
  process_.dispatcher().change(*record.object, [&](const kernel::Held &held) {
    record.object->exit(held, code);
  });
  --live_;
  record.thread.reset();
  TurnLog::note_release("thread exit", 0);
}

void Threads::wait_runnable(const GuestThread &thread) {
  kernel::Thread &object = *records_.at(thread.id()).object;
  if (!object.suspended()) {
    return;
  }
  const std::array<kernel::Waitable *, 1> objects{&object.runnable()};
  static_cast<void>(process_.wait({.objects = objects, .all = false, .timeout = std::nullopt, .thread = thread.id()}));
}

void Threads::join() {
  for (;;) {
    std::vector<std::jthread> hosts;
    {
      const std::lock_guard held(process_.guest_lock());
      for (auto &[id, record] : records_) {
        if (record.host.joinable()) {
          hosts.push_back(std::move(record.host));
        }
      }
    }
    if (hosts.empty()) {
      return;
    }
    for (std::jthread &host : hosts) {
      host.join();
    }
  }
}

} // namespace win32guest::process
