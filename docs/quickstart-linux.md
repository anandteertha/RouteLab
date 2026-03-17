# Quickstart (Linux)

This doc describes the intended local workflow for exercising RouteLab using Linux network namespaces.

> Some pieces (TUN bring-up, pipeline, policy, CLI) are still in progress; the steps below will become runnable as implementation lands.

## Prereqs

- Linux host (or VM) with `iproute2` (`ip`, `tc`) installed
- `sudo` access
- CMake + C++20 compiler

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Example topology (two namespaces)

Goal: send traffic from `nsA` through RouteLab to `nsB` and observe counters + drop reasons.

Planned setup:
- Create two namespaces: `nsA`, `nsB`
- Create veth pairs and a routing path that forces traffic through a TUN interface owned by RouteLab
- Run `routelabd` with a config that:
  - creates `rl0` and `rl1`
  - routes `10.20.0.0/24` out `rl1`
  - optionally rewrites or filters for demonstration

## Observing traffic

Common tools:

- Packet capture:

```bash
sudo tcpdump -n -i any udp and port 12345
```

- Generate traffic:

```bash
ip netns exec nsA ping -c 3 10.20.0.2
```

## Next steps

- See `docs/config.md` for config schema.
- See `docs/design.md` for pipeline/backpressure design.
