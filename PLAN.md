# RouteLab completion plan

1. **Establish baseline.** Read code and docs, reproduce compiler failures, identify available Linux facilities. Acceptance: findings recorded in verification report.
2. **Correct router core.** Validate configuration and IPv4, implement TTL/checksum/MTU/routing/ICMP, remove unsafe rewriting. Acceptance: focused CTest cases pass.
3. **Make lifecycle and lab real.** Own TUN descriptors in endpoint namespaces, bound queues and shutdown, implement a strict two namespace integration script. Acceptance: bidirectional packet tests and stop test where privileges permit.
4. **Measure and teach.** Add UDP load tools, sweeps, plotting, and documentation tied to code. Acceptance: commands are reproducible, measured results clearly separated from unavailable results.
5. **Audit and deliver.** Run Debug/Release, sanitizers, CTest, integration, documentation checks; record exact outcomes and push committed changes.

## Completion audit

- Milestones 1–4 completed with the controlled WSL2 dataset and linked raw artifacts.
- Milestone 5 verified with Debug/Release warning-clean builds, CTest, ASan/UBSan unit and privileged tests, repeated namespace cleanup, packet captures, plots, and zero Doxygen warnings.
- ThreadSanitizer built but could not start on this WSL2 runtime (`unexpected memory mapping`); the verification report records the limitation. Natural-performance benchmarking remains a separate future measurement.
