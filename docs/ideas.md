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
