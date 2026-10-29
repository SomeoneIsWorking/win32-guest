#include "win32guest/services/kernel32_sync_objects.hpp"

#include "win32guest/kernel/sync_objects.hpp"
#include "win32guest/process/process.hpp"
#include "win32guest/services/guest_buffers.hpp"

#include <array>
#include <chrono>
#include <format>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace win32guest::services {
namespace {

constexpr std::uint32_t kErrorSuccess = 0;
constexpr std::uint32_t kErrorInvalidHandle = 6;
constexpr std::uint32_t kErrorInvalidParameter = 87;
constexpr std::uint32_t kErrorAlreadyExists = 183;
constexpr std::uint32_t kErrorNotOwner = 288;
constexpr std::uint32_t kErrorTooManyPosts = 298;
constexpr std::uint32_t kErrorFileNotFound = 2;
constexpr std::uint32_t kCreateEventManualReset = 0x1;
constexpr std::uint32_t kCreateEventInitialSet = 0x2;
constexpr std::uint32_t kCreateMutexInitialOwner = 0x1;
constexpr std::uint32_t kInfinite = 0xffffffff;
constexpr std::uint32_t kWaitObject0 = 0;
constexpr std::uint32_t kWaitTimeout = 0x102;
constexpr std::uint32_t kWaitFailed = 0xffffffff;
constexpr std::uint32_t kMaximumWaitObjects = 64;

std::optional<std::u16string> object_name(abi::GuestCall &call, unsigned index, bool wide_strings) {
  if (call.arg(index) == 0) {
    return std::nullopt;
  }
  if (wide_strings) {
    return call.wide_string_arg(index);
  }
  return wide(utf8_from_ansi(call.string_arg(index)));
}

// Create*: a new object, or with a name, the live object of that name and ERROR_ALREADY_EXISTS.
template <class T, class Make>
void create_object(abi::GuestCall &call,
                   process::Process &process,
                   const std::optional<std::u16string> &name,
                   Make make) {
  std::shared_ptr<kernel::KernelObject> object;
  std::uint32_t error = kErrorSuccess;
  if (name) {
    auto opened = process.names().open_or_create(*name, [&] {
      return std::shared_ptr<kernel::KernelObject>(make());
    });
    if (std::dynamic_pointer_cast<T>(opened.object) == nullptr) {
      call.set_last_error(kErrorInvalidHandle);
      call.ret(0);
      return;
    }
    object = std::move(opened.object);
    error = opened.existed ? kErrorAlreadyExists : kErrorSuccess;
  } else {
    object = make();
  }
  call.set_last_error(error);
  call.ret(process.handles().insert(std::move(object)));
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
  process.dispatcher().change([&](const kernel::Held &held) {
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
  if (!process.dispatcher().change([&](const kernel::Held &held) {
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
  const auto previous = process.dispatcher().change([&](const kernel::Held &held) {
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
  const kernel::Dispatcher::Wait wait{
      objects,
      all,
      milliseconds == kInfinite ? std::nullopt : std::optional(std::chrono::milliseconds(milliseconds)),
      call.thread_id(),
      process.thread_count() > 1,
  };
  const auto index = process.dispatcher().wait(wait);
  call.ret(index ? kWaitObject0 + static_cast<std::uint32_t>(*index) : kWaitTimeout);
}

void wait_for_single_object(abi::GuestCall &call, process::Process &process) {
  const std::array handles{call.arg(0)};
  wait_for(call, process, handles, false, call.arg(1));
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
    imports::Service{{"kernel32.dll", "WaitForSingleObject"}, wait_for_single_object, 2},
    imports::Service{{"kernel32.dll", "WaitForSingleObjectEx"}, wait_for_single_object, 3},
    imports::Service{{"kernel32.dll", "WaitForMultipleObjects"}, wait_for_multiple, 4},
    imports::Service{{"kernel32.dll", "WaitForMultipleObjectsEx"}, wait_for_multiple, 5},
};

} // namespace

std::span<const imports::Service> kernel32_sync_objects() {
  return kServices;
}

} // namespace win32guest::services
