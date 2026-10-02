# RouteLab interview notes

## Introductions

**30 seconds.** I built RouteLab, an educational C++20 userspace IPv4 router for Linux. It owns TUN descriptors in two isolated network namespaces, validates and forwards packets through a bounded queue, generates limited ICMP errors, and exposes counters. A privileged lab proves bidirectional ping and UDP work only while the daemon runs. I used a controlled UDP sweep to show when a larger queue improves short-trial delivery and when it mostly increases tail latency.

**Two minutes.** The setup thread enters each endpoint namespace, opens an exclusive TUN, restores its original namespace and then starts one reader per interface plus one forwarding worker. Each reader copies a complete IP datagram into an owned packet and enqueues it. The worker checks IPv4 version, 20-byte header, total length, checksum, fragments and addresses; applies a destination filter and longest prefix route; handles TTL and MTU; then updates the IPv4 checksum and writes the entire packet to the chosen TUN. A separate control thread reports atomic counters and approximate log2 histograms. Closing the queue wakes blocked readers and discards queued packets, while bounded polls let threads join. In the WSL2 controlled experiment with a 1000 microsecond worker delay, 8/64/256 packet queues all delivered 400 pps without loss. At 1800 offered pps they delivered roughly 790–810 pps across capacities, while mean p99 rose from about 13 ms to 343 ms. This is a scoped teaching implementation: no fragmentation, options, NAT, IPv6 or production routing protocols.

## Technical questions and answers

1. **Why TUN?** It supplies IP datagrams directly; no Ethernet header or ARP is needed.
2. **Why two namespaces?** They isolate endpoint interfaces/routes so traffic cannot use a host shortcut.
3. **What proves the router path?** Both directions work with the daemon, counters rise, and traffic fails after its TUN descriptors close.
4. **How is a TUN tied to a namespace?** `TUNSETIFF` occurs after `setns`; the open descriptor retains that association after restoring the original namespace.
5. **What does `IFF_NO_PI` do?** It omits the four-byte TUN packet-info prefix, so byte zero is the IPv4 header.
6. **Why `/32` endpoint addresses?** They avoid an incidental connected route to the other endpoint; explicit routes describe the path.
7. **How is IPv4 parsed safely?** Byte offsets and length checks precede every field read; no cast of an arbitrary byte buffer to a struct.
8. **What is IHL?** Header length in four-byte words; this implementation accepts only value 5.
9. **What if total length is smaller or larger than read size?** The packet is rejected, including trailing bytes.
10. **How is the checksum verified?** One's-complement sum over the header, including checksum, must return zero after complement.
11. **Why does TTL change the checksum?** TTL is in the IP header, so the header checksum must be recomputed.
12. **Does UDP checksum change?** No; the addresses and UDP bytes are unchanged. A rewrite would require pseudoheader repair.
13. **What is longest prefix matching?** Choose the route with most fixed destination bits; `/32` wins over `/0`.
14. **How are duplicate routes handled?** Identical canonical prefixes fail policy load deterministically.
15. **What happens without a route?** The original is dropped and ICMP network unreachable is attempted through a return route.
16. **What happens at TTL 1?** The original is dropped and rate-limited ICMP time exceeded is attempted.
17. **What happens above MTU?** The original is dropped; type 3 code 4 reports the egress MTU. Fragmentation is unsupported.
18. **When is ICMP suppressed?** For malformed input, invalid, multicast, and limited-broadcast addresses, ICMP errors, missing return route, or rate limit.
19. **What does queue capacity count?** Owned packets in the userspace FIFO, not bytes or kernel backlog.
20. **How do queue policies differ?** `drop_new` rejects arrivals on a full queue; `wait` blocks a reader until space or shutdown.
21. **Where can loss move under `wait`?** Into the kernel TUN queue or sender socket path as readers stop draining.
22. **Can packets reorder?** Two ingress readers can interleave at enqueue; one worker preserves FIFO order after insertion.
23. **What does shutdown do to queued packets?** It discards them, counts them, wakes blocked operations and joins threads.
24. **What exactly is measured internally?** Post-TUN-read to worker pop, and post-TUN-read to complete TUN write.
25. **Are control histogram p99 values exact?** No; they are lower bounds of power-of-two buckets. Benchmark sample p99 is exact nearest rank.
26. **Why a monotonic clock?** Elapsed time is unaffected by wall-clock adjustments and can be compared across processes on this kernel.

## Eight curveballs

1. **A packet is IPv4 but has options.** Reject with `drop_options`; do not parse transport at offset 20.
2. **DF is clear and packet exceeds MTU.** RouteLab still drops and reports code 4; general fragmentation is outside its subset.
3. **A sender gets `sendto` success but receiver sees nothing.** Success only means accepted locally; inspect TUN/queue/filter/route counters and receiver sequence records.
4. **A large queue appears to boost throughput at 900 pps.** A finite 2 second trial can absorb bursts/backlog; repeat longer trials before claiming higher sustainable service.
5. **The control socket client sends no newline.** Its nonblocking read is polled; shutdown remains bounded.
6. **A prior process owns the control path.** Bind fails; RouteLab does not unlink someone else's socket.
7. **A parser receives random short bytes.** It returns a parse status without dereferencing beyond the supplied length; deterministic random tests and ASan check this.
8. **A missing `router_ip` is configured.** Forwarding can work, but generated ICMP is suppressed because it lacks a source address.

## Tradeoffs, debugging and honest limits

The one-worker design makes packet ownership and ordering clear, but limits throughput. A multi-worker design would require flow-affinity or explicit ordering semantics. `wait` bounds userspace memory but can hide backlog in the kernel. Checked `ip` argument vectors avoid shell interpolation while still depending on `iproute2` during setup. For a failed ping, first inspect endpoint routes (`ip -n ... route`), TUN link counters, then `stats` and `drops`; check TTL/MTU and read/write errors before chasing application behavior. For a shutdown hang, inspect whether the control client and TUN waits are bounded and whether queue close woke producers.

Supported resume description: **Built and tested a C++20 Linux userspace IPv4 router across isolated TUN namespaces, with static longest prefix forwarding, TTL/ICMP handling, bounded queues, control metrics, and a reproducible UDP queue-capacity experiment.** The measured results are specific to a WSL2 run with an artificial service delay; do not present them as production throughput.
