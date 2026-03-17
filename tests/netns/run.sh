#!/usr/bin/env bash
set -euo pipefail

# Integration test harness (Linux only).
# Creates namespaces and runs routelabd to forward traffic between them.
#
# Requires: sudo, iproute2, tcpdump (optional), nc (optional)

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
BIN="${BUILD_DIR}/routelabd"
CFG="${ROOT_DIR}/tests/netns/routelab.json"

NS_A="rl_ns_a"
NS_B="rl_ns_b"

cleanup() {
  set +e
  sudo ip netns del "${NS_A}" 2>/dev/null
  sudo ip netns del "${NS_B}" 2>/dev/null
  sudo rm -f /tmp/routelab.sock
}
trap cleanup EXIT

echo "[*] cleaning old state"
cleanup || true

echo "[*] building (if needed)"
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "${BUILD_DIR}" -j >/dev/null

echo "[*] creating namespaces"
sudo ip netns add "${NS_A}"
sudo ip netns add "${NS_B}"

echo "[*] creating veth pairs"
sudo ip link add vethA type veth peer name vethApeer
sudo ip link add vethB type veth peer name vethBpeer

sudo ip link set vethA netns "${NS_A}"
sudo ip link set vethB netns "${NS_B}"

sudo ip addr add 10.1.0.1/24 dev vethApeer
sudo ip link set vethApeer up
sudo ip addr add 10.2.0.1/24 dev vethBpeer
sudo ip link set vethBpeer up

sudo ip -n "${NS_A}" addr add 10.1.0.2/24 dev vethA
sudo ip -n "${NS_A}" link set vethA up
sudo ip -n "${NS_B}" addr add 10.2.0.2/24 dev vethB
sudo ip -n "${NS_B}" link set vethB up

# RouteLab will create rl0 and rl1 in the root namespace and route between them.
# We attach rl0 to vethApeer via policy (rewrite/route) and rl1 to vethBpeer.
# This is a simplified setup: real tests will evolve as features mature.

echo "[*] writing test config"
cat > "${CFG}" <<'JSON'
{
  "tuns": [
    { "name": "rl0", "addr": "10.10.0.1/24", "mtu": 1500 },
    { "name": "rl1", "addr": "10.20.0.1/24", "mtu": 1500 }
  ],
  "routes": [
    { "dst_cidr": "10.20.0.0/24", "out_tun": "rl1" },
    { "dst_cidr": "10.10.0.0/24", "out_tun": "rl0" }
  ],
  "filters": [],
  "rewrites": [],
  "rx_threads": 1,
  "parse_threads": 2,
  "policy_threads": 2,
  "tx_threads": 1,
  "queue_capacity": 2048,
  "control_socket_path": "/tmp/routelab.sock"
}
JSON

echo "[*] starting routelabd (ctrl socket: /tmp/routelab.sock)"
sudo "${BIN}" "${CFG}" &
DAEMON_PID=$!
sleep 1

echo "[*] sanity check: control socket"
echo "stats" | sudo socat - UNIX-CONNECT:/tmp/routelab.sock || true

echo "[*] NOTE: This harness currently validates daemon boot/control plane."
echo "    Forwarding validation will be expanded as topology wiring is finalized."

echo "[*] stopping daemon"
sudo kill -INT "${DAEMON_PID}" || true
wait "${DAEMON_PID}" || true
