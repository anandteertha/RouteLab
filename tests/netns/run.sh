#!/usr/bin/env bash
# Privileged end-to-end smoke test. Creates only the two named namespaces below.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BIN="${ROUTELAB_BIN:-${ROOT}/build/routelabd}"
A=rl_lab_a
B=rl_lab_b
[[ $EUID -eq 0 ]] || { echo 'run as root' >&2; exit 2; }
for name in "$A" "$B"; do
  if ip netns list | awk '{print $1}' | grep -Fxq "$name"; then
    echo "refusing existing namespace $name" >&2
    exit 2
  fi
done
[[ -x "$BIN" ]] || { echo "missing binary: $BIN" >&2; exit 2; }
tmp="$(mktemp -d)"
created_a=0; created_b=0; pid=''; cap_a=''; cap_b=''
cleanup() {
  for capture in "$cap_a" "$cap_b"; do
    if [[ -n "$capture" ]]; then kill -TERM "$capture" 2>/dev/null || true; wait "$capture" 2>/dev/null || true; fi
  done
  if [[ -n "$pid" ]]; then kill -TERM "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
  (( created_b == 0 )) || ip netns del "$B"
  (( created_a == 0 )) || ip netns del "$A"
  rm -rf -- "$tmp"
}
trap cleanup EXIT
ip netns add "$A"; created_a=1
ip netns add "$B"; created_b=1
ip -n "$A" link set lo up
ip -n "$B" link set lo up
cat >"$tmp/config.json" <<JSON
{
  "tuns": [
    {"name":"rla", "netns":"$A", "addr":"10.10.0.2/32", "router_ip":"10.10.0.1", "mtu":1500},
    {"name":"rlb", "netns":"$B", "addr":"10.20.0.2/32", "router_ip":"10.20.0.1", "mtu":1200}
  ],
  "routes": [
    {"dst_cidr":"10.10.0.2/32", "out_tun":"rla"},
    {"dst_cidr":"10.20.0.2/32", "out_tun":"rlb"}
  ],
  "filters": [{"match_dst_cidr":"203.0.113.2/32", "drop":true}],
  "queue_capacity":64,
  "queue_policy":"drop_new",
  "control_socket_path":"$tmp/control.sock"
}
JSON
"$BIN" "$tmp/config.json" >"$tmp/daemon.log" 2>&1 & pid=$!
for _ in {1..100}; do
  [[ -S "$tmp/control.sock" ]] && break
  kill -0 "$pid" 2>/dev/null || { cat "$tmp/daemon.log"; exit 1; }
  sleep .05
done
[[ -S "$tmp/control.sock" ]] || { cat "$tmp/daemon.log"; exit 1; }
ip -n "$A" route add 10.20.0.2/32 dev rla
ip -n "$B" route add 10.10.0.2/32 dev rlb
ip -n "$A" route add 10.10.0.1/32 dev rla
ip -n "$B" route add 10.20.0.1/32 dev rlb
ip -n "$A" route add 203.0.113.1/32 dev rla
ip -n "$A" route add 203.0.113.2/32 dev rla
if [[ -n "${ROUTELAB_CAPTURE_DIR:-}" ]]; then
  command -v tcpdump >/dev/null || { echo 'tcpdump required for capture' >&2; exit 2; }
  mkdir -p -- "$ROUTELAB_CAPTURE_DIR"
  [[ ! -e "$ROUTELAB_CAPTURE_DIR/a.pcap" && ! -e "$ROUTELAB_CAPTURE_DIR/b.pcap" ]] || {
    echo 'refusing existing capture files' >&2; exit 2;
  }
  ip netns exec "$A" tcpdump -n -U -i rla -w "$ROUTELAB_CAPTURE_DIR/a.pcap" >"$tmp/cap-a.log" 2>&1 & cap_a=$!
  ip netns exec "$B" tcpdump -n -U -i rlb -w "$ROUTELAB_CAPTURE_DIR/b.pcap" >"$tmp/cap-b.log" 2>&1 & cap_b=$!
  sleep .2
fi
ip netns exec "$A" ping -n -c 2 -W 2 10.20.0.2
ip netns exec "$B" ping -n -c 2 -W 2 10.10.0.2
ip netns exec "$B" python3 -c 'import socket; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(("10.20.0.2",18555)); s.settimeout(3); assert s.recvfrom(100)[0]==b"routelab-udp"' & udp_pid=$!
sleep .1
ip netns exec "$A" python3 -c 'import socket; s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.sendto(b"routelab-udp",("10.20.0.2",18555))'
wait "$udp_pid"
ip netns exec "$A" ping -n -c 1 -W 2 -t 1 10.20.0.2 >"$tmp/ttl.log" 2>&1 || true
cat "$tmp/ttl.log"
python3 - "$tmp/control.sock" <<'PY'
import socket, sys
for command in (b"stats\n", b"drops\n"):
    s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); s.sendall(command); print(s.recv(4096).decode()); s.close()
PY
grep -Eq 'Time to live exceeded|Time exceeded' "$tmp/ttl.log"
ip netns exec "$A" ping -n -M do -s 1272 -c 1 -W 2 10.20.0.2 >"$tmp/mtu.log" 2>&1 || true
grep -Eqi 'Frag needed|mtu = 1200|message too long' "$tmp/mtu.log"
ip netns exec "$A" ping -n -c 1 -W 2 203.0.113.1 >"$tmp/noroute.log" 2>&1 || true
grep -Eq 'Network is unreachable|Net Unreachable' "$tmp/noroute.log"
ip netns exec "$A" ping -n -c 1 -W 1 203.0.113.2 >"$tmp/filter.log" 2>&1 && {
  echo 'destination filter failed' >&2; exit 1;
}
for capture in "$cap_a" "$cap_b"; do
  if [[ -n "$capture" ]]; then kill -TERM "$capture" 2>/dev/null || true; wait "$capture" 2>/dev/null || true; fi
done
cap_a=''; cap_b=''
if [[ -n "${ROUTELAB_CAPTURE_DIR:-}" ]]; then
  tcpdump -nn -r "$ROUTELAB_CAPTURE_DIR/a.pcap" >"$tmp/a-capture.txt" 2>/dev/null
  tcpdump -nn -r "$ROUTELAB_CAPTURE_DIR/b.pcap" >"$tmp/b-capture.txt" 2>/dev/null
  grep -q 'ICMP time exceeded' "$tmp/a-capture.txt"
  grep -q 'need to frag (mtu 1200)' "$tmp/a-capture.txt"
  grep -q '18555: UDP' "$tmp/b-capture.txt"
fi
python3 - "$tmp/control.sock" <<'PY'
import socket, sys
s = socket.socket(socket.AF_UNIX)
s.connect(sys.argv[1])
s.sendall(b"stats\n")
data = s.recv(4096).decode()
print(data, end="")
fields = dict(part.split("=", 1) for part in data.split() if "=" in part)
assert int(fields["tx_packets"]) >= 5
assert int(fields["rx_packets"]) >= int(fields["tx_packets"])
PY
python3 - "$tmp/control.sock" <<'PY'
import socket, sys
s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); s.sendall(b"drops\n")
data=s.recv(4096).decode(); print(data, end="")
fields=dict(part.split("=",1) for part in data.split() if "=" in part)
assert int(fields["drop_ttl"]) >= 1
assert int(fields["drop_mtu"]) >= 1
assert int(fields["drop_no_route"]) >= 1
assert int(fields["drop_filter"]) >= 1
PY
ip -n "$A" -s link show rla
ip -n "$B" -s link show rlb
kill -TERM "$pid"; wait "$pid"; pid=''
if ip netns exec "$A" ping -n -c 1 -W 1 10.20.0.2 >/dev/null 2>&1; then
  echo 'traffic bypassed RouteLab after stop' >&2; exit 1
fi
"$BIN" "$tmp/config.json" >"$tmp/idle.log" 2>&1 & pid=$!
for _ in {1..100}; do [[ -S "$tmp/control.sock" ]] && break; sleep .05; done
[[ -S "$tmp/control.sock" ]] || { cat "$tmp/idle.log"; exit 1; }
python3 - "$tmp/control.sock" <<'PY' & client_pid=$!
import socket,sys,time
s=socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); time.sleep(1)
PY
sleep .1
kill -TERM "$pid"
for _ in {1..50}; do kill -0 "$pid" 2>/dev/null || break; sleep .05; done
if kill -0 "$pid" 2>/dev/null; then echo 'idle shutdown timed out' >&2; exit 1; fi
wait "$pid"; pid=''
wait "$client_pid"
echo 'PASS: bidirectional ping, UDP, TTL/no-route/MTU ICMP, filter, counters, no bypass, idle shutdown'
