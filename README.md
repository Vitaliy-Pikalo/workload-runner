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

## Roadmap

1. Process launch and exit status.
2. Concurrent output capture with a retention limit per stream.
3. CLI with structured results and execution regression tests.
4. Timeouts and complete workload cleanup.
5. cgroup v2 CPU, memory and process limits.
6. Selected namespaces and explicit isolation tests.

Only implemented features belong in usage examples. Milestone numbers describe
scope, not a claim that later features already exist.
