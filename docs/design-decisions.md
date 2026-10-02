# Design decisions

| Choice | Reason | Cost |
|---|---|---|
| One worker, one reader per TUN | Simple ownership, stable FIFO processing, no concurrent writes from workers | Lower throughput ceiling; two readers can interleave |
| One bounded queue | Makes the queue-capacity experiment interpretable | Does not isolate flows or prioritize ICMP |
| Drop-new and wait policies | Compare userspace loss against upstream backpressure | Wait shifts buffering/loss into kernel queues |
| Exclusive, nonpersistent TUN per endpoint namespace | Demonstrates a path that cannot bypass RouteLab | Endpoint routes vanish when daemon closes TUN |
| Checked `ip` argv calls during setup | No shell interpolation; concise address/link setup | Requires `iproute2`, transient partially configured TUN on failure |
| Byte-wise IPv4 parser | Avoids unaligned casts and host-order mistakes | Supports only the documented fixed header subset |
| Reject destination rewrites | A one-way address edit breaks UDP/TCP pseudoheader checksums and return traffic | No NAT demonstration |
| Static longest prefix routes | Easy to test `/0`, `/32`, overlap and no-route | No dynamic control plane |
| Base-two latency buckets | Small, dependency-free internal telemetry | Coarse lower-bound percentiles |
| Generated ICMP uses explicit router IP and policy return route | Deterministic source and path; no host networking dependency | Config must provide a reachable router IP |

IPv4 fragmentation is unsupported. An oversize datagram generates ICMP type 3 code 4 with egress MTU even when DF is clear; that is a deliberate lab simplification rather than general RFC-compliant fragmentation behavior. For an application needing IP option handling, multi-worker parallelism, high-rate control traffic, or network security, the design would need substantial extension and revalidation.
The parser rejects multicast and limited broadcast by address class, but does not infer subnet-directed broadcast addresses from routes or interface netmasks. Thus the ICMP suppression rules are only a subset of RFC 1812. This is one reason the daemon must not be deployed as a general router.
