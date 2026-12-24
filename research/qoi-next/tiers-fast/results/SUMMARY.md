# tiers-fast benchmark summary (auto-generated)

- generated_utc: 2026-12-24T17:10:25Z
- compiler: g++ 16.2.1 20260810 | flags: -O2 -DNDEBUG -std=c++14 (GCC)
- host: Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz | tsc_ghz: 3.59996 | cpu_pinned: 1
- samples: 25 warmup: 3 | perf_available: True | loadavg start: 0.88 1.07 1.10 1/701 1835491 end: 0.94 1.06 1.10 2/697 1835548

## Tier distribution (full policy, dict=none; bpp includes 32-byte header)

| scenario | bytes | bpp | RUN | INDEX | T2 | T3 | T4 | T5 | T6 | RAW |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/rgb24 | 1839096 | 14.0312 | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 1856 (0.94%) | 167604 (85.25%) | 23788 (12.10%) | 288 (0.15%) | 3072 (1.56%) |
| photo/i420 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |
| photo/nv12 | 852996 | 6.5078 | 0 (0.00%) | 0 (0.00%) | 264 (0.27%) | 27827 (28.31%) | 63888 (64.99%) | 4277 (4.35%) | 0 (0.00%) | 2048 (2.08%) |
| ui/nv12 | 286084 | 2.1826 | 83210 (84.65%) | 0 (0.00%) | 576 (0.59%) | 1989 (2.02%) | 1723 (1.75%) | 2061 (2.10%) | 201 (0.20%) | 8544 (8.69%) |
| noise/nv12 | 1671200 | 12.7502 | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 0 (0.00%) | 98304 (100.00%) |
| real/win_img28/i420 | 5419392 | 4.7043 | 141100 (16.33%) | 0 (0.00%) | 261337 (30.25%) | 262671 (30.40%) | 113108 (13.09%) | 38499 (4.46%) | 28107 (3.25%) | 19178 (2.22%) |
| real/win_img28/nv12 | 5419392 | 4.7043 | 141100 (16.33%) | 0 (0.00%) | 261337 (30.25%) | 262671 (30.40%) | 113108 (13.09%) | 38499 (4.46%) | 28107 (3.25%) | 19178 (2.22%) |

## Decode results (median of samples; cycles/B and instr/B per raw input byte)

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | br-miss/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| photo/rgb24 | memcpy | - | 24.0000 | 3657.4 | 0.327 | 0.382 | 0.00 | 0.0000 | 1.76 |
| photo/rgb24 | fast-simd-none | none | 15.1572 | 602.2 | 1.991 | 2.166 | 6.83 | 0.0107 | 1.46 |
| photo/rgb24 | fast-simd-direct | direct | 15.1572 | 298.6 | 4.018 | 4.278 | 11.45 | 0.0086 | 1.24 |
| photo/rgb24 | fast-simd-fifo | fifo | 15.1572 | 572.9 | 2.092 | 2.340 | 7.32 | 0.0106 | 1.24 |
| photo/rgb24 | tier-scalar-none | none | 14.0312 | 179.3 | 6.692 | 7.116 | 24.26 | 0.0093 | 1.25 |
| photo/rgb24 | tier-scalar-direct | direct | 14.0312 | 137.1 | 8.752 | 9.450 | 31.12 | 0.0094 | 1.25 |
| photo/rgb24 | tier-scalar-fifo | fifo | 14.0312 | 184.3 | 6.509 | 7.356 | 24.84 | 0.0092 | 1.28 |
| photo/rgb24 | tier-swar-none | none | 14.0312 | 158.9 | 7.550 | 8.176 | 27.58 | 0.0091 | 1.16 |
| photo/rgb24 | tier-swar-direct | direct | 14.0312 | 113.5 | 10.571 | 11.262 | 34.66 | 0.0098 | 1.13 |
| photo/rgb24 | tier-swar-fifo | fifo | 14.0312 | 149.4 | 8.027 | 8.629 | 28.16 | 0.0091 | 1.23 |
| photo/rgb24 | tier-simd-none | none | 14.0312 | 502.8 | 2.386 | 2.608 | 7.93 | 0.0119 | 1.31 |
| photo/rgb24 | tier-simd-direct | direct | 14.0312 | 250.5 | 4.786 | 5.135 | 14.79 | 0.0097 | 1.23 |
| photo/rgb24 | tier-simd-fifo | fifo | 14.0312 | 484.6 | 2.474 | 2.665 | 8.53 | 0.0107 | 1.46 |
| photo/rgb24 | tier-base-simd-none | none | 15.1572 | 544.4 | 2.202 | 2.469 | 7.44 | 0.0100 | 1.43 |
| photo/rgb24 | tier-base-simd-direct | direct | 15.1572 | 257.1 | 4.665 | 4.954 | 14.23 | 0.0083 | 1.21 |
| photo/rgb24 | tier-base-simd-fifo | fifo | 15.1572 | 497.6 | 2.409 | 2.604 | 7.96 | 0.0091 | 1.22 |
| photo/i420 | memcpy | - | 12.0000 | 16156.8 | 0.148 | 0.150 | 0.00 | 0.0000 | 2.55 |
| photo/i420 | fast-simd-none | none | 7.1282 | 3458.4 | 0.694 | 0.842 | 2.44 | 0.0039 | 1.70 |
| photo/i420 | fast-simd-direct | direct | 7.1282 | 1032.1 | 2.325 | 2.792 | 7.05 | 0.0038 | 1.56 |
| photo/i420 | fast-simd-fifo | fifo | 7.1282 | 2918.4 | 0.822 | 0.969 | 2.98 | 0.0038 | 1.64 |
| photo/i420 | tier-scalar-none | none | 6.5078 | 424.2 | 5.654 | 6.570 | 20.22 | 0.0074 | 1.22 |
| photo/i420 | tier-scalar-direct | direct | 6.5078 | 309.2 | 7.757 | 8.902 | 27.05 | 0.0099 | 1.23 |
| photo/i420 | tier-scalar-fifo | fifo | 6.5078 | 402.4 | 5.963 | 6.847 | 20.82 | 0.0074 | 1.15 |
| photo/i420 | tier-swar-none | none | 6.5078 | 406.7 | 5.899 | 6.792 | 23.53 | 0.0075 | 1.19 |
| photo/i420 | tier-swar-direct | direct | 6.5078 | 273.6 | 8.766 | 10.399 | 30.53 | 0.0081 | 1.16 |
| photo/i420 | tier-swar-fifo | fifo | 6.5078 | 378.3 | 6.342 | 7.538 | 24.07 | 0.0073 | 1.19 |
| photo/i420 | tier-simd-none | none | 6.5078 | 2016.1 | 1.189 | 1.380 | 3.99 | 0.0085 | 1.62 |
| photo/i420 | tier-simd-direct | direct | 6.5078 | 734.3 | 3.264 | 3.841 | 10.90 | 0.0076 | 1.20 |
| photo/i420 | tier-simd-fifo | fifo | 6.5078 | 1789.4 | 1.341 | 1.617 | 4.58 | 0.0081 | 1.38 |
| photo/i420 | tier-base-simd-none | none | 7.1282 | 2628.7 | 0.913 | 1.106 | 2.92 | 0.0038 | 1.59 |
| photo/i420 | tier-base-simd-direct | direct | 7.1282 | 816.7 | 2.937 | 3.389 | 9.81 | 0.0035 | 1.41 |
| photo/i420 | tier-base-simd-fifo | fifo | 7.1282 | 2052.0 | 1.168 | 1.357 | 3.47 | 0.0040 | 1.58 |
| photo/nv12 | memcpy | - | 12.0000 | 17924.4 | 0.134 | 0.152 | 0.00 | 0.0000 | 2.36 |
| photo/nv12 | fast-simd-none | none | 7.1282 | 3249.4 | 0.738 | 0.873 | 2.49 | 0.0039 | 1.33 |
| photo/nv12 | fast-simd-direct | direct | 7.1282 | 897.3 | 2.670 | 2.829 | 7.09 | 0.0038 | 1.39 |
| photo/nv12 | fast-simd-fifo | fifo | 7.1282 | 2487.7 | 0.965 | 1.062 | 3.03 | 0.0039 | 1.40 |
| photo/nv12 | tier-scalar-none | none | 6.5078 | 402.4 | 5.960 | 6.707 | 20.26 | 0.0076 | 1.32 |
| photo/nv12 | tier-scalar-direct | direct | 6.5078 | 318.3 | 7.537 | 8.510 | 27.13 | 0.0083 | 1.31 |
| photo/nv12 | tier-scalar-fifo | fifo | 6.5078 | 421.3 | 5.694 | 6.765 | 20.84 | 0.0074 | 1.40 |
| photo/nv12 | tier-swar-none | none | 6.5078 | 379.1 | 6.331 | 7.024 | 23.59 | 0.0076 | 1.36 |
| photo/nv12 | tier-swar-direct | direct | 6.5078 | 255.4 | 9.393 | 10.316 | 30.55 | 0.0087 | 1.16 |
| photo/nv12 | tier-swar-fifo | fifo | 6.5078 | 334.7 | 7.167 | 7.873 | 24.13 | 0.0076 | 1.28 |
| photo/nv12 | tier-simd-none | none | 6.5078 | 1629.5 | 1.470 | 1.571 | 4.05 | 0.0083 | 1.30 |
| photo/nv12 | tier-simd-direct | direct | 6.5078 | 674.5 | 3.553 | 4.070 | 10.98 | 0.0076 | 1.21 |
| photo/nv12 | tier-simd-fifo | fifo | 6.5078 | 1784.5 | 1.343 | 1.572 | 4.63 | 0.0077 | 1.60 |
| photo/nv12 | tier-base-simd-none | none | 7.1282 | 2486.0 | 0.965 | 1.133 | 2.97 | 0.0040 | 1.71 |
| photo/nv12 | tier-base-simd-direct | direct | 7.1282 | 798.1 | 3.005 | 3.320 | 9.84 | 0.0035 | 1.21 |
| photo/nv12 | tier-base-simd-fifo | fifo | 7.1282 | 2454.5 | 0.978 | 1.144 | 3.53 | 0.0041 | 2.09 |
| ui/nv12 | memcpy | - | 12.0000 | 10678.0 | 0.224 | 0.282 | 0.00 | 0.0000 | 1.84 |
| ui/nv12 | fast-simd-none | none | 2.3135 | 2060.9 | 1.163 | 1.374 | 3.99 | 0.0009 | 1.86 |
| ui/nv12 | fast-simd-direct | direct | 0.9636 | 2129.5 | 1.126 | 1.322 | 4.21 | 0.0009 | 1.65 |
| ui/nv12 | fast-simd-fifo | fifo | 0.7543 | 2137.3 | 1.122 | 1.321 | 3.88 | 0.0010 | 1.77 |
| ui/nv12 | tier-scalar-none | none | 2.1826 | 1584.4 | 1.511 | 1.527 | 4.43 | 0.0019 | 1.36 |
| ui/nv12 | tier-scalar-direct | direct | 0.9499 | 1845.8 | 1.299 | 1.474 | 3.39 | 0.0010 | 1.33 |
| ui/nv12 | tier-scalar-fifo | fifo | 0.7537 | 2474.8 | 0.969 | 1.187 | 3.15 | 0.0010 | 1.57 |
| ui/nv12 | tier-swar-none | none | 2.1826 | 1609.5 | 1.489 | 1.777 | 4.63 | 0.0019 | 1.45 |
| ui/nv12 | tier-swar-direct | direct | 0.9499 | 1865.8 | 1.285 | 1.489 | 3.40 | 0.0010 | 1.20 |
| ui/nv12 | tier-swar-fifo | fifo | 0.7537 | 2448.8 | 0.980 | 1.201 | 3.09 | 0.0010 | 1.48 |
| ui/nv12 | tier-simd-none | none | 2.1826 | 1084.4 | 2.211 | 2.645 | 7.36 | 0.0010 | 1.33 |
| ui/nv12 | tier-simd-direct | direct | 0.9499 | 1033.5 | 2.320 | 2.742 | 7.76 | 0.0012 | 1.43 |
| ui/nv12 | tier-simd-fifo | fifo | 0.7537 | 1155.7 | 2.075 | 2.536 | 7.36 | 0.0010 | 1.38 |
| ui/nv12 | tier-base-simd-none | none | 2.3135 | 1139.0 | 2.103 | 2.477 | 7.20 | 0.0009 | 1.59 |
| ui/nv12 | tier-base-simd-direct | direct | 0.9636 | 1012.8 | 2.368 | 2.749 | 7.74 | 0.0012 | 1.30 |
| ui/nv12 | tier-base-simd-fifo | fifo | 0.7543 | 1118.1 | 2.146 | 2.578 | 7.36 | 0.0010 | 1.61 |
| noise/nv12 | memcpy | - | 12.0000 | 11385.2 | 0.210 | 0.249 | 0.00 | 0.0000 | 2.13 |
| noise/nv12 | fast-simd-none | none | 12.7502 | 1629.5 | 1.471 | 1.612 | 3.99 | 0.0004 | 1.27 |
| noise/nv12 | fast-simd-direct | direct | 12.7502 | 782.2 | 3.068 | 3.323 | 9.24 | 0.0004 | 1.38 |
| noise/nv12 | fast-simd-fifo | fifo | 12.7502 | 1653.6 | 1.450 | 1.536 | 4.30 | 0.0004 | 1.83 |
| noise/nv12 | tier-scalar-none | none | 12.7502 | 2181.4 | 1.100 | 1.289 | 3.64 | 0.0004 | 1.74 |
| noise/nv12 | tier-scalar-direct | direct | 12.7502 | 683.6 | 3.507 | 3.868 | 10.20 | 0.0004 | 1.22 |
| noise/nv12 | tier-scalar-fifo | fifo | 12.7502 | 1635.1 | 1.467 | 1.605 | 4.01 | 0.0004 | 1.45 |
| noise/nv12 | tier-swar-none | none | 12.7502 | 1658.4 | 1.446 | 1.566 | 3.60 | 0.0004 | 1.22 |
| noise/nv12 | tier-swar-direct | direct | 12.7502 | 692.0 | 3.466 | 3.926 | 10.19 | 0.0004 | 1.43 |
| noise/nv12 | tier-swar-fifo | fifo | 12.7502 | 1778.8 | 1.348 | 1.525 | 3.96 | 0.0004 | 1.80 |
| noise/nv12 | tier-simd-none | none | 12.7502 | 975.9 | 2.456 | 2.458 | 7.76 | 0.0004 | 1.20 |
| noise/nv12 | tier-simd-direct | direct | 12.7502 | 512.6 | 4.679 | 5.173 | 14.65 | 0.0004 | 1.32 |
| noise/nv12 | tier-simd-fifo | fifo | 12.7502 | 948.3 | 2.528 | 2.871 | 8.19 | 0.0004 | 1.43 |
| noise/nv12 | tier-base-simd-none | none | 12.7502 | 974.9 | 2.457 | 2.644 | 7.76 | 0.0004 | 1.44 |
| noise/nv12 | tier-base-simd-direct | direct | 12.7502 | 503.2 | 4.764 | 5.521 | 14.65 | 0.0004 | 1.31 |
| noise/nv12 | tier-base-simd-fifo | fifo | 12.7502 | 988.6 | 2.425 | 2.714 | 8.19 | 0.0004 | 1.45 |
| real/win_img28/i420 | memcpy | - | 12.0000 | 7078.3 | 0.338 | 0.409 | 0.11 | 0.0000 | 2.13 |
| real/win_img28/i420 | fast-simd-none | none | 5.4585 | 889.7 | 2.697 | 2.972 | 7.13 | 0.0203 | 1.28 |
| real/win_img28/i420 | fast-simd-direct | direct | 5.4016 | 569.0 | 4.217 | 4.835 | 10.60 | 0.0208 | 1.28 |
| real/win_img28/i420 | fast-simd-fifo | fifo | 5.3955 | 912.2 | 2.630 | 3.116 | 7.34 | 0.0215 | 1.32 |
| real/win_img28/i420 | tier-scalar-none | none | 4.7043 | 334.1 | 7.183 | 8.403 | 17.49 | 0.0294 | 1.16 |
| real/win_img28/i420 | tier-scalar-direct | direct | 4.6496 | 295.1 | 8.132 | 9.498 | 22.82 | 0.0310 | 1.35 |
| real/win_img28/i420 | tier-scalar-fifo | fifo | 4.6436 | 347.4 | 6.909 | 7.926 | 17.64 | 0.0303 | 1.14 |
| real/win_img28/i420 | tier-swar-none | none | 4.7043 | 375.1 | 6.397 | 7.457 | 20.23 | 0.0290 | 1.45 |
| real/win_img28/i420 | tier-swar-direct | direct | 4.6496 | 267.2 | 8.983 | 10.568 | 25.61 | 0.0306 | 1.20 |
| real/win_img28/i420 | tier-swar-fifo | fifo | 4.6436 | 344.5 | 6.966 | 7.749 | 20.28 | 0.0302 | 1.46 |
| real/win_img28/i420 | tier-simd-none | none | 4.7043 | 904.1 | 2.654 | 3.038 | 6.96 | 0.0279 | 1.43 |
| real/win_img28/i420 | tier-simd-direct | direct | 4.6496 | 505.5 | 4.747 | 5.485 | 12.94 | 0.0309 | 1.38 |
| real/win_img28/i420 | tier-simd-fifo | fifo | 4.6436 | 807.0 | 2.973 | 3.408 | 7.48 | 0.0294 | 1.48 |
| real/win_img28/i420 | tier-base-simd-none | none | 5.4585 | 1060.7 | 2.262 | 2.551 | 5.70 | 0.0191 | 1.18 |
| real/win_img28/i420 | tier-base-simd-direct | direct | 5.4016 | 592.7 | 4.049 | 4.694 | 11.62 | 0.0212 | 1.34 |
| real/win_img28/i420 | tier-base-simd-fifo | fifo | 5.3955 | 1036.3 | 2.315 | 2.753 | 6.19 | 0.0207 | 1.37 |
| real/win_img28/nv12 | memcpy | - | 12.0000 | 8165.1 | 0.293 | 0.333 | 0.11 | 0.0000 | 1.31 |
| real/win_img28/nv12 | fast-simd-none | none | 5.4585 | 1031.3 | 2.327 | 2.759 | 7.26 | 0.0207 | 1.28 |
| real/win_img28/nv12 | fast-simd-direct | direct | 5.4016 | 606.3 | 3.958 | 4.475 | 10.69 | 0.0206 | 1.15 |
| real/win_img28/nv12 | fast-simd-fifo | fifo | 5.3955 | 931.3 | 2.576 | 2.959 | 7.47 | 0.0214 | 1.33 |
| real/win_img28/nv12 | tier-scalar-none | none | 4.7043 | 387.2 | 6.198 | 7.301 | 17.57 | 0.0292 | 1.11 |
| real/win_img28/nv12 | tier-scalar-direct | direct | 4.6496 | 322.7 | 7.436 | 8.586 | 22.91 | 0.0303 | 1.33 |
| real/win_img28/nv12 | tier-scalar-fifo | fifo | 4.6436 | 396.7 | 6.049 | 7.145 | 17.72 | 0.0300 | 1.27 |
| real/win_img28/nv12 | tier-swar-none | none | 4.7043 | 387.6 | 6.191 | 7.067 | 20.31 | 0.0291 | 1.18 |
| real/win_img28/nv12 | tier-swar-direct | direct | 4.6496 | 300.4 | 7.989 | 9.379 | 25.65 | 0.0308 | 1.34 |
| real/win_img28/nv12 | tier-swar-fifo | fifo | 4.6436 | 376.5 | 6.374 | 7.304 | 20.35 | 0.0303 | 1.30 |
| real/win_img28/nv12 | tier-simd-none | none | 4.7043 | 962.9 | 2.492 | 2.945 | 7.05 | 0.0279 | 1.40 |
| real/win_img28/nv12 | tier-simd-direct | direct | 4.6496 | 534.0 | 4.494 | 5.293 | 12.91 | 0.0309 | 1.22 |
| real/win_img28/nv12 | tier-simd-fifo | fifo | 4.6436 | 864.7 | 2.775 | 3.192 | 7.55 | 0.0294 | 1.24 |
| real/win_img28/nv12 | tier-base-simd-none | none | 5.4585 | 1186.4 | 2.022 | 2.336 | 5.79 | 0.0192 | 1.35 |
| real/win_img28/nv12 | tier-base-simd-direct | direct | 5.4016 | 625.0 | 3.840 | 4.442 | 11.60 | 0.0213 | 1.22 |
| real/win_img28/nv12 | tier-base-simd-fifo | fifo | 5.3955 | 1016.2 | 2.361 | 2.662 | 6.26 | 0.0217 | 1.48 |

## Encode results

| scenario | op | dict | bpp | MP/s | TSC cyc/B | HW cyc/B | instr/B | p95/med |
|---|---|---|---:|---:|---:|---:|---:|---:|
| photo/rgb24 | tier-enc-none | none | 14.0312 | 408.8 | 2.935 | 3.102 | 9.36 | 1.33 |
| photo/rgb24 | tier-enc-direct | direct | 14.0312 | 235.2 | 5.099 | 5.461 | 17.48 | 1.27 |
| photo/rgb24 | tier-enc-fifo | fifo | 14.0312 | 102.9 | 11.664 | 12.591 | 46.75 | 1.25 |
| photo/rgb24 | tier-enc-base-none | none | 15.1572 | 512.1 | 2.342 | 2.585 | 6.75 | 1.29 |
| photo/rgb24 | tier-enc-base-direct | direct | 15.1572 | 272.6 | 4.399 | 4.755 | 14.79 | 1.21 |
| photo/rgb24 | tier-enc-base-fifo | fifo | 15.1572 | 79.9 | 15.009 | 15.771 | 44.08 | 1.13 |
| photo/i420 | tier-enc-none | none | 6.5078 | 1517.7 | 1.581 | 1.857 | 5.18 | 1.37 |
| photo/i420 | tier-enc-direct | direct | 6.5078 | 616.5 | 3.891 | 4.364 | 13.31 | 1.47 |
| photo/i420 | tier-enc-fifo | fifo | 6.5078 | 175.4 | 13.678 | 14.707 | 42.32 | 1.16 |
| photo/i420 | tier-enc-base-none | none | 7.1282 | 2694.2 | 0.891 | 0.977 | 2.51 | 1.22 |
| photo/i420 | tier-enc-base-direct | direct | 7.1282 | 778.4 | 3.083 | 3.342 | 10.52 | 1.19 |
| photo/i420 | tier-enc-base-fifo | fifo | 7.1282 | 189.8 | 12.640 | 13.869 | 39.84 | 1.18 |
| photo/nv12 | tier-enc-none | none | 6.5078 | 1435.2 | 1.671 | 1.924 | 5.24 | 2.01 |
| photo/nv12 | tier-enc-direct | direct | 6.5078 | 643.8 | 3.727 | 4.320 | 13.34 | 1.76 |
| photo/nv12 | tier-enc-fifo | fifo | 6.5078 | 172.5 | 13.910 | 15.557 | 42.46 | 1.30 |
| photo/nv12 | tier-enc-base-none | none | 7.1282 | 2512.8 | 0.954 | 1.027 | 2.65 | 1.45 |
| photo/nv12 | tier-enc-base-direct | direct | 7.1282 | 782.1 | 3.066 | 3.422 | 10.72 | 1.56 |
| photo/nv12 | tier-enc-base-fifo | fifo | 7.1282 | 226.1 | 10.614 | 11.863 | 39.98 | 1.25 |
| ui/nv12 | tier-enc-none | none | 2.1826 | 4874.8 | 0.492 | 0.543 | 1.69 | 2.02 |
| ui/nv12 | tier-enc-direct | direct | 0.9499 | 3589.8 | 0.668 | 0.761 | 2.31 | 1.59 |
| ui/nv12 | tier-enc-fifo | fifo | 0.7537 | 2741.4 | 0.874 | 0.964 | 2.51 | 1.55 |
| ui/nv12 | tier-enc-base-none | none | 2.3135 | 6624.0 | 0.360 | 0.403 | 1.11 | 2.14 |
| ui/nv12 | tier-enc-base-direct | direct | 0.9636 | 3071.4 | 0.781 | 0.773 | 2.25 | 1.51 |
| ui/nv12 | tier-enc-base-fifo | fifo | 0.7543 | 3456.1 | 0.694 | 0.774 | 2.51 | 2.25 |
| noise/nv12 | tier-enc-none | none | 12.7502 | 2064.5 | 1.161 | 1.329 | 3.72 | 2.65 |
| noise/nv12 | tier-enc-direct | direct | 12.7502 | 623.3 | 3.848 | 4.382 | 11.84 | 1.26 |
| noise/nv12 | tier-enc-fifo | fifo | 12.7502 | 162.2 | 14.789 | 17.516 | 40.97 | 1.26 |
| noise/nv12 | tier-enc-base-none | none | 12.7502 | 3003.7 | 0.798 | 0.929 | 2.29 | 2.02 |
| noise/nv12 | tier-enc-base-direct | direct | 12.7502 | 716.7 | 3.345 | 3.877 | 10.36 | 1.59 |
| noise/nv12 | tier-enc-base-fifo | fifo | 12.7502 | 208.0 | 11.533 | 13.176 | 39.47 | 1.33 |
| real/win_img28/i420 | tier-enc-none | none | 4.7043 | 683.9 | 3.509 | 4.088 | 8.29 | 1.30 |
| real/win_img28/i420 | tier-enc-direct | direct | 4.6496 | 400.6 | 5.990 | 6.864 | 14.90 | 1.27 |
| real/win_img28/i420 | tier-enc-fifo | fifo | 4.6436 | 159.2 | 15.074 | 17.539 | 38.87 | 1.24 |
| real/win_img28/i420 | tier-enc-base-none | none | 5.4585 | 895.3 | 2.680 | 3.043 | 5.31 | 1.20 |
| real/win_img28/i420 | tier-enc-base-direct | direct | 5.4016 | 500.3 | 4.797 | 5.505 | 11.86 | 1.25 |
| real/win_img28/i420 | tier-enc-base-fifo | fifo | 5.3955 | 168.1 | 14.273 | 16.405 | 35.99 | 1.19 |
| real/win_img28/nv12 | tier-enc-none | none | 4.7043 | 693.5 | 3.460 | 4.018 | 8.40 | 1.27 |
| real/win_img28/nv12 | tier-enc-direct | direct | 4.6496 | 453.4 | 5.293 | 6.189 | 14.98 | 1.45 |
| real/win_img28/nv12 | tier-enc-fifo | fifo | 4.6436 | 165.8 | 14.475 | 16.625 | 39.03 | 1.36 |
| real/win_img28/nv12 | tier-enc-base-none | none | 5.4585 | 904.7 | 2.652 | 2.922 | 5.49 | 1.36 |
| real/win_img28/nv12 | tier-enc-base-direct | direct | 5.4016 | 561.0 | 4.277 | 4.879 | 12.08 | 1.37 |
| real/win_img28/nv12 | tier-enc-base-fifo | fifo | 5.3955 | 225.8 | 10.629 | 12.287 | 36.14 | 1.38 |
