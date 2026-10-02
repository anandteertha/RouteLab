# Configuration

RouteLab reads one JSON file at startup; there is no reload. The integration script writes a working example at run time. All route prefixes must be canonical (`10.2.0.0/16`, not `10.2.1.2/16`). Duplicate prefixes, invalid output TUN names, unsupported next hops, and rewrites fail startup. A missing route yields ICMP network unreachable when a return route exists.

```json
{
  "tuns": [
    {"name":"rla", "netns":"rl_lab_a", "addr":"10.10.0.2/32", "router_ip":"10.10.0.1", "mtu":1500},
    {"name":"rlb", "netns":"rl_lab_b", "addr":"10.20.0.2/32", "router_ip":"10.20.0.1", "mtu":1500}
  ],
  "routes": [
    {"dst_cidr":"10.10.0.2/32", "out_tun":"rla"},
    {"dst_cidr":"10.20.0.2/32", "out_tun":"rlb"}
  ],
  "filters": [{"match_dst_cidr":"203.0.113.2/32", "drop":true}],
  "queue_capacity":64,
  "queue_policy":"drop_new",
  "service_delay_us":0,
  "control_socket_path":"/tmp/routelab-example.sock"
}
```

`netns` is an existing `/var/run/netns` name; empty selects the daemon's current namespace. `addr` is assigned to the TUN, `router_ip` is the source address of ICMP errors on ingress, and MTU is 68..65535 bytes. The endpoint kernel also needs explicit routes to remote endpoints and to its router IP; the lab script sets these. Interface names must be short alphanumeric/underscore/hyphen strings. `queue_capacity` is 1..1,000,000 packets; `queue_policy` is `drop_new` or `wait`. `service_delay_us` is 0..1,000,000 and is strictly for controlled experiments. A single reader per TUN and a single forwarding worker are supported; legacy `rx_threads`, `parse_threads`, `policy_threads`, `tx_threads` fields, if present, must equal 1.
Unknown or wrong-typed keys fail startup, including misspellings. Duplicate JSON keys and deeply nested input are rejected.

Filters with `drop=true` are evaluated before routes and silently discard matching destinations. Route selection uses longest prefix. `rewrites` must be absent or empty because changing IP destinations requires transport checksum and reverse path handling. `next_hop` must be absent or empty. The socket path must be available; RouteLab refuses an existing socket rather than deleting it.
