# Hosted payload-capacity slack study

The [hosted CI run](https://github.com/k18labs/memguard/actions/runs/48318732671) measured allocator usable-payload capacity on native Ubuntu 24.04 x64 and Windows Server 2022 x64 runners. It used the fragmentation workload's separate post-timing sample of 512 varied allocation sizes, with seven repeats per allocator. The PR head was `5d657c6ea9bcb571721c147a37e7caa8d3bd9edb`; both runner metadata files record the checked-out merge revision `3fa5739eb4e5e09dfd16aa516eee5c7fda4583e3`.

Values below are median bytes of usable payload beyond the requested sizes over the 512-allocation sample. Each platform allocator and Memguard backend had samples in all seven repeats. Linux optional allocators were available; Scudo's usable-size query is intentionally reported as unavailable.

| Backend | Linux x64 slack bytes | Windows x64 slack bytes |
|---|---:|---:|
| system malloc | 4,096 | 0 |
| Memguard Performance | 3,986 | 3,986 |
| Memguard Performance with thread cache | 3,986 | 3,986 |
| Memguard Balanced | 0 | 0 |
| mimalloc | 625,664 | n/a |
| jemalloc | 291,840 | n/a |
| Scudo | n/a | n/a |

The measurement compares request-size-class payload slack only. It excludes allocator metadata, redzones, inaccessible guard pages, reserved address space, and RSS, so it is not a measure of allocator-wide internal fragmentation. Redzones begin immediately after the requested payload, making Balanced slack zero by definition. Platform and optional allocator values use their native usable-size APIs where available. Scudo is left unavailable because replacement-allocator symbol dispatch was not confirmed.

The raw per-scenario JSON, generated summaries, and host/toolchain metadata are preserved in [`linux-x64/`](linux-x64/) and [`windows-x64/`](windows-x64/). Timing values are informational and do not establish the provisional DESIGN.md performance targets.