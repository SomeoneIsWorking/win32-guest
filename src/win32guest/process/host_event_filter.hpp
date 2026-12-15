#pragma once

union SDL_Event;

namespace win32guest::process {

class Process;

// A port's first look at each host event, before the guest sees it: a host hotkey, or a host dialog
// over the guest. It runs on the main thread inside the guest's message retrieval, with the guest
// lock held, so no guest thread runs until it returns: a filter that runs its own event loop pauses
// the guest for as long as it does, and releases the guest lock (GuestLock::Released) only for what
// it wants the guest to finish first, such as a frame to present. A filter that holds the guest for
// longer than a moment pauses its clock too (time::GuestClock::Pause on Process::clock()), so the
// guest measures no time across it. The port hands it over in
// ProcessOptions::host_event_filters.
class HostEventFilter {
public:
  HostEventFilter() = default;
  HostEventFilter(const HostEventFilter &) = delete;
  HostEventFilter &operator=(const HostEventFilter &) = delete;
  HostEventFilter(HostEventFilter &&) = delete;
  HostEventFilter &operator=(HostEventFilter &&) = delete;
  virtual ~HostEventFilter() = default;

  // True when the event is the filter's: the guest never sees it.
  virtual bool take(Process &process, const SDL_Event &event) = 0;
};

} // namespace win32guest::process
