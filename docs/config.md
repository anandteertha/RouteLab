# Config

RouteLab reads a JSON config file (default `./routelab.json` if you don’t pass an argument).

## Top-level schema

```json
{
  "tuns": [
    { "name": "rl0", "addr": "10.10.0.1/24", "mtu": 1500 }
  ],
  "routes": [
    { "dst_cidr": "0.0.0.0/0", "out_tun": "rl0" }
  ],
  "filters": [
    { "match_dst_cidr": "203.0.113.0/24", "drop": true }
  ],
  "rewrites": [
    { "match_dst_cidr": "198.51.100.10/32", "new_dst_ip": "10.10.0.2" }
  ],

  "rx_threads": 1,
  "parse_threads": 1,
  "policy_threads": 1,
  "tx_threads": 1,
  "queue_capacity": 4096,
  "control_socket_path": "/tmp/routelab.sock"
}
```

## Fields

### `tuns[]`

- **name** (string, required): interface name to create/open (e.g. `rl0`)
- **addr** (string, optional): CIDR address to assign (e.g. `10.10.0.1/24`)
- **mtu** (int, optional): MTU (default `1500`)

### `routes[]`

Route selection is longest-prefix match (planned). Current loader accepts:

- **dst_cidr** (string, required): destination CIDR (e.g. `10.0.0.0/8`)
- **out_tun** (string, required): name from `tuns[].name`
- **next_hop** (string, optional): reserved for future L3 next-hop behavior

### `filters[]`

- **match_dst_cidr** (string, required)
- **drop** (bool, optional): if true, drop matching traffic

### `rewrites[]`

Destination rewrite (NAT-style) rule (planned):

- **match_dst_cidr** (string, required)
- **new_dst_ip** (string, required): dotted quad (e.g. `10.10.0.2`)

### Threading and queues

- **rx_threads / parse_threads / policy_threads / tx_threads**: stage parallelism (ints)
- **queue_capacity**: bounded-queue capacity between stages (int)

### Control socket

- **control_socket_path**: unix domain socket path used by CLI/control server (planned)

## Notes / limitations

- JSON parsing is intentionally minimal (supports objects/arrays/strings/bools/null/numbers).
- Config reload is planned but not implemented yet.
