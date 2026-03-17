# Linux netns integration tests

This directory contains Linux-only integration test scripts that exercise RouteLab using network namespaces and `iproute2`.

## Run

```bash
sudo ./tests/netns/run.sh
```

## Notes

- These tests require root privileges (TUN creation, namespace setup).
- The forwarding topology wiring will be expanded as the router policy and interfaces mature.
