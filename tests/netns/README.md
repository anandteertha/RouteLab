# Privileged namespace tests

From the repository root, run `sudo bash tests/netns/run.sh` after building. The script creates only `rl_lab_a` and `rl_lab_b`, asserts forwarding and control behavior, verifies communication fails after daemon exit, and cleans up. For a controlled queue sweep, run `sudo python3 tests/netns/bench.py sweep --output results/queue-sweep`. See [testing](../../docs/testing.md) and [experiments](../../docs/experiments.md).
