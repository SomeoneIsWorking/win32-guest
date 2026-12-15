#include "win32guest/services/kernel32_sync_objects.hpp"

#include "win32guest/abi/win32_errors.hpp"
#include "win32guest/kernel/sync_objects.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"
#include "win32guest/services/named_objects.hpp"

#include <lucent/log.h>

#include <array>
#include <chrono>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kCreateEventManualReset = 0x1;
constexpr std::uint32_t kCreateEventInitialSet = 0x2;
constexpr std::uint32_t kCreateMutexInitialOwner = 0x1;
constexpr std::uint32_t kInfinite = 0xffffffff;
constexpr std::uint32_t kWaitObject0 = 0;
constexpr std::uint32_t kWaitTimeout = 0x102;
constexpr std::uint32_t kWaitFailed = 0xffffffff;
constexpr std::uint32_t kMaximumWaitObjects = 64;

// LUCENT_DEBUG=sync: each infinite wait, the objects it names and when it ends, so a thread that
// never wakes shows what it waits for.
constexpr std::string_view kSyncChannel = "sync";

std::string describe(std::uint32_t handle, const kernel::Waitable &object) {
  if (const auto *const thread = dynamic_cast<const kernel::Thread *>(&object)) {
    return std::format("{:#x} (thread {:#x})", handle, thread->id());
  }
  const char *kind = dynamic_cast<const kernel::Event *>(&object)       ? "event"
                     : dynamic_cast<const kernel::Mutex *>(&object)     ? "mutex"
                     : dynamic_cast<const kernel::Semaphore *>(&object) ? "semaphore"
                                                                        : "object";
  return std::format("{:#x} ({})", handle, kind);
}

template <class T> void open_object(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const auto name = object_name(call, 2, wide_strings);
  if (!name) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  auto object = process.names().find(*name);
  if (object == nullptr) {
    call.set_last_error(kErrorFileNotFound);
    call.ret(0);
    return;
  }
  if (std::dynamic_pointer_cast<T>(object) == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  call.ret(process.handles().insert(std::move(object)));
}

void create_event(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const bool manual = call.arg(1) != 0;
  const bool initial = call.arg(2) != 0;
  create_object<kernel::Event>(call, process, object_name(call, 3, wide_strings), [&] {
    return std::make_shared<kernel::Event>(manual, initial);
  });
}

void create_event_a(abi::GuestCall &call, process::Process &process) {
  create_event(call, process, false);
}

void create_event_w(abi::GuestCall &call, process::Process &process) {
  create_event(call, process, true);
}

void create_event_ex(abi::GuestCall &call, process::Process &process, bool wide_strings) {
  const std::uint32_t flags = call.arg(2);
  create_object<kernel::Event>(call, process, object_name(call, 1, wide_strings), [&] {
    return std::make_shared<kernel::Event>((flags & kCreateEventManualReset) != 0,
                                           (flags & kCreateEventInitialSet) != 0);
  });
}

void create_event_ex_a(abi::GuestCall &call, process::Process &process) {
  create_event_ex(call, process, false);
}

void create_event_ex_w(abi::GuestCall &call, process::Process &process) {
  create_event_ex(call, process, true);
}

void open_event_a(abi::GuestCall &call, process::Process &process) {
  open_object<kernel::Event>(call, process, false);
}

void open_event_w(abi::GuestCall &call, process::Process &process) {
  open_object<kernel::Event>(call, process, true);
}

// SetEvent and ResetEvent.
void change_event(abi::GuestCall &call, process::Process &process, bool signal) {
  const auto event = process.handles().get<kernel::Event>(call.arg(0));
  if (event == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  process.dispatcher().change(*event, [&](const kernel::Held &held) {
    if (signal) {
      event->set(held);
    } else {
      event->reset(held);
    }
  });
  call.ret(1);
}

void set_event(abi::GuestCall &call, process::Process &process) {
  change_event(call, process, true);
}

void reset_event(abi::GuestCall &call, process::Process &process) {
  change_event(call, process, false);
}

void create_mutex(abi::GuestCall &call,
                  process::Process &process,
                  const std::optional<std::u16string> &name,
                  bool owned) {
  const std::uint32_t thread = call.thread_id();
  create_object<kernel::Mutex>(call, process, name, [&] {
    return std::make_shared<kernel::Mutex>(owned ? std::optional(thread) : std::nullopt);
  });
}

void create_mutex_a(abi::GuestCall &call, process::Process &process) {
  create_mutex(call, process, object_name(call, 2, false), call.arg(1) != 0);
}

void create_mutex_w(abi::GuestCall &call, process::Process &process) {
  create_mutex(call, process, object_name(call, 2, true), call.arg(1) != 0);
}

void create_mutex_ex_w(abi::GuestCall &call, process::Process &process) {
  create_mutex(call, process, object_name(call, 1, true), (call.arg(2) & kCreateMutexInitialOwner) != 0);
}

void open_mutex_w(abi::GuestCall &call, process::Process &process) {
  open_object<kernel::Mutex>(call, process, true);
}

void release_mutex(abi::GuestCall &call, process::Process &process) {
  const auto mutex = process.handles().get<kernel::Mutex>(call.arg(0));
  if (mutex == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const std::uint32_t thread = call.thread_id();
  if (!process.dispatcher().change(*mutex, [&](const kernel::Held &held) {
        return mutex->release(held, thread);
      })) {
    call.set_last_error(kErrorNotOwner);
    call.ret(0);
    return;
  }
  call.ret(1);
}

void create_semaphore(abi::GuestCall &call, process::Process &process, const std::optional<std::u16string> &name) {
  const auto initial = static_cast<std::int32_t>(call.arg(1));
  const auto maximum = static_cast<std::int32_t>(call.arg(2));
  if (maximum <= 0 || initial < 0 || initial > maximum) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(0);
    return;
  }
  create_object<kernel::Semaphore>(call, process, name, [&] {
    return std::make_shared<kernel::Semaphore>(kernel::Semaphore::Counts{initial, maximum});
  });
}

void create_semaphore_a(abi::GuestCall &call, process::Process &process) {
  create_semaphore(call, process, object_name(call, 3, false));
}

void create_semaphore_w(abi::GuestCall &call, process::Process &process) {
  create_semaphore(call, process, object_name(call, 3, true));
}

void create_semaphore_ex_w(abi::GuestCall &call, process::Process &process) {
  create_semaphore(call, process, object_name(call, 3, true));
}

void release_semaphore(abi::GuestCall &call, process::Process &process) {
  const auto semaphore = process.handles().get<kernel::Semaphore>(call.arg(0));
  if (semaphore == nullptr) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(0);
    return;
  }
  const auto count = static_cast<std::int32_t>(call.arg(1));
  const auto previous = process.dispatcher().change(*semaphore, [&](const kernel::Held &held) {
    return semaphore->release(held, count);
  });
  if (!previous) {
    call.set_last_error(kErrorTooManyPosts);
    call.ret(0);
    return;
  }
  if (call.arg(2) != 0) {
    store32(call.memory(), call.arg(2), static_cast<std::uint32_t>(*previous));
  }
  call.ret(1);
}

// No APC is ever queued to a guest thread, so an alertable wait is an ordinary one.
void wait_for(abi::GuestCall &call,
              process::Process &process,
              std::span<const std::uint32_t> handles,
              bool all,
              std::uint32_t milliseconds) {
  std::vector<std::shared_ptr<kernel::Waitable>> held;
  std::vector<kernel::Waitable *> objects;
  for (const std::uint32_t handle : handles) {
    auto object = process.handles().object(handle);
    if (object == nullptr) {
      call.set_last_error(kErrorInvalidHandle);
      call.ret(kWaitFailed);
      return;
    }
    auto waitable = std::dynamic_pointer_cast<kernel::Waitable>(object);
    if (waitable == nullptr) {
      throw std::runtime_error(std::format("waiting on handle {:#x}, which is not a waitable object", handle));
    }
    objects.push_back(waitable.get());
    held.push_back(std::move(waitable));
  }
  const bool traced = milliseconds == kInfinite && lucent::channel_on(kSyncChannel);
  if (traced) {
    std::string named;
    for (std::size_t i = 0; i < objects.size(); ++i) {
      named += std::format("{}{}", i == 0 ? "" : ", ", describe(handles[i], *objects[i]));
    }
    lucent::debug(kSyncChannel,
                  "thread {:#x} waits for {} of {} from {:#010x}",
                  call.thread_id(),
                  all ? "all" : "one",
                  named,
                  call.return_address());
  }
  const auto index = process.wait({
      .objects = objects,
      .all = all,
      .timeout = milliseconds == kInfinite ? std::nullopt : std::optional(std::chrono::milliseconds(milliseconds)),
      .thread = call.thread_id(),
  });
  if (traced) {
    lucent::debug(kSyncChannel, "thread {:#x} woke from {:#010x}", call.thread_id(), call.return_address());
  }
  call.ret(index ? kWaitObject0 + static_cast<std::uint32_t>(*index) : kWaitTimeout);
}

void wait_for_single_object(abi::GuestCall &call, process::Process &process) {
  const std::array handles{call.arg(0)};
  wait_for(call, process, handles, false, call.arg(1));
}

// Sets the event, releases the mutex or counts up the semaphore of argument 0; false for anything else or a mutex
// the thread does not own.
bool signal_object(abi::GuestCall &call, process::Process &process) {
  const auto object = process.handles().object(call.arg(0));
  const std::uint32_t thread = call.thread_id();
  return process.dispatcher().change([&](const kernel::Held &held) {
    if (auto *const event = dynamic_cast<kernel::Event *>(object.get())) {
      event->set(held);
      return true;
    }
    if (auto *const mutex = dynamic_cast<kernel::Mutex *>(object.get())) {
      return mutex->release(held, thread);
    }
    if (auto *const semaphore = dynamic_cast<kernel::Semaphore *>(object.get())) {
      return semaphore->release(held, 1).has_value();
    }
    return false;
  });
}

// (object to signal, object to wait on, milliseconds, alertable)
void signal_object_and_wait(abi::GuestCall &call, process::Process &process) {
  if (!signal_object(call, process)) {
    call.set_last_error(kErrorInvalidHandle);
    call.ret(kWaitFailed);
    return;
  }
  const std::array handles{call.arg(1)};
  wait_for(call, process, handles, false, call.arg(2));
}

void wait_for_multiple(abi::GuestCall &call, process::Process &process) {
  const std::uint32_t count = call.arg(0);
  if (count == 0 || count > kMaximumWaitObjects) {
    call.set_last_error(kErrorInvalidParameter);
    call.ret(kWaitFailed);
    return;
  }
  std::vector<std::uint32_t> handles;
  handles.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    handles.push_back(load32(call.memory(), call.arg(1) + i * 4));
  }
  wait_for(call, process, handles, call.arg(2) != 0, call.arg(3));
}

// A WSAEVENT is a manual-reset event handle; the other WSA*Event calls are the kernel32 ones.
void wsa_create_event(abi::GuestCall &call, process::Process &process) {
  call.ret(process.handles().insert(std::make_shared<kernel::Event>(true, false)));
}

constexpr std::array kServices{
    imports::Service{{"kernel32.dll", "CreateEventA"}, create_event_a, 4},
    imports::Service{{"kernel32.dll", "CreateEventW"}, create_event_w, 4},
    imports::Service{{"kernel32.dll", "CreateEventExA"}, create_event_ex_a, 4},
    imports::Service{{"kernel32.dll", "CreateEventExW"}, create_event_ex_w, 4},
    imports::Service{{"kernel32.dll", "OpenEventA"}, open_event_a, 3},
    imports::Service{{"kernel32.dll", "OpenEventW"}, open_event_w, 3},
    imports::Service{{"kernel32.dll", "SetEvent"}, set_event, 1},
    imports::Service{{"kernel32.dll", "ResetEvent"}, reset_event, 1},
    imports::Service{{"kernel32.dll", "CreateMutexA"}, create_mutex_a, 3},
    imports::Service{{"kernel32.dll", "CreateMutexW"}, create_mutex_w, 3},
    imports::Service{{"kernel32.dll", "CreateMutexExW"}, create_mutex_ex_w, 4},
    imports::Service{{"kernel32.dll", "OpenMutexW"}, open_mutex_w, 3},
    imports::Service{{"kernel32.dll", "ReleaseMutex"}, release_mutex, 1},
    imports::Service{{"kernel32.dll", "CreateSemaphoreA"}, create_semaphore_a, 4},
    imports::Service{{"kernel32.dll", "CreateSemaphoreW"}, create_semaphore_w, 4},
    imports::Service{{"kernel32.dll", "CreateSemaphoreExW"}, create_semaphore_ex_w, 6},
    imports::Service{{"kernel32.dll", "ReleaseSemaphore"}, release_semaphore, 3},
    imports::Service{{"kernel32.dll", "SignalObjectAndWait"}, signal_object_and_wait, 4},
    imports::Service{{"kernel32.dll", "WaitForSingleObject"}, wait_for_single_object, 2},
    imports::Service{{"kernel32.dll", "WaitForSingleObjectEx"}, wait_for_single_object, 3},
    imports::Service{{"kernel32.dll", "WaitForMultipleObjects"}, wait_for_multiple, 4},
    imports::Service{{"kernel32.dll", "WaitForMultipleObjectsEx"}, wait_for_multiple, 5},
    imports::Service{{"ws2_32.dll", "WSACreateEvent"}, wsa_create_event, 0},
    imports::Service{{"ws2_32.dll", "WSASetEvent"}, set_event, 1},
    imports::Service{{"ws2_32.dll", "WSAResetEvent"}, reset_event, 1},
    imports::Service{{"ws2_32.dll", "WSAWaitForMultipleEvents"}, wait_for_multiple, 5},
};

} // namespace

std::span<const imports::Service> kernel32_sync_objects() {
  return kServices;
}

} // namespace win32guest::services
