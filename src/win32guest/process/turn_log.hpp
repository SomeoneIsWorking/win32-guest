#pragma once

#include <lucent/log.h>

#include <chrono>
#include <cstdint>
#include <map>
#include <string_view>
#include <tuple>

namespace win32guest::process {

// LUCENT_DEBUG=sched: the guest lock's turns, reported once a second. For each guest thread it
// counts its turns and the time it held the lock; for each reason a thread released the lock (a
// run budget, Sleep(0), or the service it blocked in and the guest address it was called from, and
// whether that wait was signalled or timed out) it counts the releases, how many found another
// thread queued, the time spent in the host wait, the time queued for the next turn, of that the
// time the lock lay free before this thread took it (the hand-off's own latency), the time the lock
// lay free with no thread queued before this thread asked for it (a woken thread's way back to the
// lock), and the time it held the lock in the turns that followed.
//
// Thread-local notes say who is running and why it releases; the shared counts change only while
// the guest lock is held. Off, each hook is one cached branch.
class TurnLog {
public:
  using Clock = std::chrono::steady_clock;
  // The reason a thread gives the lock up when its run budget is spent; its guest address varies from
  // turn to turn, so it is not reported.
  static constexpr std::string_view kRunBudget = "run budget";

  [[nodiscard]] bool on() const {
    return channel_.enabled();
  }

  // The calling host thread's guest thread id, for the report.
  static void name_thread(std::uint32_t id);
  // Why the calling thread will next release the lock: `why` must outlive the run (a literal or an
  // import's symbol), `from` the guest address that asked for it (0: none).
  static void note_release(std::string_view why, std::uint32_t from);
  // How the calling thread's wait ended, as part of the reason it released.
  static void note_wake(std::string_view how);

  // The holder is about to release the lock; `queued` is whether another thread waits for it.
  void released(bool queued);
  // The calling thread, not holding the lock, asks for its turn.
  static void requested();
  // The calling thread has just been given the lock.
  void granted();

private:
  struct Row {
    std::uint64_t releases = 0;
    std::uint64_t queued = 0;
    Clock::duration blocked{};
    Clock::duration turn_wait{};
    Clock::duration lock_free{};
    // The time the lock lay free with no thread queued before this thread asked for it.
    Clock::duration idle{};
    // The turns that followed these releases.
    Clock::duration held{};
  };
  struct Thread {
    std::uint64_t turns = 0;
    Clock::duration held{};
    Row released;
  };
  // Thread, reason, guest caller, how the wait ended.
  using Key = std::tuple<std::uint32_t, std::string_view, std::uint32_t, std::string_view>;

  void report(Clock::time_point now);

  lucent::Channel channel_{"sched"};
  std::map<Key, Row> rows_;
  std::map<std::uint32_t, Thread> threads_;
  Clock::time_point window_start_{};
  Clock::time_point last_release_{};
  Clock::time_point holder_since_{};
  Clock::duration window_held_{};
  Clock::duration window_lock_free_{};
  Clock::duration window_idle_{};
  std::uint64_t window_handoffs_ = 0;
};

} // namespace win32guest::process
