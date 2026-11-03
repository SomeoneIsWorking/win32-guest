#pragma once

#include "win32guest/user/geometry.hpp"
#include "win32guest/user/host_keys.hpp"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

namespace win32guest::user {

inline constexpr std::uint32_t kWmQuit = 0x0012;

// A guest MSG.
struct Message {
  std::uint32_t window = 0;
  std::uint32_t message = 0;
  std::uint32_t wparam = 0;
  std::uint32_t lparam = 0;
  std::uint32_t time = 0;
  Point point{};
};

// PeekMessage's selection: a window (0 any, 0xffffffff thread messages only) and a message range
// (0, 0 any).
struct MessageFilter {
  std::uint32_t window = 0;
  std::uint32_t first = 0;
  std::uint32_t last = 0;
};

// One thread's posted messages and its quit request.
class MessageQueue {
public:
  void post(const Message &message) {
    posted_.push_back(message);
  }
  void post_quit(std::uint32_t code) {
    quit_ = code;
  }
  // The first posted message the filter passes, else WM_QUIT once a quit is posted; `remove`
  // takes it off the queue.
  std::optional<Message> take(const MessageFilter &filter, bool remove);

  // Host key changes waiting for this thread's low-level keyboard hooks.
  void queue_hooked_key(const KeyChange &change) {
    hooked_keys_.push_back(change);
  }
  std::vector<KeyChange> take_hooked_keys() {
    std::vector<KeyChange> keys(hooked_keys_.begin(), hooked_keys_.end());
    hooked_keys_.clear();
    return keys;
  }

private:
  std::deque<Message> posted_;
  std::deque<KeyChange> hooked_keys_;
  std::optional<std::uint32_t> quit_;
};

// Every guest thread's message queue, made on first use. Used under the guest lock.
class MessageQueues {
public:
  MessageQueue &of(std::uint32_t thread) {
    return queues_[thread];
  }
  // Posts to `thread` and wakes its wait().
  void post(std::uint32_t thread, const Message &message) {
    of(thread).post(message);
    posted_.notify_all();
  }
  void post_quit(std::uint32_t thread, std::uint32_t code) {
    of(thread).post_quit(code);
    posted_.notify_all();
  }
  void queue_hooked_key(std::uint32_t thread, const KeyChange &change) {
    of(thread).queue_hooked_key(change);
    posted_.notify_all();
  }
  // Ends every wait(), as the process exit does.
  void wake() {
    posted_.notify_all();
  }
  // Until something is posted to any queue or wake() is called, with `guest_lock` (held) released.
  template <class Lock> void wait(Lock &guest_lock) {
    posted_.wait(guest_lock);
  }

private:
  std::map<std::uint32_t, MessageQueue> queues_;
  std::condition_variable_any posted_;
};

} // namespace win32guest::user
