# Design

RouteLab is a Linux userspace routing daemon built around a multi-stage packet pipeline:

```
TUN RX → parse/classify → policy (route/filter/rewrite) → TUN TX
```

The core goals are:
- **Sustain throughput on multi-core systems** using parallel pipeline stages.
- **Bound memory** under load using bounded queues and backpressure.
- **Be debuggable**: structured logs, counters, latency histograms, and a runtime inspection interface.

## Architecture overview

### Data model

- **Packet**: owned buffer (`std::vector<uint8_t>`) plus metadata (ingress interface index, chosen egress interface).
- **Flow key**: 5-tuple (src/dst IP, src/dst port, L4 proto) extracted from the IPv4 packet for per-flow counters and policy decisions.

### Pipeline stages

Pipeline stages are designed to be parallelizable and to avoid unbounded allocation:

- **RX**:
  - Reads packets from one or more TUN devices.
  - Writes `Packet` objects into a bounded queue.
- **Parse/Classify**:
  - Validates minimal IPv4 structure.
  - Extracts flow key and lightweight metadata.
  - Emits either a parsed packet struct or passes through with a parse status.
- **Policy**:
  - Applies rule evaluation:
    - **Filters** (drop with reason)
    - **Rewrites** (NAT-style destination rewrite; future: src rewrite)
    - **Routes** (CIDR → output interface selection)
  - Emits a packet with an `out_if` selection or a drop reason.
- **TX**:
  - Writes to selected output TUN.

### Backpressure

Each stage boundary uses a bounded queue with blocking `Push/Pop`.

Under overload:
- RX blocks when downstream is full rather than allocating more buffers.
- This prevents memory blowups and naturally “pushes back” to packet ingestion.

### Concurrency & shared state

Shared objects (planned):
- **Flow table**: lock-sharded hash map keyed by 5-tuple, tracking counters and last-seen timestamps.
- **Routing tables / rules**: immutable snapshots swapped atomically on config reload.

Design intent:
- Keep the hot path mostly **read-only** and avoid global locks.
- Prefer **per-thread scratch** and preallocated buffers where practical.

## Drop reasons (planned)

To support runtime debugging, dropped packets should be attributed to a stable reason enum (e.g.):
- `parse_error`
- `non_ipv4`
- `filter_drop`
- `no_route`
- `tx_error`

## Observability surfaces (planned)

- **Structured logs** (key=value)
- **Latency histograms**: per-stage and end-to-end (p50/p95/p99)
- **Counters**:
  - per-interface rx/tx bytes+packets
  - per-drop-reason counts
  - per-flow bytes+packets
- **Control socket**: runtime CLI to inspect:
  - loaded rules
  - active flows (top-N by bytes/pps)
  - counters and histogram summaries

See `docs/observability.md`.
