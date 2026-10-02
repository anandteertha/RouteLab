# Study RouteLab in five stages

Make each change on a disposable branch or restore the file before advancing. The lab script requires root and deletes only namespaces it created.

## 1. Trace the topology

- **Predict:** Which component creates `rla`, and what happens to it when the daemon exits?
- **Read:** `tests/netns/run.sh`, `src/net/tun.cpp`, `src/pipeline/pipeline.cpp` startup.
- **Modify:** Change the A route to point at a different interface in a disposable copy of the script.
- **Observe:** A-to-B ping fails; with the correct route it succeeds and fails again after daemon stop.
- **Checkpoint:** Draw the exact kernel-to-daemon-to-kernel path with namespace labels.
- **Curveball:** Why does a `/32` interface address still permit a route to the remote `/32`?

## 2. Validate bytes

- **Predict:** Will an IPv4 packet with a correct checksum and 4 extra trailing bytes forward?
- **Read:** `src/net/ip4.cpp`, `src/net/checksum.cpp`, `tests/unit.cpp`.
- **Modify:** Add a unit case for an illegal IHL value 4.
- **Observe:** The parser returns `ihl`; it rejects trailing bytes with `length`.
- **Checkpoint:** Hand-calculate the checksum word containing TTL and protocol before and after decrement.
- **Curveball:** Why is a C++ `reinterpret_cast<Ip4Hdr*>` unsafe on an arbitrary TUN byte buffer?

## 3. Follow a policy decision

- **Predict:** Which route wins when `/0`, `/16`, and `/32` match?
- **Read:** `src/net/flow.cpp`, `src/policy/policy.cpp`, `src/config/config.cpp`.
- **Modify:** Add a `/24` route in a unit test and assert its selection.
- **Observe:** The most specific prefix wins; a duplicate exact prefix makes load fail.
- **Checkpoint:** Explain why destination rewriting is rejected.
- **Curveball:** Could changing only the IPv4 header checksum repair a UDP destination rewrite?

## 4. Cause and explain an ICMP error

- **Predict:** What happens to a TTL=1 probe with and without a route back to its source?
- **Read:** `Pipeline::SendError`, `MakeIcmpError`, and the TTL/no-route integration assertions.
- **Modify:** Temporarily remove A's router-IP route in a disposable script run.
- **Observe:** The kernel can discard the otherwise valid error due to return-path validation; restore the route and ping reports time exceeded.
- **Checkpoint:** Identify the quoted bytes and both checksums in the generated packet.
- **Curveball:** Why should one ICMP error not trigger another error?

## 5. Measure overload

- **Predict:** For 1800 offered packets/s and about 800 serviced packets/s, which capacity will increase sustainable throughput?
- **Read:** `bounded_queue.h`, `bench.py`, `plot.py`, and [experiments](experiments.md).
- **Modify:** Run a short sweep with capacities 8 and 64, then compare `drop_new` with `wait` in separate runs.
- **Observe:** `drop_new` counts userspace full-queue losses. `wait` can relocate buffering/loss upstream. Larger capacity mainly raises p99 under persistent overload.
- **Checkpoint:** State the timestamp boundaries and distinguish successful sends from deliveries.
- **Curveball:** Why can a two-second trial with a bigger queue show more delivery near capacity without proving a higher long-run service rate?

## Solutions

1. `TUNSETIFF` creates an interface in the current namespace; the daemon-owned descriptor keeps it alive. A route can target an interface without its destination falling inside the interface address prefix.
2. The parser requires exact total length and IHL 5. A struct cast can violate alignment, bounds and byte-order assumptions. The TTL/protocol word changes by `0x0100` when TTL decreases by one; full recomputation avoids host-order mistakes.
3. `/32` wins. UDP/TCP checksums include IP addresses in their pseudoheader, and the reply needs a mapping, so only the IP header checksum is insufficient.
4. ICMP quotes the original 20-byte header plus up to eight payload bytes. It has an ICMP checksum and an outer IPv4 checksum. Error-on-error suppression avoids loops and storms.
5. No queue changes the worker's service capacity. Finite queues can absorb a transient backlog during a short trial; sustained excess load eventually fills any fixed queue. Benchmark sender and receiver use the same kernel monotonic clock, while RouteLab's internal timestamp starts only after its TUN read.
