# Queue capacity experiment

**Question:** Under overload, when does more queue capacity improve delivery, and when does it mainly add latency?

Hypothesis: below service capacity, queue size matters little. Near capacity, a larger queue absorbs bursts and can improve delivery. Far above capacity during a sustained trial, a larger queue mostly holds packets longer; the worker cannot increase its long-run service rate.

The [benchmark](../tests/netns/bench.py) starts isolated TUN endpoints and a RouteLab daemon for each queue capacity. A Python sender in A paces fixed-size UDP datagrams. Each datagram has a sequence number and a `time.monotonic_ns()` timestamp. A receiver in B records unique sequences and elapsed time with the same Linux monotonic clock epoch. Offered load is the target send schedule; actual send rate counts successful `sendto` calls divided by send-phase elapsed time. Delivery rate is unique received measurement datagrams divided by nominal measurement duration. Loss is successful sends minus unique received; duplicates and out-of-order arrivals are separate. An application send success is not a delivery claim. Latency runs from sender timestamp immediately before `sendto` to receiver timestamp after `recvfrom`; it includes both kernels, TUN queues and process scheduling, but no physical wire. Raw samples yield exact nearest-rank p50/p95/p99, unlike RouteLab's coarse internal histogram.

The recorded WSL2 run used 256-byte UDP payloads, a 0.25 second warmup, 2 second measurement, two trials per point, queue sizes 8/64/256 packets, offered rates 400/900/1800 packets/s, `drop_new`, and **an artificial 1000 microsecond service delay** in the worker. Saturated delivery in this same sweep estimates an effective service capacity near 800 packets/s, making 400 below, 900 near, and 1800 above that observed value; this was not a separate calibration run. See [metadata](../results/queue-sweep/metadata.json), [trial CSV](../results/queue-sweep/trials.csv), and individual raw JSON files. The kernel was `6.6.87.2-microsoft-standard-WSL2` on a 12-logical-CPU Intel i5-1334U exposed to WSL2; Python was 3.12.3. Host interference was not controlled.

| Capacity | Offered pps | Mean delivered pps | Mean lost packets per 2 s | Mean p99 latency |
|---:|---:|---:|---:|---:|
| 8 | 400 | 400 | 0 | 2.22 ms |
| 64 | 400 | 400 | 0 | 2.57 ms |
| 256 | 400 | 400 | 0 | 2.48 ms |
| 8 | 900 | 733 | 334 | 13.48 ms |
| 64 | 900 | 754 | 292 | 94.54 ms |
| 256 | 900 | 849 | 102 | 362.40 ms |
| 8 | 1800 | 791 | 2018 | 12.62 ms |
| 64 | 1800 | 808 | 1984 | 85.77 ms |
| 256 | 1800 | 788 | 2024 | 342.50 ms |

At 900 pps, a larger queue recovered more of the short trial's offered packets, but p99 latency rose sharply. At 1800 pps, delivery stayed roughly in the 790–810 pps range and the larger queue mainly increased delay. All three queues reached capacity at 1800 pps, and the daemon logs recorded 5256/4921/4255 queue drops respectively across those capacities' complete sweeps. This matches a queueing bound: a persistent arrival rate above service rate grows backlog until capacity, so increasing capacity adds roughly `extra_packets / service_packets_per_second` of waiting time without changing steady service capacity. The exact observed rates reflect the WSL2/Python/TUN stack and inserted delay, not a general RouteLab performance limit.

Generate labeled plots with:

```bash
python3 tests/netns/plot.py results/queue-sweep/trials.csv --output results/plots
```

The script plots throughput, loss and p99 against offered load, plus the loss/latency tradeoff across capacities at the highest load. Raw JSON preserves every sequence and latency; CSV contains trial aggregates, cumulative queue drops and internal histogram snapshots. CPU time is read from `/proc/<pid>/stat` over each send phase. Queue high water and drop counts are cumulative per daemon/capacity; they are not reset between trials. Receiver waits two extra seconds after the send phase, so delivery rate uses the nominal 2 second send duration and can include late arrivals; the method is consistent across points but should not be treated as a steady-state wire rate. Small trial count, scheduler jitter, Python timing, TUN/kernel buffering and WSL virtualization limit precision. Run with `--delay-us 0` and first measure service capacity before applying these conclusions to natural performance.
