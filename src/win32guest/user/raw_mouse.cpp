#include "win32guest/user/raw_mouse.hpp"

#include <algorithm>

namespace win32guest::user {

void RawMouse::listen(const std::shared_ptr<MouseSink> &sink) {
  stop_listening(*sink);
  sinks_.push_back(sink);
}

void RawMouse::stop_listening(const MouseSink &sink) {
  std::erase_if(sinks_, [&](const std::weak_ptr<MouseSink> &candidate) {
    const std::shared_ptr<MouseSink> live = candidate.lock();
    return !live || live.get() == &sink;
  });
}

void RawMouse::publish(MouseChange change) {
  change.sequence = ++sequence_;
  std::erase_if(sinks_, [](const std::weak_ptr<MouseSink> &candidate) {
    return candidate.expired();
  });
  const std::vector<std::weak_ptr<MouseSink>> sinks = sinks_;
  for (const std::weak_ptr<MouseSink> &sink : sinks) {
    if (const std::shared_ptr<MouseSink> live = sink.lock()) {
      live->receive(change);
    }
  }
}

} // namespace win32guest::user
