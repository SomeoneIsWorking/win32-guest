#include "win32guest/kernel/dispatcher.hpp"

#include <stdexcept>

namespace win32guest::kernel {

std::optional<std::size_t> Dispatcher::satisfied(const Wait &wait, const Held &held) const {
  if (wait.all) {
    for (const Waitable *object : wait.objects) {
      if (!object->signaled(held, wait.thread)) {
        return std::nullopt;
      }
    }
    return 0;
  }
  for (std::size_t i = 0; i < wait.objects.size(); ++i) {
    if (wait.objects[i]->signaled(held, wait.thread)) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> Dispatcher::wait(const Wait &wait) {
  std::unique_lock lock(mutex_);
  const Held held;
  const auto deadline = wait.timeout ? std::optional(std::chrono::steady_clock::now() + *wait.timeout) : std::nullopt;
  for (;;) {
    if (const auto index = satisfied(wait, held)) {
      if (wait.all) {
        for (Waitable *object : wait.objects) {
          object->acquire(held, wait.thread);
        }
      } else {
        wait.objects[*index]->acquire(held, wait.thread);
      }
      return index;
    }
    if (stopped_ || (deadline && std::chrono::steady_clock::now() >= *deadline)) {
      return std::nullopt;
    }
    if (!wait.others_can_signal) {
      if (!deadline) {
        throw std::runtime_error("an infinite wait no other guest thread can satisfy");
      }
      changed_.wait_until(lock, *deadline, [&] {
        return stopped_;
      });
      return std::nullopt;
    }
    if (deadline) {
      changed_.wait_until(lock, *deadline);
    } else {
      changed_.wait(lock);
    }
  }
}

void Dispatcher::stop() {
  {
    const std::lock_guard lock(mutex_);
    stopped_ = true;
  }
  changed_.notify_all();
}

} // namespace win32guest::kernel
