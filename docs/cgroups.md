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
