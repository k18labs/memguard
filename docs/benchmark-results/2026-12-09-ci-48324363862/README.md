# Hosted allocator counter before/after comparison

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48324363862) built both revisions on the same runner for each platform. It compares parent `a7676261fd67569c5ae1f9e8f78bb85f1a406f0c` with the adjacent optimization commit `4e1559e334dd1c867a7a33952b2f5a1f06f1a60e` (`perf: remove metadata locks from allocation counters`). That commit changes only `src/alloc/allocator.cpp`, replacing metadata-statistics lookups on allocation admission and peak accounting with tracked live-byte counters.

Each platform ran seven repeats with revision order alternating. Every one-repeat command compared `system_malloc` and Memguard for pair and churn workloads at 200,000 iterations per worker, and request-cache at 50,000 requests per worker. Both one-worker and four-worker runs were measured. The summary tables show the median throughput change from before to after.

## Linux x64

| Workload | Workers | Memguard change | system malloc change |
|---|---:|---:|---:|
| Pair | 1 | +6.6% | -0.5% |
| Pair | 4 | +6.7% | +0.6% |
| Churn | 1 | +5.8% | -0.5% |
| Churn | 4 | +8.3% | -0.3% |
| Request-cache | 1 | +10.0% | -0.2% |
| Request-cache | 4 | +6.7% | -0.1% |

## Windows x64

| Workload | Workers | Memguard change | system malloc change |
|---|---:|---:|---:|
| Pair | 1 | -8.0% | +43.3% |
| Pair | 4 | +0.9% | +19.9% |
| Churn | 1 | +0.8% | -60.2% |
| Churn | 4 | -0.3% | +12.4% |
| Request-cache | 1 | +5.3% | +0.4% |
| Request-cache | 4 | +4.1% | -2.7% |

Linux showed higher Memguard medians across all six cases while its system-malloc medians stayed within 0.6% of the before values. Windows was much noisier: system-malloc shifts ranged from -60.2% to +43.3%, and Memguard changes were mixed. The Linux results suggest this optimization helped these workloads on that runner; the Windows results do not confirm a cross-platform effect. More runner and hardware repetitions are needed before making a general performance claim. These measurements do not establish the provisional DESIGN.md targets.

The runner verified equal workload settings and matching request-cache logical counts/checksums across allocators, revisions, and repeats. Each one-repeat raw JSON record, generated summary, and host/compiler metadata are preserved in [`linux-x64/`](linux-x64/) and [`windows-x64/`](windows-x64/).