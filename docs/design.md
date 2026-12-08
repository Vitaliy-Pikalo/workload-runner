# Direct execution, bounded capture and timeouts

## Execution contract

`workload::run(argv, options)` launches one program with `posix_spawnp` and waits
for its termination and capture completion (EOF or the post-kill drain cutoff).
Arguments are passed as an
argv array, never concatenated into a shell command. Empty commands and arguments
containing NUL are rejected. PATH lookup, working directory and environment follow
the caller. stdin is opened on `/dev/null`.

File actions perform child redirection. A spawn error throws `system_error`;
successful launch followed by exit 127 remains an ordinary result. `waitpid`
distinguishes exit from signal termination. The caller must not install a separate
child reaper or configure SIGCHLD to discard child exit status. Linux 5.3+ is
required for the PID file descriptor used to wake the capture loop on child exit.

Spawn attributes atomically create a new process group. The child starts with an
empty signal mask and default TERM, INT, HUP, QUIT and PIPE dispositions. This
prevents inherited ignored/blocked termination signals from defeating graceful
cleanup. The parent's signal policy is unchanged.

## Output contract

Two close-on-exec pipes carry stdout and stderr. Only their parent read ends are
nonblocking. `poll` watches both, and each ready stream is read in bounded batches
so a continuously busy stream does not starve the other. Reads continue through
hangup until EOF: hangup alone does not mean all buffered bytes were consumed.

The retention limit applies independently to each stream. `bytes_seen` counts
everything drained, while `data` retains only the prefix that fits. Reaching the
limit does not close the pipe or stop draining. A zero limit discards all bytes
while still counting them. There is no combined ordering guarantee across the two
streams. The CLI uses base64 to carry arbitrary captured bytes in valid JSON.

Retained raw payload is bounded by twice the configured limit. This is not a
whole-process memory guarantee: string capacity, encoding and runtime overhead
also consume memory. A child producing unlimited output can consume unlimited
time if the caller leaves the execution timeout disabled.

## Ownership and cleanup

`Fd` closes a descriptor exactly once. Linux `close` is not retried after EINTR.
Internal pipe descriptors are moved above 2 before setting up redirection, even
if the parent has closed a standard descriptor. Parent write ends close directly
after spawn so they cannot prevent EOF. File actions close internal pipe handles
in the child after duplicating the intended stdout/stderr handles.

`Child` reaps the direct child after group signaling. On a parent-side exception
after spawn it sends KILL to the group and direct child, then reaps the direct
child before unwinding. Descendants that leave the group remain outside this
cleanup guarantee.

## Deadline and cleanup

The event loop has running, terminating and killing phases. A steady-clock
deadline starts immediately after successful spawn. Timeout sends TERM; expiration
of grace sends KILL even if the direct child has exited. Direct-child exit during
ordinary execution initiates immediate group KILL. A readable PID fd observes exit
without reaping, pinning the child's PID until group signaling finishes.

After KILL, output is drained until EOF or a separate deadline. The latter sets
`output_complete` false and closes remaining readers. The loop continues observing
the direct child if the OS has not completed its termination. Reaping occurs last.
This is not a hard upper bound on OS process termination.

Every interrupted poll returns to the state machine to recalculate the remaining
time. Output draining uses finite batches, preventing a continuously busy stream
from indefinitely postponing deadline checks. See `timeout-plan.md` for precedence
and acceptance cases, and `timeouts.md` for the walkthrough.

## Boundaries

This version has no cgroup containment, resource restrictions, environment
filtering, complete inherited-descriptor filtering, or namespaces. It is not a
security sandbox. A descendant can escape group signals by creating a new session;
bounded draining prevents its output handle from indefinitely blocking capture.
The caller must not run a competing child reaper. The library does not change
the process-wide subreaper policy. The test harness alone adopts orphaned fixtures
so it can verify their actual termination and clean up escaped ones.

## Next milestone

Establish cgroup v2 delegation requirements and implement a narrow resource-limit
increment. Keep resource accounting, containment, and namespace isolation distinct.
