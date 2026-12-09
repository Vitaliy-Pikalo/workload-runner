# workload-runner

[![Linux checks](https://github.com/Vitaliy-Pikalo/workload-runner/actions/workflows/ci.yml/badge.svg)](https://github.com/Vitaliy-Pikalo/workload-runner/actions/workflows/ci.yml)

A C++20 Linux process runner, developed in small, working checkpoints.

Launch a program directly, preserve its exit status, and capture stdout and stderr
with bounded retained output. Optional monotonic deadlines terminate the workload
process group with TERM followed by KILL. Resource limits and selected isolation
are planned for later milestones.

This is separate from compute-job-ledger: the ledger assigns and records work;
this project executes it. It is also separate from market-data-platform's
ingestion, storage, replication and recovery work.

## Build

Use Linux 5.3+ (or a suitable Ubuntu WSL kernel), a C++20 compiler, CMake 3.20+, and Ninja.
Python 3 is required for the CLI integration tests. On Ubuntu:

```sh
sudo apt-get update
sudo apt-get install g++ cmake ninja-build python3
```

Build and test:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run

```sh
./build/workload-runner -- /usr/bin/printf 'hello\n'
./build/workload-runner --output-limit 1024 -- /usr/bin/printf '%s' 'literal argument'
./build/workload-runner --timeout-ms 500 --grace-ms 100 -- /usr/bin/sleep 5
```

The CLI emits a JSON result with termination status and separate stdout/stderr
captures. Captured data is base64 so NUL and non-UTF-8 bytes remain lossless.
For example, `hello\n` is `aGVsbG8K`. Each stream reports bytes seen, bytes
retained and whether the retained prefix was truncated. The limit is per stream,
not combined. Its default is 64 KiB; the CLI permits 0 through 64 MiB.

The CLI returns 124 when its execution deadline expires. Otherwise it returns
the child's exit code, or `128 + signal` (capped at 255) for a signal.
Usage errors return 2; runner failures return 125 and print diagnostics
on stderr without a result. A child can also exit 2 or 125: successful execution
is distinguished by the JSON result. A missing executable is a runner failure;
a successfully launched program exiting 127 produces a normal result.

Timeout results still include the child's eventual exit or signal. A program
handling TERM and exiting zero still has `timed_out: true` and CLI status 124.
A program voluntarily exiting 124 has `timed_out: false`. `timeout_escalated`
records that the timeout policy sent group KILL after grace, even if the direct
child had already exited. `elapsed_ms` measures time from successful spawn through
capture and direct-child reaping; executable loading during spawn is excluded.

| Option | Default | Meaning |
| --- | --- | --- |
| `--timeout-ms` | `0` | Execution budget; zero disables it. |
| `--grace-ms` | `100` | Time between timeout TERM and group KILL. |
| `--drain-ms` | `100` | Capture budget after group KILL. |

Durations accept integer milliseconds from 0 through 86,400,000. Grace is always
honored on timeout: a descendant may ignore TERM after its parent exits. On normal
direct-child exit, remaining group members receive KILL immediately. Background
processes are not retained as a workload result.

Programs are executed without an implicit shell. Arguments after `--` are passed
literally. The child inherits the working directory and environment, and receives
EOF on stdin. Invoke a shell explicitly only when that is the workload you want.

`output_complete` means both capture pipes reached EOF. If a pipe stays open beyond
the drain budget, capture stops and this flag is false. That differs from retention
truncation: a stream can be fully drained but retain only its configured prefix.

Cleanup covers the owned process group. Descendants that create a new session or
otherwise leave that group can escape cleanup; the escaped-holder regression test
demonstrates this boundary and cleans up its own fixture. The runner reaps its
direct child, while orphaned descendants are reaped by their OS/subreaper parent.
There are no resource limits or namespace isolation yet, and this is not a security
sandbox. Kernel scheduling and uninterruptible I/O can delay termination, so the
budgets are not hard real-time guarantees. See [the design](docs/design.md).

## Roadmap

The read-only prerequisite inspector is available:

```sh
./build/workload-runner --inspect-cgroup /sys/fs/cgroup
./build/workload-runner --inspect-cgroup /sys/fs/cgroup/init.scope
```

It reports the actual filesystem identity, group type, available controllers and
controllers enabled for children. Exit 0 means cgroup-v2 metadata was inspected;
3 means the selected metadata directory is not on cgroup v2; 125 means inspection
failed. It always reports delegation as unverified and enforcement as unimplemented.
It does not modify controllers, membership or ownership. See [the cgroup plan](docs/cgroups.md).

1. **Implemented:** process launch and exit status.
2. **Implemented:** concurrent output capture with a retention limit per stream.
3. **Implemented:** CLI with structured results and execution regression tests.
4. **Implemented:** timeouts, process-group cleanup and bounded post-kill capture.
5. **Next:** cgroup v2 CPU, memory and process limits, starting with delegation requirements.
6. **Planned:** selected namespaces and explicit isolation tests.

Only implemented features belong in usage examples. Milestone numbers describe
scope, not a claim that later features already exist.

## Explore and verify

Start with the [checkpoint guide](docs/checkpoints.md) to read each small commit
in order, then read the [execution contracts and boundaries](docs/design.md).
The library tests cover process status, literal arguments, binary capture,
multi-megabyte output, retention boundaries, descriptor lifetime, and closed
standard streams. Fifteen Python integration tests check the public CLI and JSON;
the timeout suite checks descendants, escaped sessions, busy output and EINTR.
For the new feature's full explanation, read the [timeout walkthrough](docs/timeouts.md).

For the instrumented build used by CI:

```sh
cmake -S . -B build-sanitize -G Ninja -DCMAKE_BUILD_TYPE=Debug -DWORKLOAD_SANITIZERS=ON
cmake --build build-sanitize
ctest --test-dir build-sanitize --output-on-failure
```
