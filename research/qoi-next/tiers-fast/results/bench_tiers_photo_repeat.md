# tiers-fast benchmark summary (auto-generated)

- generated_utc: 2026-12-24T17:11:42Z
- compiler: g++ 16.2.1 20260810 | flags: -O2 -DNDEBUG -std=c++14 (GCC)
- host: Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz | tsc_ghz: 3.59997 | cpu_pinned: 1
- samples: 25 warmup: 3 | perf_available: True | loadavg start: 0.59 0.96 1.06 1/702 1835708 end: 0.65 0.96 1.06 1/698 1835724

## Tier distribution (full policy, dict=none; bpp includes 32-byte header)

| scenario | bytes | bpp | RUN | INDEX | T2 | T3 | T4 | T5 | T6 | RAW |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/i420 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |
| photo/nv12 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |

## Decode results (median of samples; cycles/B and instr/B per raw input byte)

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | br-miss/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| photo/i420 | memcpy | - | 12.0000 | 16967.2 | 0.141 | 0.156 | 0.00 | 0.0000 | 2.52 |
| photo/i420 | fast-simd-none | none | 7.1282 | 3139.4 | 0.764 | 0.869 | 2.44 | 0.0039 | 1.34 |
| photo/i420 | fast-simd-direct | direct | 7.1282 | 907.4 | 2.643 | 2.902 | 7.05 | 0.0039 | 1.47 |
| photo/i420 | fast-simd-fifo | fifo | 7.1282 | 2601.9 | 0.920 | 1.069 | 2.98 | 0.0038 | 1.58 |
| photo/i420 | tier-scalar-none | none | 6.5078 | 387.5 | 6.189 | 6.726 | 20.22 | 0.0075 | 1.24 |
| photo/i420 | tier-scalar-direct | direct | 6.5078 | 303.6 | 7.900 | 8.819 | 27.05 | 0.0084 | 1.30 |
| photo/i420 | tier-scalar-fifo | fifo | 6.5078 | 380.0 | 6.311 | 7.052 | 20.82 | 0.0075 | 1.25 |
| photo/i420 | tier-swar-none | none | 6.5078 | 382.0 | 6.277 | 6.934 | 23.53 | 0.0075 | 1.33 |
| photo/i420 | tier-swar-direct | direct | 6.5078 | 263.0 | 9.124 | 10.085 | 30.53 | 0.0084 | 1.26 |
| photo/i420 | tier-swar-fifo | fifo | 6.5078 | 342.5 | 7.002 | 7.962 | 24.07 | 0.0075 | 1.30 |
| photo/i420 | tier-simd-none | none | 6.5078 | 1803.5 | 1.330 | 1.454 | 3.99 | 0.0085 | 1.36 |
| photo/i420 | tier-simd-direct | direct | 6.5078 | 655.2 | 3.662 | 3.834 | 10.90 | 0.0077 | 1.38 |
| photo/i420 | tier-simd-fifo | fifo | 6.5078 | 1635.6 | 1.467 | 1.655 | 4.58 | 0.0081 | 1.73 |
| photo/i420 | tier-base-simd-none | none | 7.1282 | 2426.1 | 0.989 | 1.102 | 2.92 | 0.0038 | 1.56 |
| photo/i420 | tier-base-simd-direct | direct | 7.1282 | 812.6 | 2.952 | 3.386 | 9.81 | 0.0036 | 1.23 |
| photo/i420 | tier-base-simd-fifo | fifo | 7.1282 | 1926.5 | 1.245 | 1.370 | 3.47 | 0.0040 | 1.32 |
| photo/nv12 | memcpy | - | 12.0000 | 17893.8 | 0.134 | 0.152 | 0.00 | 0.0000 | 2.58 |
| photo/nv12 | fast-simd-none | none | 7.1282 | 2957.1 | 0.810 | 0.923 | 2.49 | 0.0039 | 1.38 |
| photo/nv12 | fast-simd-direct | direct | 7.1282 | 944.4 | 2.538 | 2.875 | 7.09 | 0.0038 | 1.27 |
| photo/nv12 | fast-simd-fifo | fifo | 7.1282 | 2557.5 | 0.937 | 1.123 | 3.03 | 0.0039 | 1.54 |
| photo/nv12 | tier-scalar-none | none | 6.5078 | 417.1 | 5.754 | 6.469 | 20.26 | 0.0073 | 1.20 |
| photo/nv12 | tier-scalar-direct | direct | 6.5078 | 326.9 | 7.337 | 8.490 | 27.13 | 0.0081 | 1.43 |
| photo/nv12 | tier-scalar-fifo | fifo | 6.5078 | 407.0 | 5.894 | 6.775 | 20.84 | 0.0074 | 1.38 |
| photo/nv12 | tier-swar-none | none | 6.5078 | 398.8 | 6.016 | 6.983 | 23.59 | 0.0074 | 1.14 |
| photo/nv12 | tier-swar-direct | direct | 6.5078 | 275.4 | 8.712 | 10.072 | 30.55 | 0.0083 | 1.18 |
| photo/nv12 | tier-swar-fifo | fifo | 6.5078 | 360.0 | 6.666 | 7.791 | 24.13 | 0.0075 | 1.09 |
| photo/nv12 | tier-simd-none | none | 6.5078 | 1951.6 | 1.229 | 1.430 | 4.05 | 0.0083 | 1.36 |
| photo/nv12 | tier-simd-direct | direct | 6.5078 | 697.1 | 3.440 | 3.836 | 10.98 | 0.0076 | 1.14 |
| photo/nv12 | tier-simd-fifo | fifo | 6.5078 | 1808.5 | 1.326 | 1.548 | 4.63 | 0.0077 | 1.41 |
| photo/nv12 | tier-base-simd-none | none | 7.1282 | 2219.2 | 1.081 | 1.138 | 2.97 | 0.0040 | 1.49 |
| photo/nv12 | tier-base-simd-direct | direct | 7.1282 | 804.9 | 2.981 | 3.364 | 9.84 | 0.0035 | 1.27 |
| photo/nv12 | tier-base-simd-fifo | fifo | 7.1282 | 2343.2 | 1.024 | 1.180 | 3.53 | 0.0041 | 1.42 |

## Encode results

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|
| photo/i420 | tier-enc-none | none | 6.5078 | 1400.5 | 1.713 | 1.891 | 5.18 | 1.29 |
| photo/i420 | tier-enc-direct | direct | 6.5078 | 649.4 | 3.694 | 4.351 | 13.31 | 1.20 |
| photo/i420 | tier-enc-fifo | fifo | 6.5078 | 187.1 | 12.823 | 14.712 | 42.32 | 1.12 |
| photo/i420 | tier-enc-base-none | none | 7.1282 | 2806.7 | 0.855 | 1.002 | 2.51 | 1.48 |
| photo/i420 | tier-enc-base-direct | direct | 7.1282 | 774.5 | 3.099 | 3.388 | 10.52 | 1.13 |
| photo/i420 | tier-enc-base-fifo | fifo | 7.1282 | 197.4 | 12.158 | 13.849 | 39.84 | 1.08 |
| photo/nv12 | tier-enc-none | none | 6.5078 | 1487.1 | 1.614 | 1.786 | 5.24 | 1.26 |
| photo/nv12 | tier-enc-direct | direct | 6.5078 | 640.1 | 3.748 | 4.377 | 13.34 | 1.25 |
| photo/nv12 | tier-enc-fifo | fifo | 6.5078 | 183.8 | 13.056 | 14.794 | 42.46 | 1.30 |
| photo/nv12 | tier-enc-base-none | none | 7.1282 | 2768.9 | 0.866 | 1.007 | 2.65 | 1.87 |
| photo/nv12 | tier-enc-base-direct | direct | 7.1282 | 768.0 | 3.124 | 3.406 | 10.72 | 1.43 |
| photo/nv12 | tier-enc-base-fifo | fifo | 7.1282 | 248.7 | 9.644 | 10.996 | 39.98 | 1.19 |
