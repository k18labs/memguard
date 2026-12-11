# Linux x64 partial allocator study: PR #13 head 1a0a2dc

Hosted CI workflow [48696279723](https://github.com/k18labs/memguard/actions/runs/48696279723) ran the seven-repeat Linux x64 allocator study with GCC 13.3.0 on an AWS Xeon 6975P-C runner. The study completed pair workloads at one and four workers and churn at one worker. It failed during the four-worker Balanced churn stage (run 3, worker 2, iteration 105,773) with `out_of_memory`; allocator shutdown succeeded. The failed stage did not produce a result file, so only the three completed stage JSON files are retained here.

This confirms a repeatable allocator-capacity failure under high churn, but it does not establish that metadata shard occupancy is the only cause. The separate deterministic metadata test shows the 1,024-record per-shard capacity cliff. The failure needs a corrected implementation and a complete rerun before the benchmark gate can close.
