# Testing

| Check | Command | Expected evidence | Verified 2026-10-02 |
|---|---|---|---|
| Debug warnings and unit tests | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DROUTELAB_WERROR=ON && cmake --build build -j && ctest --test-dir build --output-on-failure` | CTest unit pass | Yes, WSL2 Ubuntu/GCC |
| Privileged router path | `sudo bash tests/netns/run.sh` | Bidirectional ping, UDP, TTL/no-route ICMP, filter counts, failure after stop | Yes, WSL2 root |
| Queue sweep | `sudo python3 tests/netns/bench.py sweep --output results/queue-sweep` | CSV, raw JSON, metadata, logs | Yes, 18 controlled trials with explicit options in metadata |
| Plotting | `python3 tests/netns/plot.py results/queue-sweep/trials.csv --output results/plots` | Four PNGs | Yes, after installing matplotlib |

The unit binary checks fixed IPv4 checksum and wire order, malformed version/length/options/fragments, TTL updates, ICMP quotation/checksum/suppression and MTU field, longest prefix/duplicate route behavior, queue drop/close/wake, invalid configuration, and 10,000 deterministic random parse inputs. It uses assertions even in Release. CTest does not invoke privileged integration automatically.

The integration test creates its own two namespaces, sets `/32` TUN addresses and routes, starts the daemon, waits for the control socket, sends traffic, queries counters, and stops the daemon. It cleans partial startup and refuses conflicting names. The endpoint kernels have no direct link to each other; passing after-stop failure tests the RouteLab path. Interface `ip -s` counters are printed. With `ROUTELAB_CAPTURE_DIR`, tcpdump records both TUN interfaces. The [verified A-side capture](../results/integration/a.pcap) includes UDP delivery, an ICMP time exceeded, a fragmentation-needed error (MTU 1200), and an ICMP network unreachable; the [B-side capture](../results/integration/b.pcap) shows the routed packets arriving and replies leaving.

Sanitizers should be run separately:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DROUTELAB_WERROR=ON -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer' -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=address,undefined'
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DROUTELAB_WERROR=ON -DCMAKE_CXX_FLAGS='-fsanitize=thread -fno-omit-frame-pointer' -DCMAKE_EXE_LINKER_FLAGS='-fsanitize=thread'
cmake --build build-tsan -j
ctest --test-dir build-tsan --output-on-failure
```

`TSan` can fail before running tests on some WSL memory mappings. Such a runtime failure is not a pass. See [verification report](verification-report.md) for actual outcomes and gaps. Additional needed tests include packet capture assertions for generated ICMP, deterministic MTU integration, repeated partial startup failures, idle/overloaded shutdown timing, and stronger parser fuzzing under sanitizers.
