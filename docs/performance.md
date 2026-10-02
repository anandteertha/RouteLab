# Performance

The measured queue sweep, raw data and plotting commands are in [experiments](experiments.md). The recorded run inserts a 1000 microsecond worker delay; it does not measure natural maximum throughput. The one-worker architecture prioritizes clear packet ordering and ownership. Costs include a reader-to-packet copy, vector allocation per packet, atomic counters, a mutex per histogram record, flow-shard locks and TUN read/write syscalls. Profiling and optimization would need new measurements and regression tests.
