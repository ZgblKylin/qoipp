# tiers-fast benchmark summary (auto-generated)

- generated_utc: 2026-12-24T17:12:56Z
- compiler: g++ 16.2.1 20260810 | flags: -O2 -DNDEBUG -std=c++14 (GCC)
- host: Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz | tsc_ghz: 3.59997 | cpu_pinned: 1
- samples: 51 warmup: 3 | perf_available: True | loadavg start: 0.32 0.80 0.99 1/702 1835922 end: 0.42 0.81 1.00 1/699 1835938

## Tier distribution (full policy, dict=none; bpp includes 32-byte header)

| scenario | bytes | bpp | RUN | INDEX | T2 | T3 | T4 | T5 | T6 | RAW |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/i420 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |
| photo/nv12 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |

## Decode results (median of samples; cycles/B and instr/B per raw input byte)

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | br-miss/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| photo/i420 | memcpy | - | 12.0000 | 17564.1 | 0.136 | 0.146 | 0.00 | 0.0000 | 3.57 |
| photo/i420 | fast-simd-none | none | 7.1282 | 3129.1 | 0.767 | 0.870 | 2.44 | 0.0039 | 1.66 |
| photo/i420 | fast-simd-direct | direct | 7.1282 | 867.5 | 2.766 | 3.202 | 7.05 | 0.0039 | 1.50 |
| photo/i420 | fast-simd-fifo | fifo | 7.1282 | 2637.9 | 0.909 | 1.019 | 2.98 | 0.0038 | 1.61 |
| photo/i420 | tier-scalar-none | none | 6.5078 | 417.0 | 5.754 | 6.635 | 20.22 | 0.0077 | 1.44 |
| photo/i420 | tier-scalar-direct | direct | 6.5078 | 313.6 | 7.650 | 8.585 | 27.05 | 0.0084 | 1.49 |
| photo/i420 | tier-scalar-fifo | fifo | 6.5078 | 398.0 | 6.024 | 6.874 | 20.82 | 0.0074 | 1.46 |
| photo/i420 | tier-swar-none | none | 6.5078 | 406.4 | 5.904 | 6.711 | 23.53 | 0.0073 | 1.18 |
| photo/i420 | tier-swar-direct | direct | 6.5078 | 272.5 | 8.806 | 10.072 | 30.53 | 0.0083 | 1.25 |
| photo/i420 | tier-swar-fifo | fifo | 6.5078 | 350.7 | 6.843 | 7.615 | 24.07 | 0.0075 | 1.32 |
| photo/i420 | tier-simd-none | none | 6.5078 | 1962.9 | 1.222 | 1.398 | 3.99 | 0.0085 | 1.66 |
| photo/i420 | tier-simd-direct | direct | 6.5078 | 709.6 | 3.381 | 3.810 | 10.90 | 0.0076 | 1.26 |
| photo/i420 | tier-simd-fifo | fifo | 6.5078 | 1721.0 | 1.394 | 1.624 | 4.58 | 0.0081 | 1.46 |
| photo/i420 | tier-base-simd-none | none | 7.1282 | 2559.4 | 0.937 | 1.098 | 2.92 | 0.0038 | 1.46 |
| photo/i420 | tier-base-simd-direct | direct | 7.1282 | 787.9 | 3.045 | 3.362 | 9.81 | 0.0036 | 1.40 |
| photo/i420 | tier-base-simd-fifo | fifo | 7.1282 | 2061.7 | 1.163 | 1.337 | 3.47 | 0.0039 | 1.53 |
| photo/nv12 | memcpy | - | 12.0000 | 17022.3 | 0.141 | 0.160 | 0.00 | 0.0000 | 3.87 |
| photo/nv12 | fast-simd-none | none | 7.1282 | 2907.9 | 0.825 | 0.919 | 2.49 | 0.0039 | 1.62 |
| photo/nv12 | fast-simd-direct | direct | 7.1282 | 849.7 | 2.823 | 3.201 | 7.09 | 0.0038 | 1.31 |
| photo/nv12 | fast-simd-fifo | fifo | 7.1282 | 2571.3 | 0.933 | 1.088 | 3.03 | 0.0039 | 1.65 |
| photo/nv12 | tier-scalar-none | none | 6.5078 | 408.2 | 5.877 | 6.543 | 20.26 | 0.0074 | 1.65 |
| photo/nv12 | tier-scalar-direct | direct | 6.5078 | 301.3 | 7.959 | 8.799 | 27.13 | 0.0083 | 1.59 |
| photo/nv12 | tier-scalar-fifo | fifo | 6.5078 | 391.6 | 6.122 | 6.754 | 20.84 | 0.0075 | 1.55 |
| photo/nv12 | tier-swar-none | none | 6.5078 | 384.3 | 6.242 | 6.970 | 23.59 | 0.0075 | 1.64 |
| photo/nv12 | tier-swar-direct | direct | 6.5078 | 258.6 | 9.277 | 10.284 | 30.55 | 0.0083 | 1.40 |
| photo/nv12 | tier-swar-fifo | fifo | 6.5078 | 357.3 | 6.711 | 7.649 | 24.13 | 0.0075 | 1.60 |
| photo/nv12 | tier-simd-none | none | 6.5078 | 1840.9 | 1.303 | 1.454 | 4.05 | 0.0083 | 1.74 |
| photo/nv12 | tier-simd-direct | direct | 6.5078 | 701.0 | 3.421 | 3.787 | 10.98 | 0.0076 | 1.42 |
| photo/nv12 | tier-simd-fifo | fifo | 6.5078 | 1775.7 | 1.351 | 1.533 | 4.63 | 0.0077 | 1.76 |
| photo/nv12 | tier-base-simd-none | none | 7.1282 | 2256.0 | 1.063 | 1.160 | 2.97 | 0.0040 | 1.57 |
| photo/nv12 | tier-base-simd-direct | direct | 7.1282 | 774.8 | 3.097 | 3.388 | 9.84 | 0.0036 | 1.48 |
| photo/nv12 | tier-base-simd-fifo | fifo | 7.1282 | 2194.6 | 1.093 | 1.202 | 3.53 | 0.0041 | 1.69 |

## Encode results

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|
| photo/i420 | tier-enc-none | none | 6.5078 | 1383.9 | 1.732 | 1.931 | 5.18 | 1.65 |
| photo/i420 | tier-enc-direct | direct | 6.5078 | 579.3 | 4.140 | 4.609 | 13.31 | 1.46 |
| photo/i420 | tier-enc-fifo | fifo | 6.5078 | 177.7 | 13.499 | 15.226 | 42.32 | 1.34 |
| photo/i420 | tier-enc-base-none | none | 7.1282 | 2604.5 | 0.921 | 1.039 | 2.51 | 1.65 |
| photo/i420 | tier-enc-base-direct | direct | 7.1282 | 749.3 | 3.201 | 3.499 | 10.52 | 1.54 |
| photo/i420 | tier-enc-base-fifo | fifo | 7.1282 | 189.3 | 12.676 | 14.296 | 39.84 | 1.36 |
| photo/nv12 | tier-enc-none | none | 6.5078 | 1518.6 | 1.579 | 1.828 | 5.24 | 1.65 |
| photo/nv12 | tier-enc-direct | direct | 6.5078 | 565.0 | 4.237 | 4.673 | 13.34 | 1.31 |
| photo/nv12 | tier-enc-fifo | fifo | 6.5078 | 179.6 | 13.359 | 15.105 | 42.46 | 1.32 |
| photo/nv12 | tier-enc-base-none | none | 7.1282 | 2643.9 | 0.907 | 1.059 | 2.65 | 1.52 |
| photo/nv12 | tier-enc-base-direct | direct | 7.1282 | 767.9 | 3.122 | 3.499 | 10.72 | 1.44 |
| photo/nv12 | tier-enc-base-fifo | fifo | 7.1282 | 241.7 | 9.927 | 11.224 | 39.98 | 1.31 |
