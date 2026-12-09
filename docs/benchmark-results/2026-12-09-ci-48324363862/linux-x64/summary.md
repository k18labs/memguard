# Same-host allocator counter comparison

Before `a7676261fd67569c5ae1f9e8f78bb85f1a406f0c`; after `4e1559e334dd1c867a7a33952b2f5a1f06f1a60e`.
Host: Linux-7.0.0-1018-aws-x86_64-with-glibc2.39; CPU: x86_64; logical processors: 4.
Compiler: c++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0; build: Release.
Repeats: 7; alternating revision order; worker counts: 1, 4.

| Workload | Workers | Allocator | Before median ops/s | After median ops/s | Change | Before min–max | After min–max |
|---|---:|---|---:|---:|---:|---:|---:|
| pair | 1 | system_malloc | 55909493.71 | 55628691.83 | -0.5% | 54751694.22–56352886.28 | 48073028.70–56205952.10 |
| pair | 1 | memguard | 2126612.78 | 2267758.43 | +6.6% | 2029602.50–2146262.63 | 2175525.72–2286066.47 |
| pair | 4 | system_malloc | 132455155.65 | 133276157.86 | +0.6% | 130606253.00–133538203.19 | 132454234.58–133957575.64 |
| pair | 4 | memguard | 820065.07 | 874862.76 | +6.7% | 802663.25–832832.05 | 864454.26–891570.67 |
| churn | 1 | system_malloc | 50384496.69 | 50120112.85 | -0.5% | 47762289.00–50550699.32 | 46352144.19–50514758.01 |
| churn | 1 | memguard | 1750756.91 | 1851692.76 | +5.8% | 1733343.54–1834940.55 | 1830618.44–1861250.46 |
| churn | 4 | system_malloc | 126240291.14 | 125856433.36 | -0.3% | 124352589.33–127074713.10 | 65655484.66–126760204.08 |
| churn | 4 | memguard | 738306.66 | 799471.73 | +8.3% | 707265.35–776337.25 | 758527.70–830348.41 |
| request-cache | 1 | system_malloc | 3418141.76 | 3411926.61 | -0.2% | 3394170.91–3434832.40 | 3396218.16–3425187.50 |
| request-cache | 1 | memguard | 1836217.14 | 2019222.68 | +10.0% | 1818960.13–1841793.95 | 2011916.50–2028156.49 |
| request-cache | 4 | system_malloc | 10687379.66 | 10679226.01 | -0.1% | 10312801.71–10717922.34 | 10644818.39–10707789.72 |
| request-cache | 4 | memguard | 528422.32 | 564065.40 | +6.7% | 523707.54–539298.78 | 544341.71–586859.46 |

Each raw one-repeat command is retained under `raw/`. Timing results are informational; they have no pass/fail threshold.
The request-cache checksums and logical counts must match across allocators and revisions.
