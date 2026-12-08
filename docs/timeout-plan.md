# Timeout and process-group cleanup contract

This acceptance contract is implemented by the timeout milestone. See the
checkpoint guide for the code revisions and `timeouts.md` for the walkthrough.

## Deadline

- Use a monotonic clock. Start the execution budget immediately after successful
  spawn; process setup and executable loading inside spawn are outside the budget.
- Zero timeout means disabled. Negative or excessive durations are invalid.
- The execution deadline applies until direct-child exit is observed. If exit is
  observed before evaluating expiry in the same loop, normal exit wins. Remaining
  capture and cleanup then use their separate drain budget.
- Mark a timeout independently of the eventual exit status: a SIGTERM handler may
  exit zero after the deadline. CLI timeout exit status will be 124, with a JSON
  result identifying the cause. A child voluntarily exiting 124 is distinguished
  by `timed_out: false`.

## Owned process group

- Spawn the workload into a new process group atomically using spawn attributes.
- Keep the direct child unreaped while signaling its group, preserving its numeric
  identity and avoiding reuse of its PID as a different process group's ID.
- On timeout send SIGTERM to the whole group, continue draining both pipes, then
  send SIGKILL after the configured grace. Do not skip escalation just because
  the direct child exits: another group member may ignore SIGTERM.
- On normal direct-child exit, terminate remaining group members with SIGKILL.
  Background processes are not an intentional output of this runner.
- Wait for and reap the direct child. The runner does not become a process-wide
  subreaper; orphaned descendants are reaped by their existing OS/subreaper parent.

## Finishing capture

- Readiness of direct-child exit must wake the event loop even if a descendant
  holds an output pipe open. Use a PID file descriptor to observe that exit.
- After forceful cleanup, allow a bounded drain period. If EOF has not arrived,
  close the remaining read ends and report `output_complete: false`. Retention
  truncation and incomplete capture are separate facts.
- Preserve normal stdout/stderr prefix limits and byte counters.

## Boundaries

Process groups are not security containment. Descendants may leave the group or
create a separate session; this version cannot promise to kill those descendants.
Bounded output draining prevents such a pipe holder from indefinitely blocking
capture. The OS can delay process termination, particularly in uninterruptible
kernel I/O, so configured budgets are not hard real-time guarantees.

Resource limits, cgroup containment, namespaces, external cancellation and runner
crash recovery remain separate milestones. No existing resource controller or
process-wide signal disposition is changed in the parent.

## Acceptance cases

1. A short successful command completes without timeout.
2. A sleeping child times out, with captured output preserved.
3. A child handling SIGTERM can exit zero while still reporting timeout.
4. A child ignoring SIGTERM is killed after the grace period.
5. A child closing both streams remains subject to the deadline.
6. A direct child exiting early cannot leave an in-group pipe holder running.
7. A descendant ignoring SIGTERM is killed even if its parent exits during grace.
8. An escaped-session pipe holder produces incomplete capture after the drain
   deadline; the controlled test harness owns and cleans up that escaped process.
9. Repeated runs do not leak descriptors or direct-child zombies.
10. Existing library and CLI contracts continue passing.
