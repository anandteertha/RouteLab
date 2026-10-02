# RouteLab

RouteLab is an educational Linux userspace IPv4 router. It reads complete IP datagrams from TUN devices in two isolated network namespaces, applies static destination filters and longest prefix routes, decrements TTL, and writes the datagrams to the selected TUN. A UNIX socket exposes counters. It deliberately supports only unfragmented IPv4 with a 20 byte header. It is neither a production router nor a network operating system.

```text
namespace rl_lab_a                         RouteLab process                         namespace rl_lab_b
ping/UDP -> kernel -> rla TUN fd -> bounded packet queue -> IPv4/policy/TTL -> rlb TUN fd -> kernel -> ping/UDP
ping/UDP <- kernel <- rla TUN fd <- bounded packet queue <- IPv4/policy/TTL <- rlb TUN fd <- kernel <- ping/UDP
```

The daemon opens each TUN while temporarily in its endpoint namespace, restores its original namespace before starting threads, and keeps the descriptors. `IFF_TUN|IFF_NO_PI` means each read is one IPv4 datagram without an Ethernet or packet-info header. Each endpoint has a `/32` address and an explicit route over its TUN to the other endpoint. There is no veth or host forwarding path. The test verifies that communication fails after daemon exit.

## Prerequisites and quick start

Use Linux with network namespaces, `/dev/net/tun`, `iproute2`, Python 3, `ping`, CMake 3.20+, and a C++20 compiler. The daemon and lab scripts need root or equivalent `CAP_NET_ADMIN` plus access to TUN and namespace operations. WSL2 may work when these kernel features are enabled; WSL1 does not provide this Linux topology. A conventional VM is the most predictable environment.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DROUTELAB_WERROR=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
sudo bash tests/netns/run.sh
```

The lab script creates `rl_lab_a` and `rl_lab_b`, runs its own daemon, checks bidirectional ping and UDP, TTL expiry, no-route/MTU ICMP, filtering and counters, stops the daemon, then checks that the path fails. It prints `PASS` only after the assertions. It refuses pre-existing namespace names and cleans up only resources it created. `ip -n rl_lab_a -s link show rla` and the control `stats` response provide interface and daemon counters. To retain TUN packet captures when `tcpdump` is installed, run `sudo ROUTELAB_CAPTURE_DIR="$PWD/results/integration" bash tests/netns/run.sh`; the script refuses to overwrite existing capture files. A verified capture pair is in [results/integration](results/integration).

For a manual daemon, use a JSON file with TUNs, `routes`, optional destination `filters`, `queue_capacity`, `queue_policy` (`drop_new` or `wait`), optional `service_delay_us`, and `control_socket_path`. Each TUN may specify `netns`, `addr`, `router_ip` for generated ICMP, and `mtu`. The namespace must already exist. The daemon configures address, MTU and link state using checked `ip` argument vectors before it starts worker threads. `next_hop` and `rewrites` are rejected. One reader runs per TUN and one forwarding worker preserves queue order; legacy thread count fields must be 1. See [config](docs/config.md).

The control socket accepts one newline terminated command per connection: `stats`, `drops`, `hist`, `flows`, or `routes`. Set `ROUTELAB_LOG_LEVEL` to `info` (default), `warn`, `error`, or `off` before starting the daemon. Logging remains outside the packet hot path. To query the socket:

```bash
python3 - <<'PY'
import socket
s = socket.socket(socket.AF_UNIX)
s.connect('/path/from/control_socket_path')
s.sendall(b'stats\n')
print(s.recv(8192).decode())
PY
```

## Tests and queue experiment

```bash
sudo python3 tests/netns/bench.py sweep --output results/queue-sweep
python3 tests/netns/plot.py results/queue-sweep/trials.csv --output results/plots
```

The benchmark needs `matplotlib` only for plots. Its default sweep tests 8/64/256 packet queues at 400/900/1800 offered packets/s, with two 3 second trials after a 0.5 second warmup and a labeled 1000 microsecond service delay. Raw JSON, CSV, and environment metadata are retained. Set `--delay-us 0` for natural throughput; measure its service capacity before choosing load points. See [experiments](docs/experiments.md).

## Scope and limitations

RouteLab rejects IPv4 options, fragments, malformed lengths and checksums, invalid addresses, and packets above egress MTU. Trailing bytes beyond IPv4 total length are rejected. Oversize packets receive ICMP destination unreachable code 4; fragmentation is unsupported even when DF is clear. No ARP, Ethernet, IPv6, NAT, dynamic routing, or kernel route integration is implemented. ICMP errors are rate limited to ten per second per process and suppressed for ICMP errors and invalid, multicast, and limited-broadcast addresses. Queue capacity is in packets; `wait` can shift buffering or loss into the kernel TUN queue. Shutdown discards queued packets and bounds waits on poll/write retries. Histograms use power-of-two buckets and report lower bucket bounds, not exact percentiles. The internal ingress-to-egress metric is not network end-to-end latency.

If the lab fails, check `ip netns list`, `/dev/net/tun`, effective privileges, `ip` availability, and daemon stderr. Namespaces must be absent before starting. See [testing](docs/testing.md) and [verification report](docs/verification-report.md).

Start reading [architecture](docs/architecture.md), [theory](theory.md), then [learning guide](docs/learning-guide.md). [Interview notes](interview.md) cover design tradeoffs and honest limitations.

When Doxygen is installed, `doxygen Doxyfile` generates API pages at `build/api/html/index.html` and writes warnings to `build/doxygen-warnings.log`.
