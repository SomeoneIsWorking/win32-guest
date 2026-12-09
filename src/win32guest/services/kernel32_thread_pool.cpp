#include "win32guest/services/kernel32_thread_pool.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/sync_objects.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/time/calendar.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

namespace win32guest::services {
namespace {

using Clock = std::chrono::steady_clock;
using process::GuestThread;
using process::Process;

constexpr std::uint32_t kInfinite = 0xffffffff;
constexpr std::uint32_t kWaitObject0 = 0;
constexpr std::uint32_t kWaitTimeout = 0x102;
constexpr std::uint32_t kExecuteOnlyOnce = 0x8; // WT_EXECUTEONLYONCE
constexpr std::uint32_t kInvalidHandleValue = 0xffffffff;
constexpr std::int64_t kFileTimeUnitsPerMillisecond = 10'000;

void signal(Process &process, kernel::Event &event) {
  process.dispatcher().change(event, [&](const kernel::Held &held) {
    event.set(held);
  });
}

// Waits on the worker's own thread; workers read and write their state under the guest lock.
class RegisteredWait final : public kernel::KernelObject {
public:
  struct Callback {
    std::uint32_t address;
    std::uint32_t context;
    std::uint32_t milliseconds;
    bool once;
  };

  RegisteredWait(std::shared_ptr<kernel::Waitable> target, Callback callback)
      : target_(std::move(target)), callback_(callback) {}

  void start(Process &process, std::shared_ptr<RegisteredWait> self) {
    worker_ = process.threads().create_worker([this, self = std::move(self), &process](GuestThread &thread) {
      run(process, thread);
      return 0U;
    });
  }
  void cancel(Process &process) {
    signal(process, cancelled_);
  }
  // Blocks until a running callback has returned, unless the caller is that callback.
  void finish(Process &process, std::uint32_t caller) {
    if (caller == worker_->id()) {
      return;
    }
    const std::array<kernel::Waitable *, 1> objects{worker_.get()};
    process.wait({.objects = objects, .all = false, .timeout = std::nullopt, .thread = caller});
  }

private:
  void run(Process &process, GuestThread &thread) {
    const std::array<kernel::Waitable *, 2> objects{&cancelled_, target_.get()};
    const std::optional<std::chrono::milliseconds> timeout =
        callback_.milliseconds == kInfinite ? std::nullopt
                                            : std::optional(std::chrono::milliseconds(callback_.milliseconds));
    while (!process.exit_requested()) {
      const auto index = process.wait({.objects = objects, .all = false, .timeout = timeout, .thread = thread.id()});
      if (process.exit_requested() || index == 0U) {
        return;
      }
      const std::array args{callback_.context, index ? 0U : 1U}; // context, TimerOrWaitFired
      thread.call(callback_.address, args);
      if (callback_.once) {
        return;
      }
    }
  }

  std::shared_ptr<kernel::Waitable> target_;
  Callback callback_;
  kernel::Event cancelled_{true, false};
  std::shared_ptr<kernel::Thread> worker_;
};

// A thread pool timer or wait on its worker. A PTP_TIMER or PTP_WAIT is a handle the guest treats
// as opaque.
class PoolItem : public kernel::KernelObject {
public:
  struct Callback {
    std::uint32_t address;
    std::uint32_t context;
  };

  explicit PoolItem(Callback callback) : callback_(callback) {}

  void start(Process &process, std::shared_ptr<PoolItem> self, std::uint32_t handle) {
    handle_ = handle;
    worker_ = process.threads().create_worker([this, self = std::move(self), &process](GuestThread &thread) {
      while (!closed_ && !process.exit_requested()) {
        step(process, thread);
      }
      return 0U;
    });
  }
  void close(Process &process) {
    closed_ = true;
    disarm(process);
  }
  virtual void disarm(Process &process) = 0;
  // Blocks until a running callback has returned, unless the caller is that callback.
  void finish(Process &process, std::uint32_t caller) {
    if (caller == worker_->id()) {
      return;
    }
    const std::array<kernel::Waitable *, 1> objects{&idle_};
    process.wait({.objects = objects, .all = false, .timeout = std::nullopt, .thread = caller});
  }

protected:
  // One wait for the next thing to do, and doing it.
  virtual void step(Process &process, GuestThread &thread) = 0;

  [[nodiscard]] bool ending(const Process &process) const {
    return closed_ || process.exit_requested();
  }
  void changed(Process &process) {
    signal(process, changed_);
  }
  [[nodiscard]] kernel::Event &change_event() {
    return changed_;
  }
  // The callback's leading arguments are the instance, the context and the item.
  template <std::size_t Extra>
  void invoke(Process &process, GuestThread &thread, std::array<std::uint32_t, Extra> extra) {
    process.dispatcher().change(idle_, [&](const kernel::Held &held) {
      idle_.reset(held);
    });
    std::array<std::uint32_t, 3 + Extra> args{thread.id(), callback_.context, handle_};
    std::ranges::copy(extra, args.begin() + 3);
    thread.call(callback_.address, args);
    signal(process, idle_);
  }

private:
  Callback callback_;
  std::uint32_t handle_ = 0;
  bool closed_ = false;
  kernel::Event changed_{false, false};
  kernel::Event idle_{true, true};
  std::shared_ptr<kernel::Thread> worker_;
};

std::optional<std::chrono::milliseconds> until(const std::optional<Clock::time_point> &due) {
  if (!due) {
    return std::nullopt;
  }
  return std::max(std::chrono::milliseconds(0), std::chrono::ceil<std::chrono::milliseconds>(*due - Clock::now()));
}

class PoolTimer final : public PoolItem {
public:
  using PoolItem::PoolItem;

  void set(Process &process, std::optional<Clock::time_point> due, std::chrono::milliseconds period) {
    due_ = due;
    period_ = period;
    changed(process);
  }
  void disarm(Process &process) override {
    set(process, std::nullopt, {});
  }

private:
  void step(Process &process, GuestThread &thread) override {
    const std::array<kernel::Waitable *, 1> objects{&change_event()};
    const auto index = process.wait({.objects = objects, .all = false, .timeout = until(due_), .thread = thread.id()});
    if (!index && !ending(process) && due_ && Clock::now() >= *due_) {
      due_ = period_.count() != 0 ? std::optional(Clock::now() + period_) : std::nullopt;
      invoke<0>(process, thread, {});
    }
  }

  std::optional<Clock::time_point> due_;
  std::chrono::milliseconds period_{0};
};

// One-shot: each SetThreadpoolWait arms one callback.
class PoolWait final : public PoolItem {
public:
  using PoolItem::PoolItem;

  void set(Process &process, std::shared_ptr<kernel::Waitable> target, std::optional<Clock::time_point> due) {
    target_ = std::move(target);
    due_ = due;
    changed(process);
  }
  void disarm(Process &process) override {
    set(process, nullptr, std::nullopt);
  }

private:
  void step(Process &process, GuestThread &thread) override {
    const std::shared_ptr<kernel::Waitable> target = target_;
    const std::array<kernel::Waitable *, 2> objects{&change_event(), target.get()};
    const std::span<kernel::Waitable *const> armed(objects.data(), target != nullptr ? 2 : 1);
    const auto timeout = target != nullptr ? until(due_) : std::nullopt;
    const auto index = process.wait({.objects = armed, .all = false, .timeout = timeout, .thread = thread.id()});
    if (ending(process) || target == nullptr || index == 0U) {
      return;
    }
    target_ = nullptr;
    invoke<1>(process, thread, {index ? kWaitObject0 : kWaitTimeout});
  }

  std::shared_ptr<kernel::Waitable> target_;
  std::optional<Clock::time_point> due_;
};

// (out handle, object, callback, context, milliseconds, flags)
void register_wait_for_single_object(abi::GuestCall &call, Process &process) {
  auto target = process.handles().get<kernel::Waitable>(call.arg(1));
  if (target == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  auto wait = std::make_shared<RegisteredWait>(std::move(target),
                                               RegisteredWait::Callback{.address = call.arg(2),
                                                                        .context = call.arg(3),
                                                                        .milliseconds = call.arg(4),
                                                                        .once = (call.arg(5) & kExecuteOnlyOnce) != 0});
  wait->start(process, wait);
  store32(call.memory(), call.arg(0), process.handles().insert(wait));
  call.ret(1);
}

// The wait a handle names, cancelled and closed; null with the error set for any other handle.
std::shared_ptr<RegisteredWait> end_wait(abi::GuestCall &call, Process &process) {
  const std::uint32_t handle = call.arg(0);
  auto wait = process.handles().get<RegisteredWait>(handle);
  if (wait == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    return nullptr;
  }
  wait->cancel(process);
  process.handles().close(handle);
  return wait;
}

// (wait)
void unregister_wait(abi::GuestCall &call, Process &process) {
  call.ret(end_wait(call, process) != nullptr ? 1 : 0);
}

// (wait, completion): INVALID_HANDLE_VALUE waits for a running callback, null does not.
void unregister_wait_ex(abi::GuestCall &call, Process &process) {
  const std::uint32_t completion = call.arg(1);
  if (completion != 0 && completion != kInvalidHandleValue) {
    throw std::runtime_error("UnregisterWaitEx with a completion event is not implemented");
  }
  const auto wait = end_wait(call, process);
  if (wait != nullptr && completion == kInvalidHandleValue) {
    wait->finish(process, call.thread_id());
  }
  call.ret(wait != nullptr ? 1 : 0);
}

template <class Item> void create_item(abi::GuestCall &call, Process &process) {
  if (call.arg(2) != 0) {
    throw std::runtime_error("a thread pool callback environment is not implemented");
  }
  auto item = std::make_shared<Item>(PoolItem::Callback{.address = call.arg(0), .context = call.arg(1)});
  const std::uint32_t handle = process.handles().insert(item);
  item->start(process, item, handle);
  call.ret(handle);
}

template <class Item> std::shared_ptr<Item> item_of(abi::GuestCall &call, Process &process) {
  auto item = process.handles().get<Item>(call.arg(0));
  if (item == nullptr) {
    throw std::runtime_error(std::format("{:#x} is not a thread pool object", call.arg(0)));
  }
  return item;
}

// A FILETIME due time: negative is relative, the rest absolute.
Clock::time_point due_time(std::int64_t file_time) {
  std::int64_t units = -file_time;
  if (file_time >= 0) {
    const auto since_unix = std::chrono::system_clock::now().time_since_epoch();
    units = file_time - static_cast<std::int64_t>(time::file_time_from_unix(since_unix));
  }
  return Clock::now() + std::chrono::milliseconds(std::max<std::int64_t>(units, 0) / kFileTimeUnitsPerMillisecond);
}

// The due time in a guest FILETIME; empty for a null address.
std::optional<Clock::time_point> load_due(const memory::AddressSpace &memory, std::uint32_t address) {
  if (address == 0) {
    return std::nullopt;
  }
  const std::uint64_t low = load32(memory, address);
  const std::uint64_t high = load32(memory, address + 4);
  return due_time(static_cast<std::int64_t>((high << 32) | low));
}

// (timer, due FILETIME or null, period, window)
void set_threadpool_timer(abi::GuestCall &call, Process &process) {
  const auto due = load_due(call.memory(), call.arg(1));
  item_of<PoolTimer>(call, process)->set(process, due, std::chrono::milliseconds(call.arg(2)));
  call.ret(0);
}

// (wait, object or null, timeout FILETIME or null)
void set_threadpool_wait(abi::GuestCall &call, Process &process) {
  const auto wait = item_of<PoolWait>(call, process);
  std::shared_ptr<kernel::Waitable> target;
  if (call.arg(1) != 0) {
    target = process.handles().get<kernel::Waitable>(call.arg(1));
    if (target == nullptr) {
      throw std::runtime_error(std::format("SetThreadpoolWait of {:#x}, which is not waitable", call.arg(1)));
    }
  }
  wait->set(process, std::move(target), load_due(call.memory(), call.arg(2)));
  call.ret(0);
}

// (item, cancel pending)
template <class Item> void wait_for_callbacks(abi::GuestCall &call, Process &process) {
  const auto item = item_of<Item>(call, process);
  if (call.arg(1) != 0) {
    item->disarm(process);
  }
  item->finish(process, call.thread_id());
  call.ret(0);
}

// (item)
template <class Item> void close_item(abi::GuestCall &call, Process &process) {
  item_of<Item>(call, process)->close(process);
  process.handles().close(call.arg(0));
  call.ret(0);
}

// (instance, module): modules stay mapped until the process ends.
void free_library_when_callback_returns(abi::GuestCall &call, Process & /*process*/) {
  call.ret(0);
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "RegisterWaitForSingleObject"}, register_wait_for_single_object, 6},
    imports::Service{{"kernel32.dll", "UnregisterWait"}, unregister_wait, 1},
    imports::Service{{"kernel32.dll", "UnregisterWaitEx"}, unregister_wait_ex, 2},
    imports::Service{{"kernel32.dll", "CreateThreadpoolTimer"}, create_item<PoolTimer>, 3},
    imports::Service{{"kernel32.dll", "SetThreadpoolTimer"}, set_threadpool_timer, 4},
    imports::Service{{"kernel32.dll", "WaitForThreadpoolTimerCallbacks"}, wait_for_callbacks<PoolTimer>, 2},
    imports::Service{{"kernel32.dll", "CloseThreadpoolTimer"}, close_item<PoolTimer>, 1},
    imports::Service{{"kernel32.dll", "CreateThreadpoolWait"}, create_item<PoolWait>, 3},
    imports::Service{{"kernel32.dll", "SetThreadpoolWait"}, set_threadpool_wait, 3},
    imports::Service{{"kernel32.dll", "WaitForThreadpoolWaitCallbacks"}, wait_for_callbacks<PoolWait>, 2},
    imports::Service{{"kernel32.dll", "CloseThreadpoolWait"}, close_item<PoolWait>, 1},
    imports::Service{{"kernel32.dll", "FreeLibraryWhenCallbackReturns"}, free_library_when_callback_returns, 2},
};

} // namespace

std::span<const imports::Service> kernel32_thread_pool() {
  return kServices;
}

} // namespace win32guest::services
