#include "win32guest/process/turn_log.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace win32guest::process {
namespace {

constexpr auto kWindow = std::chrono::seconds(1);
// Rows logged per window, the longest in the wait, queued and holding first.
constexpr std::size_t kRowsPerWindow = 32;

// The calling host thread's notes: who it is, why it last released the lock, and when (clock ticks,
// 0: never).
struct Notes {
  std::uint32_t thread = 0;
  std::string_view why = "unnamed";
  std::uint32_t from = 0;
  std::string_view how;
  bool queued = false;
  TurnLog::Clock::rep released = 0;
  TurnLog::Clock::rep requested = 0;
  // The reason the current turn follows, if it follows a release.
  bool keyed = false;
  std::string_view turn_why;
  std::uint32_t turn_from = 0;
  std::string_view turn_how;
};
constinit thread_local Notes notes{};

TurnLog::Clock::rep ticks(TurnLog::Clock::time_point at) {
  return at.time_since_epoch().count();
}

TurnLog::Clock::time_point at(TurnLog::Clock::rep ticks) {
  return TurnLog::Clock::time_point(TurnLog::Clock::duration(ticks));
}

double milliseconds(TurnLog::Clock::duration span) {
  return std::chrono::duration<double, std::milli>(span).count();
}

double share(TurnLog::Clock::duration part, TurnLog::Clock::duration whole) {
  return whole.count() == 0 ? 0.0 : 100.0 * static_cast<double>(part.count()) / static_cast<double>(whole.count());
}

} // namespace

void TurnLog::name_thread(std::uint32_t id) {
  notes.thread = id;
}

void TurnLog::note_release(std::string_view why, std::uint32_t from) {
  notes.why = why;
  notes.from = from;
  notes.how = {};
}

void TurnLog::note_wake(std::string_view how) {
  notes.how = how;
}

void TurnLog::released(bool queued) {
  const Clock::time_point now = Clock::now();
  const Clock::duration held = now - holder_since_;
  threads_[notes.thread].held += held;
  if (notes.keyed) {
    rows_[Key{notes.thread, notes.turn_why, notes.turn_from, notes.turn_how}].held += held;
  }
  window_held_ += held;
  if (queued) {
    ++window_handoffs_;
  }
  notes.queued = queued;
  notes.released = ticks(now);
  last_release_ = now;
}

void TurnLog::requested() {
  notes.requested = ticks(Clock::now());
}

void TurnLog::granted() {
  const Clock::time_point now = Clock::now();
  holder_since_ = now;
  if (window_start_ == Clock::time_point{}) {
    window_start_ = now;
  }
  ++threads_[notes.thread].turns;
  // A thread's first turn follows no release of its own.
  if (notes.released != 0) {
    const Clock::time_point requested = at(notes.requested);
    const Clock::duration lock_free = now - std::max(requested, last_release_);
    const Clock::duration idle = std::max(requested - last_release_, Clock::duration{});
    const std::uint32_t from = notes.why == kRunBudget ? 0 : notes.from;
    for (Row *row : {&rows_[Key{notes.thread, notes.why, from, notes.how}], &threads_[notes.thread].released}) {
      ++row->releases;
      row->queued += notes.queued ? 1 : 0;
      row->blocked += requested - at(notes.released);
      row->turn_wait += now - requested;
      row->lock_free += lock_free;
      row->idle += idle;
    }
    window_lock_free_ += lock_free;
    window_idle_ += idle;
    notes.keyed = true;
    notes.turn_why = notes.why;
    notes.turn_from = from;
    notes.turn_how = notes.how;
  }
  notes.how = {};
  if (now - window_start_ >= kWindow) {
    report(now);
  }
}

void TurnLog::report(Clock::time_point now) {
  const Clock::duration window = now - window_start_;
  lucent::debug(channel_,
                "{:.0f} ms: lock held {:.1f}%, free with a thread queued {:.1f}%, free before a returning thread "
                "asked {:.1f}%, {} hand-offs",
                milliseconds(window),
                share(window_held_, window),
                share(window_lock_free_, window),
                share(window_idle_, window),
                window_handoffs_);
  for (const auto &[id, thread] : threads_) {
    lucent::debug(channel_,
                  "thread {:#x}: {} turns, held {:.1f}%, mean turn {:.1f} us; {} releases ({} queued), in waits "
                  "{:.1f}%, queued {:.1f}% (lock free {:.1f}%)",
                  id,
                  thread.turns,
                  share(thread.held, window),
                  thread.turns == 0 ? 0.0 : 1000.0 * milliseconds(thread.held) / static_cast<double>(thread.turns),
                  thread.released.releases,
                  thread.released.queued,
                  share(thread.released.blocked, window),
                  share(thread.released.turn_wait, window),
                  share(thread.released.lock_free, window));
  }
  std::vector<std::pair<Key, Row>> rows(rows_.begin(), rows_.end());
  std::ranges::sort(rows, [](const auto &a, const auto &b) {
    return a.second.blocked + a.second.turn_wait + a.second.held >
           b.second.blocked + b.second.turn_wait + b.second.held;
  });
  rows.resize(std::min(rows.size(), kRowsPerWindow));
  for (const auto &[key, row] : rows) {
    const auto &[id, why, from, how] = key;
    lucent::debug(channel_,
                  "thread {:#x} {} from {:#010x}{}{}: {} releases ({} queued), in the wait {:.1f}%, queued {:.1f}% "
                  "(lock free {:.1f}%, {:.0f} us a turn), lock idle before it asked {:.1f}%, then held {:.1f}%",
                  id,
                  why,
                  from,
                  how.empty() ? "" : ", ",
                  how,
                  row.releases,
                  row.queued,
                  share(row.blocked, window),
                  share(row.turn_wait, window),
                  share(row.lock_free, window),
                  row.releases == 0 ? 0.0 : 1000.0 * milliseconds(row.lock_free) / static_cast<double>(row.releases),
                  share(row.idle, window),
                  share(row.held, window));
  }
  rows_.clear();
  threads_.clear();
  window_start_ = now;
  window_held_ = {};
  window_lock_free_ = {};
  window_idle_ = {};
  window_handoffs_ = 0;
}

} // namespace win32guest::process
