# RouteLab

Linux userspace router + traffic telemetry, written in C++.

RouteLab is a Linux-first network daemon that reads IP packets from one or more TUN interfaces, classifies flows, applies a configurable policy (route/filter/NAT-style rewrite), and forwards traffic to an output TUN.

### Repo status

- **Implemented (today)**: CMake build, daemon entrypoint, config loader (JSON), packet/flow primitives, bounded backpressure queue, basic structured logging primitives.
- **In progress**: TUN I/O, multi-threaded pipeline (RX → parse → policy → TX), routing/filter/rewrites, telemetry (latency histograms + counters), runtime control socket/CLI, Linux netns integration tests.

### Build (Linux)

Prereqs:
- CMake 3.20+
- A C++20 compiler (clang or gcc)
- Linux headers (for TUN)

Build:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Binary:
- `build/routelabd`

### Run (Linux)

RouteLab needs privileges to create/configure TUN devices.

```bash
sudo ./build/routelabd ./routelab.json
```

See config schema:
- `docs/config.md`

### Documentation

- `docs/quickstart-linux.md`: how to run locally with namespaces (planned test workflow)
- `docs/design.md`: pipeline, backpressure, data model
- `docs/config.md`: JSON config schema (tuns/routes/filters/rewrites)
- `docs/observability.md`: metrics and debug surfaces (planned)
- `docs/testing.md`: integration testing approach (planned)

### Non-goals (for now)

- Production-grade BGP/OSPF routing
- Full L2 bridging (TAP) support
- IPv6
- Kernel offloads (XDP/TC)
