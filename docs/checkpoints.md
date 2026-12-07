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

## Second walkthrough: output and lifetime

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

## Next feature checkpoint

Start timeout work with a failing test and an explicit contract for deadline,
termination reason, graceful termination, escalation, descendants and output EOF.
Keep timeout behavior and resource isolation separate. Commit and push each
working increment after its relevant checks pass.
