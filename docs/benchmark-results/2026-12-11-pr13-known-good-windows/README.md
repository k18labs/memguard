# Windows x64 allocator study (local experimental data)

The seven-repeat Windows x64 study completed all nine stages, comparing system allocation, Memguard, Memguard thread cache, and Memguard Balanced across pair, churn, request-cache, route-index, and fragmentation workloads. Raw per-run JSON, summary JSON, and host/build metadata are retained in this directory.

The metadata records `git_revision: local`; therefore, the exact source revision was not captured and this study is not accepted as evidence for PR #13 or the reverted base implementation. Treat it as exploratory local data only. It does not replace the failed hosted four-worker Balanced churn jobs, and it does not close the representative vNET application performance gate.
