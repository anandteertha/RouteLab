# Observability (planned)

RouteLab aims to be “Linux-first debuggable” without requiring heavy external dependencies.

## Logs

Structured logs are emitted as `key=value` pairs on stderr.

Examples:
- `event=boot msg="routelabd starting"`
- `event=running`
- `event=config_parse_failed offset=123 err="..."`

## Counters

Planned counters:
- Per-interface:
  - rx_packets, rx_bytes
  - tx_packets, tx_bytes
  - tx_errors
- Drops:
  - drop_parse_error
  - drop_filter
  - drop_no_route
  - drop_tx_error
- Per-flow:
  - packets, bytes, last_seen_ns

## Latency histograms

Planned histograms:
- RX enqueue wait time (backpressure indicator)
- Parse stage time
- Policy stage time
- TX stage time
- End-to-end time (RX → TX)

Percentiles: p50 / p95 / p99, reported periodically and available via CLI.

## Runtime inspection (control socket + CLI)

Planned control plane:
- A unix domain socket server inside `routelabd` (path via `control_socket_path`)
- A CLI client (future `routelabctl`) to query:
  - loaded rules
  - interface stats
  - drop reasons
  - top flows
  - histogram summaries

This is meant to make debugging “what is the router doing” possible while traffic is live.
