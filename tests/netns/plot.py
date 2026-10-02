#!/usr/bin/env python3
"""Plot a RouteLab trials.csv sweep. Requires matplotlib; writes PNG files only."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
import statistics


def main():
    """Read raw trial rows and render four labeled benchmark plots."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="benchmark trials.csv")
    parser.add_argument("--output", type=Path, default=Path("results/plots"))
    args = parser.parse_args()
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    rows = list(csv.DictReader(args.csv.open(newline="")))
    if not rows:
        parser.error("CSV is empty")
    args.output.mkdir(parents=True, exist_ok=True)
    delay = rows[0]["delay_us"]
    groups = defaultdict(list)
    for row in rows:
        groups[int(row["capacity_packets"])].append(row)
    measures = [
        ("delivery_pps", "Delivered packets/s", "throughput-vs-load.png"),
        ("loss", "Lost packets per trial", "loss-vs-load.png"),
        ("p99_us", "p99 one-way process latency (us)", "p99-vs-load.png"),
    ]
    for key, ylabel, filename in measures:
        fig, ax = plt.subplots()
        for capacity, trials in sorted(groups.items()):
            by_rate = defaultdict(list)
            for row in trials:
                if row[key] != "":
                    by_rate[int(row["offered_pps"])].append(float(row[key]))
            rates = sorted(by_rate)
            ax.plot(rates, [statistics.mean(by_rate[rate]) for rate in rates],
                    marker="o", label=f"capacity {capacity} packets")
            for rate in rates:
                ax.scatter([rate] * len(by_rate[rate]), by_rate[rate], s=12, alpha=0.35)
        ax.set(xlabel="Offered packets/s", ylabel=ylabel,
               title=f"RouteLab UDP sweep; service delay {delay} us")
        ax.grid(True); ax.legend(); fig.tight_layout()
        fig.savefig(args.output / filename, dpi=160); plt.close(fig)
    max_rate = max(int(row["offered_pps"]) for row in rows)
    fig, ax1 = plt.subplots()
    capacities = sorted(groups)
    loss = []
    p99 = []
    for capacity in capacities:
        trials = [row for row in groups[capacity] if int(row["offered_pps"]) == max_rate]
        loss.append(statistics.mean(float(row["loss"]) for row in trials))
        available = [float(row["p99_us"]) for row in trials if row["p99_us"]]
        p99.append(statistics.mean(available) if available else float("nan"))
    ax1.plot(capacities, loss, "o-", color="tab:red", label="Lost packets")
    ax1.set_ylim(bottom=0)
    ax1.set(xlabel="Queue capacity (packets)", ylabel="Lost packets per trial", title=f"Overload at {max_rate} packets/s")
    ax2 = ax1.twinx()
    ax2.plot(capacities, p99, "s-", color="tab:blue", label="p99 latency")
    ax2.set_ylabel("p99 one-way process latency (us)")
    fig.tight_layout(); fig.savefig(args.output / "capacity-loss-latency.png", dpi=160)


if __name__ == "__main__":
    main()
