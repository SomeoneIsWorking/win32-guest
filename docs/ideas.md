# Ideas

Maybes raised while working; none is planned.

- 2026-12-10: uncontended critical sections in guest code. Windows enters and leaves an
  uncontended CRITICAL_SECTION in user mode through LockCount, and only a contended one reaches
  the kernel. Here every EnterCriticalSection and LeaveCriticalSection is a host service: an
  import exit, a lookup of the section's host Mutex, a Dispatcher change and five guest-memory
  accesses. On Borderlands 2's boot, the services themselves are 1.7% of samples, alongside 2.6%
  for import dispatch and 3.4% for host guest-memory access, which they share with every other
  service. Guest-side Enter/Leave code on the Windows LockCount protocol, waiting on a host event
  only under contention, would remove most of that. It would replace the host Mutex as the
  section's owner.
- 2026-12-16: the guest lock's hand-off is not where a one-thread process loses time; the work of
  the other threads is. Measured with `LUCENT_DEBUG=sched` on Borderlands 2's intro movie (bl2
  issue 0011, three clean runs at load 7 to 16): the render thread that decodes the movie holds the
  lock 76 to 79% of wall time and waits for its turn 12 to 14%. Only 0.5 to 0.8 points of that wait
  is the lock lying free while a woken thread gets back to a CPU (11 to 20 us a turn at 390 to 440
  turns a second). The rest is the game thread's own guest code, 10 to 13% of wall time in turns of
  about 0.6 ms, which on Windows runs beside the render thread. The hand-off latency grows with host
  load (3 points at load 12, 4 at load 27), so a spin before the futex sleep or a direct hand-off to
  the next ticket would only show on a busy host, and inside the run-to-run spread; neither was
  built. What would help is letting two guest threads run guest code at once where they share no
  host state: the game thread and the render thread here. That means the shared owners (the JIT's
  code cache, the dispatcher, the heaps, the services' state) taking their own locks in place of the
  one guest lock.
