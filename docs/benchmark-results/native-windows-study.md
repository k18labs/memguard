# Native Windows allocator study

`.github/workflows/benchmark-study-windows.yml` defines a separate `workflow_dispatch` study on the native GitHub Actions `windows-2022` x64 runner. It measures the platform allocator and memguard in isolated child processes across pair, churn, and request-cache workloads, with one and four workers and seven repeats. Request-cache logical counts and checksums must match across allocators. The job retains raw JSON, repeat-dispersion summaries, operating-system, CPU, compiler, and runner-image metadata as an artifact. Timings have no pass/fail threshold.

The Windows study is separate from the Linux study. It currently compares only the built-in Windows allocator and memguard; Scudo and hardened_malloc are Linux-only replacement backends, and Windows mimalloc/jemalloc integrations require additional packaged dependencies. Do not combine the Windows and Linux timing rows into a single ranking. Neither study evaluates the provisional performance or memory targets, and neither represents an application-level workload.

The workflow is on the open pull request branch and can only be dispatched after it is available on the repository's default branch. No Windows hosted timings have yet been collected. The local Windows desktop is currently under substantial background load, so its timing observations are not suitable for reporting.
