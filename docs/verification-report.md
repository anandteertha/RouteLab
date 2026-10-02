# Verification report — 2026-10-02

## Starting point and environment

The worktree was clean at `bc23af9bcdad496701464b89f428074e310980d8` (`main`, tracking `origin/main`). No applicable `AGENTS.md` was found in the workspace search. The baseline Debug CMake build failed at the incomplete `ControlServer` unique pointer type and undeclared `ntohs`; the queue assignment and nonmovable TUN would have been subsequent errors. All source, CMake, existing scripts and documents were inspected before implementation.

Verification used Ubuntu on WSL2, Linux `6.6.87.2-microsoft-standard-WSL2`, GCC 13.3.0, CMake 3.28.3, Python 3, `iproute2`, ping, tcpdump, and Windows Doxygen 1.16.1. The privileged tests ran as WSL root with working `/dev/net/tun` and network namespace support. Results may differ on another kernel, VM or host CPU.

## Checks actually run

| Check | Outcome |
|---|---|
| Debug CMake with `ROUTELAB_WERROR=ON` | Build succeeded |
| Release CMake with `ROUTELAB_WERROR=ON` | Build succeeded |
| CTest Debug and Release | Unit suite passed in both |
| ASan/UBSan Debug build and CTest with leak detection | Passed |
| ASan/UBSan privileged namespace lab | Passed, including MTU ICMP and idle shutdown |
| TSan Debug build | Built; CTest process failed before test code with `FATAL: ThreadSanitizer: unexpected memory mapping` on WSL2. No race-free claim is made. |
| Privileged namespace lab, repeated | Passed bidirectional ping/UDP, TTL and no-route ICMP, MTU code 4, filter, counters, no-bypass-after-stop and stalled-client idle shutdown; repeated cleanup/start succeeded |
| TUN captures | [A](../results/integration/a.pcap) and [B](../results/integration/b.pcap) captured; A shows UDP, time exceeded, fragmentation needed with MTU 1200, and network unreachable. |
| Controlled UDP sweep | 18 two-second trials saved as [CSV](../results/queue-sweep/trials.csv), raw JSON, [metadata](../results/queue-sweep/metadata.json), logs and [plots](../results/plots). This run inserted a 1000 microsecond service delay. |
| Doxygen | `doxygen Doxyfile` generated API HTML with zero warnings in `build/doxygen-warnings.log`. |

Representative reproduction on Linux:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DROUTELAB_WERROR=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
sudo bash tests/netns/run.sh
sudo ROUTELAB_CAPTURE_DIR="$PWD/results/new-capture" bash tests/netns/run.sh
sudo python3 tests/netns/bench.py sweep --output results/new-sweep
python3 tests/netns/plot.py results/new-sweep/trials.csv --output results/new-plots
doxygen Doxyfile
```

Build Release separately with `-DCMAKE_BUILD_TYPE=Release`. For sanitizers, configure separate build directories with `CXXFLAGS=-fsanitize=address,undefined` or `CXXFLAGS=-fsanitize=thread`, then build and run CTest; ASan and TSan must not be combined. The existing capture directory is intentionally protected from overwrite, so use a fresh capture path.

## Confirmed defects and changes

- Replaced assignment of mutex-owning queues with one `unique_ptr` queue constructed at startup. Closing it wakes blocked readers and worker, discards queued packets and accounts for shutdown loss.
- Made `TunDevice` movable through its `UniqueFd`, moved `Pipeline` construction/destruction out of the header to complete the control-server type, and declared system headers explicitly.
- Replaced unchecked header casts with bounds-checked IPv4 byte parsing; validated version, IHL, exact total length, checksum, address classes and fragments. Options and fragments have distinct counters.
- Decremented TTL and recomputed IP checksum in explicit network byte order. Removed destination rewriting from policy and reject rewrite configs.
- Added static longest-prefix selection with canonical prefix checks, duplicate-route rejection and no-route behavior. Added ICMP time exceeded, network unreachable and fragmentation needed with correct checksums/quotation, return routing, basic suppression and rate limiting.
- Replaced wall-clock elapsed timings with monotonic timestamps and renamed the coarse `HdrHistogram` to `Log2Histogram`, documenting bucket lower-bound percentiles and metric boundaries.
- Made TUN setup failures fatal; opening in the endpoint namespace is restored before threading. Address/link setup uses checked argument-vector `ip` execution instead of a composed shell command. The lab now forces all endpoint traffic through daemon-owned TUN descriptors.
- Replaced blocking control accept/read with bounded nonblocking polls, exclusive bind and owned-path cleanup. Writes use `MSG_NOSIGNAL`; TUN EAGAIN, zero and short writes are retried or counted as failures within bounded polls.
- Hardened config validation against wrong types, numeric overflow, unknown/duplicate keys, invalid prefixes, duplicate interfaces, and excessive JSON nesting. Added CTest units, parser random-input tests, and a controlled queue experiment.

## Remaining limits and gaps

This is an educational fixed-header, unfragmented IPv4 router. It does not implement options, fragment forwarding/reassembly, IPv6, NAT, dynamic routes, ARP/Ethernet bridging or a production security model. It reports fragmentation needed for oversize packets even when DF is clear instead of fragmenting. Suppression covers invalid/multicast/limited-broadcast address classes and ICMP errors, but does not infer subnet-directed broadcasts from network masks or recognize an L2 broadcast on TUN. Thus it is not fully RFC 1812 conformant. One worker limits throughput; flow stats cap new tuples at 1024 per shard and expose overflow. The control response is one request per connection and does not support reload. Kernel TUN queues and application sockets can still buffer/drop outside the userspace queue.

ThreadSanitizer could not execute on this WSL2 kernel/runtime mapping. No natural-service-delay-zero performance sweep was recorded; the provided controlled measurements only support conclusions under the labeled delay. The bench uses two repetitions and cannot rule out host scheduling variation. Additional coverage would include broader protocol fuzzing, deterministic partial-startup fault injection, directed-broadcast cases, long-duration service measurements and TSan on a compatible native Linux or VM runtime.
