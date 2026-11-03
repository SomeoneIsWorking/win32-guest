#include "win32guest/user/message_queues.hpp"

#include <algorithm>

namespace win32guest::user {
namespace {

constexpr std::uint32_t kThreadMessagesOnly = 0xffffffff;

bool passes(const MessageFilter &filter, const Message &message) {
  if (filter.window == kThreadMessagesOnly ? message.window != 0
                                           : filter.window != 0 && message.window != filter.window) {
    return false;
  }
  if (filter.first == 0 && filter.last == 0) {
    return true;
  }
  return message.message >= filter.first && message.message <= filter.last;
}

} // namespace

std::optional<Message> MessageQueue::take(const MessageFilter &filter, bool remove) {
  const auto found = std::ranges::find_if(posted_, [&](const Message &message) {
    return passes(filter, message);
  });
  if (found != posted_.end()) {
    const Message message = *found;
    if (remove) {
      posted_.erase(found);
    }
    return message;
  }
  if (!quit_) {
    return std::nullopt;
  }
  const Message quit{.window = 0, .message = kWmQuit, .wparam = *quit_};
  if (remove) {
    quit_.reset();
  }
  return quit;
}

} // namespace win32guest::user
