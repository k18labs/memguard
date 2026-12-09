# Same-host allocator counter comparison

Before `a7676261fd67569c5ae1f9e8f78bb85f1a406f0c`; after `4e1559e334dd1c867a7a33952b2f5a1f06f1a60e`.
Host: Windows-2022Server-10.0.20348-SP0; CPU: Intel64 Family 6 Model 207 Stepping 2, GenuineIntel; logical processors: 4.
Compiler: CMake default compiler for windows-2022; build: Release.
Repeats: 7; alternating revision order; worker counts: 1, 4.

| Workload | Workers | Allocator | Before median ops/s | After median ops/s | Change | Before min–max | After min–max |
|---|---:|---|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 9890463.12 | 14168319.64 | +43.3% | 8983273.15–15242624.48 | 9116933.79–15453323.24 |
| pair | 1 | memguard | 852042.41 | 784081.27 | -8.0% | 514832.98–893991.39 | 684168.85–893167.76 |
| pair | 4 | system_malloc | 6264187.41 | 7512040.39 | +19.9% | 5390199.94–8363800.22 | 6223932.42–8206079.27 |
| pair | 4 | memguard | 371447.64 | 374616.46 | +0.9% | 339213.46–387038.51 | 334652.69–394370.23 |
| churn | 1 | system_malloc | 13256358.08 | 5272732.07 | -60.2% | 5147872.64–15523129.46 | 4926448.13–15343188.77 |
| churn | 1 | memguard | 631441.49 | 636210.22 | +0.8% | 612899.45–640130.28 | 615844.89–649709.26 |
| churn | 4 | system_malloc | 8902034.23 | 10007468.07 | +12.4% | 8484408.84–11749759.50 | 6993465.48–11526762.98 |
| churn | 4 | memguard | 348661.57 | 347444.50 | -0.3% | 327161.42–363683.51 | 341625.60–361132.45 |
| request-cache | 1 | system_malloc | 2150500.64 | 2158456.62 | +0.4% | 1987589.49–2160667.21 | 2135848.51–2162592.34 |
| request-cache | 1 | memguard | 680665.69 | 717009.33 | +5.3% | 662324.47–684772.04 | 684153.63–719659.51 |
| request-cache | 4 | system_malloc | 5483327.94 | 5336962.47 | -2.7% | 4940906.76–5529948.82 | 4748552.29–5474322.69 |
| request-cache | 4 | memguard | 486200.06 | 505993.36 | +4.1% | 480230.47–490677.62 | 502672.71–511742.97 |

Each raw one-repeat command is retained under `raw/`. Timing results are informational; they have no pass/fail threshold.
The request-cache checksums and logical counts must match across allocators and revisions.
