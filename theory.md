# RouteLab networking theory

## Follow one packet

An application in `rl_lab_a` sends a 256-byte UDP payload to `10.20.0.2`. Its namespace has local address `10.10.0.2/32` on `rla` and a route for `10.20.0.2/32` through `rla`. A network namespace supplies a separate routing table, interfaces and socket space, so the destination is not locally reachable or routed through the host. The kernel builds an IPv4 packet and writes it to the TUN device. TUN is a layer 3 virtual device; a read returns an IP datagram. TAP would deliver Ethernet frames and require layer 2 concerns such as MAC addresses and ARP. `IFF_NO_PI` removes the optional TUN packet-info prefix. This lab has no Ethernet link between endpoints and needs no ARP.

```text
A sendto -> A route -> A TUN -> RouteLab read -> queue -> parse -> route -> TTL-- -> checksum
         -> RouteLab write B TUN -> B IPv4 input -> B UDP socket -> recvfrom
```

The A reader timestamps and copies the datagram into an owned `Packet`. The bounded queue accepts or drops it according to policy. One worker validates the 20-byte IPv4 header: high nibble 4, IHL 5 words, total length equal to bytes read, correct header checksum, supported address class and no fragmentation bits except DF. Options and fragments get distinct counts. The packet is looked up by destination using longest prefix. A `/32` endpoint route beats a `/0` default because 32 fixed destination bits are more specific than zero. Identical prefixes are rejected at startup rather than depending on sorting order.

For a valid packet with TTL 64, the worker changes it to 63, clears the header checksum bytes, sums the 20 header bytes as 16-bit network-order words with end-around carry, complements the sum, and writes the two resulting bytes in network order. Verification sums the header including that checksum and expects zero after complement. IPv4 transport payload and UDP checksum remain untouched because source and destination addresses did not change. A destination rewrite would alter the UDP/TCP pseudoheader and require checksum repair and a reverse-path mapping; RouteLab rejects rewrites.

The B TUN descriptor was opened while the setup thread was in B's namespace. The descriptor continues to inject into B after the thread returns to its original namespace. A successful full write gives the packet to B's kernel, which delivers it to its UDP socket. The reply follows B's explicit route over `rlb` and returns through the same worker to A. The endpoint namespaces have no shared veth or host route, so daemon termination destroys the TUNs and removes the only packet path.

## TTL, MTU and ICMP

IPv4 TTL prevents forwarding loops. When TTL is 1, RouteLab drops the original and constructs ICMP time exceeded (type 11, code 0), with an IPv4 header addressed back to the original source. The ICMP payload contains the original 20-byte IP header and up to eight original payload bytes, sufficient to identify common transport ports. The source IP is `router_ip` configured for the ingress side. A return route through policy is required. A no-route destination produces type 3 code 0. A packet larger than the selected TUN's MTU produces type 3 code 4 and includes the next-hop MTU. RouteLab never fragments, including when DF is clear; this is a documented subset limitation. It avoids errors in response to other ICMP errors and invalid, multicast, and limited-broadcast addresses and limits attempts to ten per second. For example, if A sends a 1501-byte datagram toward a 1500-byte TUN, the worker drops it and quotes the original header in a code 4 response with MTU 1500.

## Control plane, data plane and concurrency

The static route and filter configuration is the control plane; it is compiled once at startup. The TUN readers, bounded FIFO, one worker and TUN writes are the data plane. A separate UNIX socket thread observes atomic counters, lock protected flow shards and coarse latency histograms. It does not mutate policy while packets are in flight. Each packet owns its vector after the reader copy and moves through the queue. Two ingress readers can interleave at enqueue; one worker preserves queue order after that.

The queue capacity is a number of packets, not bytes. With 256-byte UDP payloads, a 64-packet userspace queue holds roughly 16 KiB of UDP payload plus IP/UDP headers and C++ object overhead. `drop_new` counts a rejected arrival. `wait` blocks the reader, which may cause the endpoint's kernel TUN queue to absorb packets and eventually apply its own backpressure or drops. RouteLab's queue counter alone cannot account for every loss in the whole system.

## Queueing and measurement

Suppose the worker serves 800 packets/s and the sender sustains 1800 packets/s. Backlog grows at roughly 1000 packets/s until full. A 256-packet queue fills in roughly 0.256 s if it starts empty; an 8-packet queue fills in roughly 0.008 s. Once full, neither queue changes the worker's 800 packets/s long-run service limit. An extra 248 packets can instead add approximately `248 / 800 = 0.31 s` of waiting for packets near the tail. Short bursts or near-capacity arrivals can still benefit from the larger queue because backlog may drain between bursts. These are simple deterministic approximations; packet arrival and service times vary under Linux scheduling.

RouteLab records `steady_clock` immediately after its TUN read and measures queue residence to worker pop and internal ingress-to-egress to successful TUN write. The latter includes its queue but excludes application/kernel work before the read and after the write, so it is not network end-to-end latency. The benchmark places timestamps immediately before sender `sendto` and after receiver `recvfrom`, using a shared `time.monotonic_ns()` clock on the same kernel. These are one-way application process boundaries, not wire timestamps. Sequence numbers separate successful sends, delivered packets, duplicates and reordering. The internal log2 histogram reports bucket lower bounds: a displayed 262144 ns p99 means that rank landed somewhere in the `[262144, 524288)` ns bucket, not exactly at 262144 ns. The benchmark computes exact nearest-rank sample quantiles from raw data.
