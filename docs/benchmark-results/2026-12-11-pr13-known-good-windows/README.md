# Windows x64 allocator study for PR #13 known-good source

The seven-repeat Windows x64 study completed all nine stages against the local implementation at the PR base/source revision before experimental metadata changes were attempted and reverted. The run covered pair, churn, request-cache, route-index at one and four workers, plus fragmentation at one worker, comparing system allocation, Memguard, Memguard thread cache, and Memguard Balanced. Raw per-run JSON, summary JSON, and host/build metadata are retained in this directory.

This is local Windows evidence only. It does not replace the failed hosted four-worker Balanced churn jobs on Linux and Windows from PR head `87c7928`, and it does not close the representative vNET application performance gate.
