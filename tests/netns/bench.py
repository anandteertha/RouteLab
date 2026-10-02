#!/usr/bin/env python3
"""Run a namespace UDP queue sweep; root privileges, iproute2 and Python 3 required.

Creates rl_bench_a/rl_bench_b only after checking they do not exist. The child
send/receive modes are internal. All subprocesses use argument arrays.
"""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

A, B = "rl_bench_a", "rl_bench_b"
PORT = 18556
HEADER = struct.Struct("!QQ")


def run(*args, check=True, **kwargs):
    """Execute an argv vector and return its completed process."""
    return subprocess.run(args, check=check, text=True, **kwargs)


def percentile(values, percent):
    """Return nearest-rank latency in microseconds, or an empty value."""
    if not values:
        return ""
    values = sorted(values)
    return values[max(0, (len(values) * percent + 99) // 100 - 1)] / 1000


def receive(args):
    """Receive timed datagrams, recording sequence numbers and shared-clock delays."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("10.20.0.2", PORT))
    sock.settimeout(0.1)
    end = time.monotonic() + args.duration + 2.0
    seen = set()
    latency_ns = []
    duplicates = 0
    order = -1
    reordered = 0
    while time.monotonic() < end:
        try:
            data, _ = sock.recvfrom(65535)
        except socket.timeout:
            continue
        now = time.monotonic_ns()
        if len(data) < HEADER.size:
            continue
        seq, sent = HEADER.unpack_from(data)
        if seq >= 1 << 63:
            continue
        if seq in seen:
            duplicates += 1
            continue
        seen.add(seq)
        if seq < order:
            reordered += 1
        order = max(order, seq)
        latency_ns.append(now - sent)
    Path(args.result).write_text(json.dumps({"sequences": sorted(seen),
        "latency_ns": latency_ns, "duplicates": duplicates, "reordered": reordered}))


def send(args):
    """Pace fixed-size UDP datagrams at the requested application offered rate."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("10.10.0.2", 0))
    payload = bytes(args.size - HEADER.size)
    def phase(seconds, warm):
        start = time.monotonic_ns()
        limit = start + int(seconds * 1e9)
        interval = 1e9 / args.rate
        attempts = successes = 0
        while True:
            target = start + int(attempts * interval)
            if target >= limit:
                break
            while True:
                remaining = target - time.monotonic_ns()
                if remaining <= 0:
                    break
                if remaining > 200_000:
                    time.sleep((remaining - 100_000) / 1e9)
            seq = attempts | ((1 << 63) if warm else 0)
            try:
                sock.sendto(HEADER.pack(seq, time.monotonic_ns()) + payload,
                            ("10.20.0.2", PORT))
                successes += 1
            except OSError:
                pass
            attempts += 1
        return attempts, successes, time.monotonic_ns() - start
    phase(args.warmup, True)
    attempts, successes, elapsed = phase(args.duration, False)
    Path(args.result).write_text(json.dumps({"attempts": attempts,
        "successful_sends": successes, "elapsed_ns": elapsed}))


def control(path, command):
    """Request one line-oriented control response."""
    with socket.socket(socket.AF_UNIX) as sock:
        sock.connect(str(path))
        sock.sendall((command + "\n").encode())
        return sock.recv(8192).decode()


def cpu_seconds(pid):
    """Read daemon user plus system CPU time from procfs."""
    data = Path(f"/proc/{pid}/stat").read_text().split()
    return (int(data[13]) + int(data[14])) / os.sysconf("SC_CLK_TCK")


def sweep(args):
    """Create isolated endpoints and run each capacity/rate/trial combination."""
    if os.geteuid():
        raise SystemExit("root privileges required")
    if args.size < HEADER.size or args.size > 1400:
        raise SystemExit("size must be 16..1400 bytes")
    names = run("ip", "netns", "list", stdout=subprocess.PIPE).stdout
    if any(n in names.split() for n in (A, B)):
        raise SystemExit("refusing conflicting existing namespace")
    output = Path(args.output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        raise SystemExit(f"missing daemon: {binary}")
    rows = []
    created = []
    daemon = None
    try:
        for name in (A, B):
            run("ip", "netns", "add", name)
            created.append(name)
            run("ip", "-n", name, "link", "set", "lo", "up")
        with tempfile.TemporaryDirectory(prefix="routelab-bench-") as directory:
            temp = Path(directory)
            for capacity in args.capacities:
                config = {"tuns": [
                    {"name": "rla", "netns": A, "addr": "10.10.0.2/32", "router_ip": "10.10.0.1", "mtu": 1500},
                    {"name": "rlb", "netns": B, "addr": "10.20.0.2/32", "router_ip": "10.20.0.1", "mtu": 1500}],
                    "routes": [{"dst_cidr": "10.10.0.2/32", "out_tun": "rla"},
                               {"dst_cidr": "10.20.0.2/32", "out_tun": "rlb"}],
                    "queue_capacity": capacity, "queue_policy": args.policy,
                    "service_delay_us": args.delay_us,
                    "control_socket_path": str(temp / "control.sock")}
                cfg = temp / "config.json"
                cfg.write_text(json.dumps(config))
                with (output / f"daemon-cap{capacity}.log").open("w") as log:
                    daemon = subprocess.Popen([str(binary), str(cfg)], stdout=log, stderr=log)
                    for _ in range(100):
                        if (temp / "control.sock").is_socket():
                            break
                        if daemon.poll() is not None:
                            raise RuntimeError("daemon exited during startup; inspect log")
                        time.sleep(0.05)
                    else:
                        raise RuntimeError("control socket startup timeout")
                    for namespace, route, dev in ((A, "10.20.0.2/32", "rla"),
                                                  (B, "10.10.0.2/32", "rlb")):
                        run("ip", "-n", namespace, "route", "add", route, "dev", dev)
                    for rate in args.rates:
                        for trial in range(args.trials):
                            prefix = f"cap{capacity}-rate{rate}-trial{trial}"
                            recv_file = temp / "recv.json"
                            send_file = temp / "send.json"
                            receiver = subprocess.Popen(["ip", "netns", "exec", B, sys.executable,
                                __file__, "receive", "--duration", str(args.duration + args.warmup),
                                "--result", str(recv_file)])
                            time.sleep(0.2)
                            cpu_before = cpu_seconds(daemon.pid)
                            run("ip", "netns", "exec", A, sys.executable, __file__, "send",
                                "--rate", str(rate), "--size", str(args.size),
                                "--warmup", str(args.warmup), "--duration", str(args.duration),
                                "--result", str(send_file))
                            cpu = cpu_seconds(daemon.pid) - cpu_before
                            receiver.wait(timeout=args.duration + args.warmup + 4)
                            if receiver.returncode:
                                raise RuntimeError("receiver failed")
                            sent = json.loads(send_file.read_text())
                            received = json.loads(recv_file.read_text())
                            (output / f"{prefix}.json").write_text(json.dumps({"send": sent,
                                "receive": received}, indent=2))
                            unique = len(received["sequences"])
                            successes = sent["successful_sends"]
                            latencies = received["latency_ns"]
                            hist = control(temp / "control.sock", "hist")
                            stats = control(temp / "control.sock", "stats")
                            drops = control(temp / "control.sock", "drops")
                            fields = dict(part.split("=", 1) for part in stats.split() if "=" in part)
                            drop_fields = dict(part.split("=", 1) for part in drops.split() if "=" in part)
                            rows.append({"capacity_packets": capacity, "offered_pps": rate,
                                "trial": trial, "delay_us": args.delay_us, "policy": args.policy,
                                "attempts": sent["attempts"], "successful_sends": successes,
                                "actual_send_pps": successes / (sent["elapsed_ns"] / 1e9),
                                "delivered": unique, "delivery_pps": unique / args.duration,
                                "payload_mbps": unique * args.size * 8 / args.duration / 1e6,
                                "loss": max(0, successes - unique),
                                "duplicates": received["duplicates"], "reordered": received["reordered"],
                                "p50_us": percentile(latencies, 50),
                                "p95_us": percentile(latencies, 95),
                                "p99_us": percentile(latencies, 99),
                                "queue_high_water": fields.get("queue_high_water", ""),
                                "queue_drop_cumulative": drop_fields.get("drop_queue", ""),
                                "router_cpu_seconds": cpu, "router_hist_snapshot": hist.strip().replace("\n", " | ")})
                            print(prefix, "delivered", unique, "loss", max(0, successes - unique), flush=True)
                    daemon.terminate()
                    daemon.wait(timeout=5)
                    daemon = None
            with (output / "trials.csv").open("w", newline="") as file:
                writer = csv.DictWriter(file, rows[0].keys())
                writer.writeheader(); writer.writerows(rows)
            (output / "metadata.json").write_text(json.dumps({
                "platform": run("uname", "-a", stdout=subprocess.PIPE).stdout.strip(),
                "cpu_model": next((line.split(":", 1)[1].strip() for line in
                    Path("/proc/cpuinfo").read_text().splitlines() if line.startswith("model name")), "unknown"),
                "logical_cpus": os.cpu_count(),
                "python_version": sys.version.split()[0],
                "daemon_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
                "duration_s": args.duration, "warmup_s": args.warmup,
                "packet_size_bytes": args.size, "rates_pps": args.rates,
                "capacities_packets": args.capacities, "trials": args.trials,
                "service_delay_us": args.delay_us,
                "notes": "One-way process-to-process monotonic timestamps; same Linux kernel. "
                         "Artificial service delay if nonzero. No wire latency claim."}, indent=2))
    finally:
        if daemon and daemon.poll() is None:
            daemon.terminate()
            try:
                daemon.wait(timeout=5)
            except subprocess.TimeoutExpired:
                daemon.kill(); daemon.wait()
        for name in reversed(created):
            run("ip", "netns", "del", name, check=False)


def main():
    """Parse CLI and dispatch the privileged sweep or namespace worker mode."""
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest="mode", required=True)
    bench = modes.add_parser("sweep", help="run isolated queue capacity and load trials")
    bench.add_argument("--binary", default="build/routelabd")
    bench.add_argument("--output", default="results/queue-sweep")
    bench.add_argument("--capacities", type=int, nargs="+", default=[8, 64, 256])
    bench.add_argument("--rates", type=int, nargs="+", default=[400, 900, 1800])
    bench.add_argument("--trials", type=int, default=2)
    bench.add_argument("--duration", type=float, default=3.0)
    bench.add_argument("--warmup", type=float, default=0.5)
    bench.add_argument("--delay-us", type=int, default=1000)
    bench.add_argument("--policy", choices=["drop_new", "wait"], default="drop_new")
    bench.add_argument("--size", type=int, default=256)
    receiver = modes.add_parser("receive", help=argparse.SUPPRESS)
    receiver.add_argument("--duration", type=float, required=True)
    receiver.add_argument("--result", required=True)
    sender = modes.add_parser("send", help=argparse.SUPPRESS)
    sender.add_argument("--rate", type=int, required=True)
    sender.add_argument("--size", type=int, required=True)
    sender.add_argument("--warmup", type=float, required=True)
    sender.add_argument("--duration", type=float, required=True)
    sender.add_argument("--result", required=True)
    args = parser.parse_args()
    if args.mode == "sweep":
        if args.trials < 1 or args.duration <= 0 or args.warmup < 0 or args.delay_us < 0 or \
           any(n < 1 for n in args.rates + args.capacities):
            parser.error("rates/capacities/trials must be positive and durations nonnegative")
        sweep(args)
    elif args.mode == "receive":
        receive(args)
    else:
        send(args)


if __name__ == "__main__":
    main()
