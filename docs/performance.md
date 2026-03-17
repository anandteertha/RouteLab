# Performance notes (planned)

RouteLab’s performance work is intended to be transparent and reproducible.

## Tooling

Recommended Linux tools:
- `perf record` / `perf report`: CPU sampling
- `perf stat`: cycles/instructions/cache misses
- `strace -c`: syscall breakdown (rough)
- `bcc`/`bpftrace` (optional): allocation / lock contention insights

## Common hotspots

Expected hotspots for a userspace router:
- copies/allocations per packet
- lock contention on shared flow tables
- checksum recomputation after rewrites
- syscalls in TUN read/write loops

## Optimization principles

- Keep packet buffers single-owner and move between stages.
- Prefer fixed-size scratch buffers per thread.
- Shard flow table to reduce lock contention.
- Avoid formatting/logging in the hot path; log aggregated summaries.
