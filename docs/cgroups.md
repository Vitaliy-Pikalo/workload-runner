# Resource-control milestone: prerequisites first

The first increment is a read-only cgroup-v2 inspection command. It must report
the filesystem type, available controllers, enabled child controllers and group
type from an explicitly selected directory. It must distinguish missing files,
malformed metadata and an ordinary directory from actual cgroup v2.

Inspection is not proof of delegation or permission to run workloads. The runner
must not automatically enable controllers, move host processes or change ownership.
Resource enforcement remains unimplemented until child placement before execution,
limits, event reporting and teardown have real kernel integration tests.

## Planned checkpoints for the larger resource-control milestone

1. Inspection contract and boundaries.
2. Metadata inspection API and controlled filesystem fixtures.
3. CLI integration and real-host inspection.
4. Inspection walkthrough and environment evidence.
5. Delegated subtree validation.
6. Per-workload group ownership and lifetime.
7. Partial setup failure cleanup.
8. Placement before user code can execute.
9. Placement failure propagation.
10. Memory-limit configuration.
11. Memory-event reporting.
12. Controlled allocation-pressure integration test.
13. Process-limit configuration.
14. Controlled process-limit integration test.
15. CPU-bandwidth configuration.
16. CPU accounting.
17. Controlled CPU-pressure experiment.
18. Cgroup-backed termination.
19. Empty-group verification and teardown.
20. CLI result integration and final walkthrough.

These are useful candidate checkpoints, not a fixed commit quota. Today's narrow
scope is checkpoints 1-4; later increments depend on actual delegation support.

## Reading the inspection result

`available` lists controllers this directory can enable for children.
`enabled_for_children` reads the current subtree-control setting. Neither is a
statement about the caller's authorization to change it. An empty enabled list is
valid. A hierarchy root has no cgroup.type; the inspector identifies that special
case at a real cgroup2 filesystem boundary and reports `type=root`.

Metadata fixtures exercise malformed, duplicate, missing and empty values, and
prove a plain directory with convincing filenames does not become a cgroup.
These are parser tests, not resource-enforcement tests. The CLI fixture also checks
that inspection leaves its input files unchanged.

## Environment observed December 9, 2026

Ubuntu WSL reported cgroup2fs with available controllers cpuset, cpu, io, memory,
hugetlb, pids and rdma. The hierarchy had cpu, memory and pids enabled for children.
The current process belonged to `/init.scope` and ran as root. This is not evidence
of an ordinary user's delegated subtree. No host processes or controller settings
were changed. Future resource tests must use an explicitly owned, disposable
subtree rather than treating access to the hierarchy root as delegation.

Reference: https://docs.kernel.org/admin-guide/cgroup-v2.html

## Next exercise

Compare inspection of the hierarchy root and `/init.scope`. Explain why available
and enabled controllers differ, and why a successful read cannot prove write
authorization. Next implement explicit delegation checks before creating a group.
