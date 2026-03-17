# Testing (planned)

RouteLab’s correctness testing is designed to be reproducible on a Linux host using:
- Linux network namespaces
- `iproute2` for topology setup
- `tcpdump`/pcaps for packet-level assertions

## Integration tests

We’ll provide scripts under `tests/netns/` that:
- Create namespaces and veth links
- Configure IPs/routes
- Start `routelabd` pinned to a dedicated namespace or the root namespace (depending on topology)
- Generate traffic (ping/udp) and verify:
  - forwarding works
  - filter drops occur with correct drop reason counters
  - rewrite rules alter destination as expected

## Debug workflow

When an integration test fails:
- Capture pcap on ingress and egress points.
- Dump runtime state via control socket:
  - current rules
  - counters
  - recent drop reasons

## Performance regression checks (future)

We’ll add an optional benchmark harness to replay pcaps through the pipeline and track:
- throughput (pps)
- p99 latency
- CPU usage / syscall breakdown
