# First milestone: direct execution and bounded capture

## Execution contract

`workload::run(argv, options)` launches one program with `posix_spawnp` and waits
for its termination and EOF on both output streams. Arguments are passed as an
argv array, never concatenated into a shell command. Empty commands and arguments
containing NUL are rejected. PATH lookup, working directory and environment follow
the caller. stdin is opened on `/dev/null`.

File actions perform child redirection. A spawn error throws `system_error`;
successful launch followed by exit 127 remains an ordinary result. `waitpid`
distinguishes exit from signal termination. The caller must not install a separate
child reaper or configure SIGCHLD to discard child exit status.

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
time because deadlines belong to the next milestone.

## Ownership and cleanup

`Fd` closes a descriptor exactly once. Linux `close` is not retried after EINTR.
Internal pipe descriptors are moved above 2 before setting up redirection, even
if the parent has closed a standard descriptor. Parent write ends close directly
after spawn so they cannot prevent EOF. File actions close internal pipe handles
in the child after duplicating the intended stdout/stderr handles.

`Child` reaps the direct child on normal completion. On a parent-side exception
after spawn it kills and reaps that child before unwinding. This is not full
workload cleanup: descendants are outside the first milestone's guarantee.

## Boundaries

This version has no timeout, process-tree cleanup, resource restrictions,
environment filtering, complete inherited-descriptor filtering, or namespaces.
It is not a security sandbox. A descendant retaining an output pipe can prevent
EOF, and a child that never exits can keep the caller waiting. Test fixtures are
controlled and terminating. CTest and the Python test harness impose external
deadlines to detect regressions without claiming runner timeout support.

## Next milestone

Introduce a monotonic wall-clock deadline, workload-wide cancellation, and a
documented escalation/reaping strategy. Test descendants retaining pipes and
programs ignoring graceful termination before calling that milestone complete.
