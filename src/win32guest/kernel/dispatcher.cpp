#include "win32guest/kernel/dispatcher.hpp"

#include <algorithm>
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

// Notified under the lock: a waiter's condition variable lives on its stack until it leaves wait().
void Dispatcher::wake_satisfied(const Held &held, const Waitable *changed) {
  for (Waiter *waiter : changed != nullptr ? changed->waiters_ : waiters_) {
    if (satisfied(waiter->wait, held)) {
      waiter->woken.notify_one();
    }
  }
}

std::optional<std::size_t> Dispatcher::wait(const Wait &wait) {
  std::unique_lock lock(mutex_);
  const Held held;
  const auto deadline = wait.timeout ? std::optional(std::chrono::steady_clock::now() + *wait.timeout) : std::nullopt;
  Waiter self{.wait = wait, .woken = {}};
  waiters_.push_back(&self);
  for (Waitable *object : wait.objects) {
    object->waiters_.push_back(&self);
  }
  struct Leave {
    std::vector<Waiter *> &waiters;
    Waiter *self;
    ~Leave() {
      std::erase(waiters, self);
      for (Waitable *object : self->wait.objects) {
        std::erase(object->waiters_, self);
      }
    }
  } const leave{waiters_, &self};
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
      self.woken.wait_until(lock, *deadline, [&] {
        return stopped_;
      });
      return std::nullopt;
    }
    if (deadline) {
      self.woken.wait_until(lock, *deadline);
    } else {
      self.woken.wait(lock);
    }
  }
}

void Dispatcher::stop() {
  const std::lock_guard lock(mutex_);
  stopped_ = true;
  for (Waiter *waiter : waiters_) {
    waiter->woken.notify_one();
  }
}

} // namespace win32guest::kernel
