# Read the project in working checkpoints

Each entry is a separate commit and was pushed separately. The sequence is built
around reviewable behavior, rather than empty commits or artificial timestamps.

| Commit | Scope | Start reading here |
| --- | --- | --- |
| `6d30aa4` | Linux C++20 build and scope | `CMakeLists.txt`, `README.md` |
| `33d8376` | Direct launch, stdin EOF, exit/signal status | `include/workload/process.hpp`, `src/process.cpp`, `tests/process_tests.cpp` |
| `bb1e2af` | Concurrent bounded output capture | `Pipe`, `drain`, and the poll loop in `src/process.cpp` |
| `ef6cb4e` | JSON CLI, argv parsing, binary-safe encoding | `src/main.cpp` |
| `fb65b0c` | Public CLI regression tests | `tests/cli_test.py` |
| `ce958e0` | Descriptor leaks and closed-standard-stream regression checks | End of `tests/process_tests.cpp` |
| `423932f` | Linux CI and explicit execution contracts | `.github/workflows/ci.yml`, `docs/design.md` |
| `d8654a5` | Original learning guide | This guide and `CONTRIBUTING.md` |

## Timeout milestone - December 8, 2026

| Commit | Scope | Start reading here |
| --- | --- | --- |
| `263a34d` | Deadline, ownership and cleanup acceptance contract | `docs/timeout-plan.md` |
| `db91732` | Separate process group and PID-fd exit observation | Spawn attributes and the third poll handle in `src/process.cpp` |
| `67bc628` | Monotonic deadline, TERM/grace/KILL, capture cutoff | `Options`, `Result`, and the event-loop phase transitions |
| `157cf44` | CLI budgets and explicit timeout reporting | `src/main.cpp`, new CLI integration cases |
| `e881589` | Stubborn/escaped descendants, busy output, EINTR | `tests/timeout_tests.cpp`, corresponding fixture modes |
| `3c711d4` | Child signal defaults while preserving parent policy | Spawn signal attributes and inherited-policy regression test |
| `83bbbe2` | Full explanation and current guarantees | `docs/timeouts.md`, `docs/design.md`, `README.md` |

Read the [timeout walkthrough](timeouts.md) in that order. The latest code passes
three CTest suites in local Debug, Release, and AddressSanitizer/UBSan builds on
Linux in WSL. Remote checks are attached to each pushed revision in GitHub Actions.

Inspect a change without switching branches:

```sh
git show --stat bb1e2af
git show bb1e2af -- src/process.cpp
git log --oneline --reverse
```

To build an earlier checkpoint without disturbing your current checkout, create a
separate worktree (from the repository root):

```sh
git worktree add --detach ../runner-launch-checkpoint 33d8376
cmake -S ../runner-launch-checkpoint -B ../runner-launch-checkpoint/build -G Ninja
cmake --build ../runner-launch-checkpoint/build
ctest --test-dir ../runner-launch-checkpoint/build --output-on-failure
```

The root scaffold predates the tests. Every code checkpoint includes working tests
for the behavior introduced by that point; newer tests need not exist there.

## First walkthrough: launch and status

1. Explain why an argv array preserves `$(echo bad)` literally.
2. Explain why `posix_spawnp` returns an error number instead of relying on errno.
3. Trace a missing executable versus a child that exits 127.
4. Explain which owner is responsible for reaping the child.
5. Explain why stdin is `/dev/null` in this first milestone.

Small exercise: write a regression test for attempting to execute a directory.
State the expected error before running it.

## Second walkthrough: original output and lifetime checkpoint

1. Why can reading stdout completely before stderr deadlock?
2. Why is only the pipe's read end nonblocking?
3. Why must the parent close its write ends immediately after spawn?
4. Why does reaching the retention limit not stop reading?
5. Why can POLLHUP arrive while unread output remains?
6. Why move pipe descriptors above 2 before adding spawn actions?
7. Why does one bounded batch per stream matter?
8. Why can a descendant still keep this version waiting?

Small exercise: add a fixture that closes stdout before finishing its stderr
output, then check that the runner captures the complete stderr stream.

## The remaining project plan

December 9 prerequisite increment: `5937d37` defines the cgroup contract and
20 candidate resource-control checkpoints; `d4fd26a` adds the read-only inspection
API and metadata fixtures. The CLI now exposes `--inspect-cgroup DIRECTORY`.
See [the cgroup walkthrough](cgroups.md) for observed host state and limitations.
All four local CTest suites passed in Debug, Release and ASan/UBSan builds.
The instrumented descendant fixture budget was increased from 150 ms to one
second after host contention caused expiry before the fixture printed its PID;
cleanup and escalation assertions remain in place.

1. **Resource-control prerequisites:** detect cgroup v2, establish delegated
   ownership and available controllers, and return useful setup errors. Do not
   change unrelated host groups or require running arbitrary workloads as root.
2. **Memory and process limits:** create a per-workload cgroup, place the workload
   before user code can spawn descendants, enforce limits, and report resource
   events. Verify allocation pressure and bounded process-creation fixtures.
3. **CPU bandwidth and accounting:** add CPU limits, read accounting, and compare
   controlled runs without claiming a dedicated core or real-time guarantees.
4. **Cgroup-backed cleanup:** define cgroup lifetime and membership guarantees,
   including descendants leaving the original process group. Exercise partial
   setup failure, cancellation, and teardown before expanding isolation.
5. **Selected namespace isolation:** define what filesystem/process/network
   visibility is intended, then implement and test one boundary at a time.
6. **Optional ledger integration:** expose the runner as compute-job-ledger's
   execution layer after its standalone behavior and failures are documented.

Each step begins with its observable contract and controlled failure cases.
Keep independently useful increments buildable, test them, commit them, and push
each checkpoint separately. A new feature should earn a concrete demonstration
and an explanation of its limitations before the next layer is added.
