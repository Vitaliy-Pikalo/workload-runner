# Walk through the timeout milestone

## 1. Identify the two things the runner waits for

A child can exit while its descendant still holds stdout open. A child can also
close stdout/stderr and keep running. Pipe EOF and process exit are independent.
The runner therefore polls three handles: stdout, stderr and a PID fd.

Read `src/process.cpp`: pipe readiness calls `drain`; PID-fd readiness records
direct-child exit and closes only the observer fd. The child is not reaped yet.

## 2. Establish ownership before execution

Spawn attributes set the child's process-group ID to its own PID. Descendants
normally inherit that group. Signals sent to the negative PID address the group.
The parent retains its own process group and signal policy.

Keeping the direct child unreaped pins its PID during cleanup. Reaping early and
later signaling the numeric group ID could target a reused identity. No group
signals are sent after `Child::wait` releases ownership.

## 3. Follow the state machine

```text
running --execution deadline--> terminating --grace expires--> killing
   |
   +------direct child exits-------------------------------> killing

killing --EOF or drain cutoff, plus direct-child exit--> reap and return
```

The normal-exit path sends group KILL immediately because background descendants
are not a supported workload output. Timeout first offers a grace period. It
always reaches group KILL after grace: a parent exiting zero does not establish
that all its children obeyed TERM.

## 4. Keep the cause separate from the eventual status

`timed_out` records the policy decision. `exit_code` and `signal` report what
eventually happened to the direct child. A TERM handler exiting zero can therefore
produce `timed_out: true`, `exit_code: 0`, and CLI status 124.

`timeout_escalated` records the group KILL attempt after grace, not proof that a
live process needed KILL. `elapsed_ms` includes grace and cleanup after successful
spawn. Grace is deliberately not cut short when only the direct child has exited.

## 5. Bound the wait for output EOF

After KILL, a separate budget limits capture. An escaped process may keep a write
end open indefinitely. At cutoff the runner closes the reader and sets
`output_complete: false`. `bytes_seen` counts only data actually drained.

This is independent of `truncated`, which means the retention limit discarded
some bytes while draining. Test both concepts separately.

## 6. Reproduce the behavior

From a Linux build:

```sh
./build/workload-runner --timeout-ms 200 --grace-ms 100 -- /usr/bin/sleep 5
./build/workload-runner --timeout-ms 200 -- /usr/bin/true
ctest --test-dir build -R timeout --output-on-failure
```

The sleep command should return shell status 124. Read its JSON before deciding
what caused termination. Exact elapsed times depend on scheduling.

`tests/process_tests.cpp` covers basic deadlines, closed streams, and parent signal
policy. `tests/timeout_tests.cpp` covers stubborn descendants, escaped sessions,
continuous output and repeated EINTR. `tests/cli_test.py` checks JSON and option
validation using real child processes.

## Explain these before moving to cgroups

1. Why is wall-clock adjustment irrelevant to a steady-clock deadline?
2. Why does a PID fd need to stay observable after the output streams close?
3. Why is successful parent exit insufficient to skip group escalation?
4. Why recompute remaining time instead of retrying poll's original timeout?
5. Why does bounded output retention not itself impose a runtime limit?
6. What can a new session escape, and how does the escaped-holder test clean up?
7. Who reaps the direct child, and who reaps orphaned descendants?
8. Which guarantees still require cgroups or stronger isolation?

## Next learning exercise

Write a fixture that handles TERM by printing a final message and exiting with a
distinct code. Check the message, timeout cause, eventual code and elapsed budget.
Explain why receiving the final message does not prove all descendants exited.

References: [spawn attributes](https://man7.org/linux/man-pages/man3/posix_spawn.3.html),
[PID file descriptors](https://man7.org/linux/man-pages/man2/pidfd_open.2.html),
and [waiting/reaping](https://man7.org/linux/man-pages/man2/wait.2.html).
