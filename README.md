# workload-runner

A C++20 Linux process runner, developed in small, working checkpoints.

The first milestone launches a program directly, preserves its exit status, and
captures stdout and stderr with bounded retained output. Later milestones will
add deadlines, descendant cleanup, resource limits and selected isolation.

This is separate from compute-job-ledger: the ledger assigns and records work;
this project executes it. It is also separate from market-data-platform's
ingestion, storage, replication and recovery work.

## Build

Use Linux (or Ubuntu in WSL), a C++20 compiler, CMake 3.20+, and Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run

```sh
./build/workload-runner -- /usr/bin/printf 'hello\n'
./build/workload-runner --output-limit 1024 -- /usr/bin/printf '%s' 'literal argument'
```

The CLI emits a JSON result with termination status and separate stdout/stderr
captures. Captured data is base64 so NUL and non-UTF-8 bytes remain lossless.
For example, `hello\n` is `aGVsbG8K`. Each stream reports bytes seen, bytes
retained and whether the retained prefix was truncated. The limit is per stream,
not combined. Its default is 64 KiB; the CLI permits 0 through 64 MiB.

The CLI returns the child's exit code, or `128 + signal` (capped at 255) for a
signal. Usage errors return 2; runner failures return 125 and print diagnostics
on stderr without a result. A child can also exit 2 or 125: successful execution
is distinguished by the JSON result. A missing executable is a runner failure;
a successfully launched program exiting 127 produces a normal result.

Programs are executed without an implicit shell. Arguments after `--` are passed
literally. The child inherits the working directory and environment, and receives
EOF on stdin. Invoke a shell explicitly only when that is the workload you want.

There is no timeout or descendant cleanup yet. A nonterminating child or a
descendant keeping an output pipe open can keep the runner waiting. This first
milestone is intended for controlled, terminating programs, not hostile code.

## Roadmap

1. Process launch and exit status.
2. Concurrent output capture with a retention limit per stream.
3. CLI with structured results and execution regression tests.
4. Timeouts and complete workload cleanup.
5. cgroup v2 CPU, memory and process limits.
6. Selected namespaces and explicit isolation tests.

Only implemented features belong in usage examples. Milestone numbers describe
scope, not a claim that later features already exist.
