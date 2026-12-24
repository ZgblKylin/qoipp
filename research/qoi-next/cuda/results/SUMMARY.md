# CUDA 原型结果摘要（自动生成）

由 make_tables.py 从 research/qoi-next/cuda/results/cuda_bench.json、cuda_bench_repeat.json 与 manifest.json 生成。时间单位为 us，吞吐为 MP/s（按原始帧像素数）。

| 运行 | device | SM | driver/runtime | samples/warmup | 校验 |
| --- | --- | ---: | --- | --- | --- |
| 主测量 cuda_bench.json | NVIDIA GeForce RTX 2080 Ti (sm_7.5) | 68 | 13050/13050 | 25/3 | PASS |
| 重复测量 cuda_bench_repeat.json | NVIDIA GeForce RTX 2080 Ti (sm_7.5) | 68 | 13050/13050 | 25/3 | PASS |

## 输入数据与标签分布

| 场景 | 尺寸 | raw 字节 | 码流字节 | bpp | total_tags | RUN | DIFF2 | DIFF4 | RAW | INDEX |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| photo/nv12 | 1024x1024 | 1572864 | 934312 | 7.1282 | 98304 | 0 | 264 | 91715 | 6325 | 0 |
| photo/i420 | 1024x1024 | 1572864 | 934312 | 7.1282 | 98304 | 0 | 264 | 91715 | 6325 | 0 |
| win_img28/nv12 | 3840x2400 | 13824000 | 6288156 | 5.4585 | 864000 | 141100 | 261337 | 375779 | 85784 | 0 |
| win_img28/i420 | 3840x2400 | 13824000 | 6288156 | 5.4585 | 864000 | 141100 | 261337 | 375779 | 85784 | 0 |

## 主测量：各场景全部操作（中位数 us，p95，中位数吞吐 MP/s）

### photo/nv12（1024x1024，7.128 bpp，verify=PASS）

| 操作 | median us | min us | p95 us | MP/s |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 467.10 | 281.07 | 558.50 | 2244.9 |
| cpu_fastpath_scalar_none | 917.30 | 849.40 | 1290.66 | 1143.1 |
| host_row_parse | 271.32 | 244.56 | 313.91 | 3864.7 |
| kernel_decode_rows | 196.81 | 191.28 | 330.18 | 5327.8 |
| kernel_decode_chains | 102.43 | 99.33 | 188.89 | 10236.8 |
| kernel_decode_cta_row | 48.72 | 48.58 | 86.39 | 21521.1 |
| gpu_parse_levels_rows | 337.93 | 292.86 | 486.81 | 3103.0 |
| gpu_parse_init | 13.89 | 10.81 | 51.88 | 75502.3 |
| gpu_parse_doubles | 157.27 | 116.51 | 309.91 | 6667.2 |
| gpu_parse_rowjump_compose | 23.78 | 23.14 | 40.68 | 44090.4 |
| gpu_parse_walk_rows | 73.91 | 71.28 | 170.17 | 14187.1 |
| gpu_parse_compact_init | 51.70 | 49.46 | 116.85 | 20283.5 |
| gpu_parse_compact_transition | 10.16 | 8.45 | 14.13 | 103173.8 |
| gpu_parse_compact_doubles | 54.57 | 43.48 | 121.18 | 19215.4 |
| gpu_parse_compact_rowjump | 8.77 | 4.30 | 22.06 | 119591.2 |
| gpu_parse_compact_walk | 73.93 | 71.89 | 109.07 | 14182.8 |
| gpu_parse_compact_total | 246.58 | 182.27 | 401.46 | 4252.5 |
| gpu_parse_compact_plus_cta | 268.09 | 214.14 | 353.90 | 3911.3 |
| gpu_parse_compact_plus_chains | 338.33 | 261.45 | 461.14 | 3099.3 |
| gpu_parse_plus_decode_rows | 482.52 | 413.82 | 572.81 | 2173.1 |
| gpu_parse_plus_decode_cta_row | 329.06 | 278.76 | 413.62 | 3186.6 |
| gpu_parse_plus_decode_chains | 382.37 | 318.87 | 501.94 | 2742.3 |
| h2d_stream | 82.78 | 76.19 | 94.65 | 12666.4 |
| h2d_raw | 128.03 | 125.79 | 142.39 | 8190.0 |
| d2h_raw | 130.91 | 128.99 | 136.82 | 8009.8 |
| gpu_e2e_keep_vram_parse_plus_rows | 614.70 | 550.40 | 1653.36 | 1705.8 |
| gpu_e2e_keep_vram_parse_plus_cta | 429.30 | 411.70 | 869.94 | 2442.5 |
| gpu_e2e_keep_vram_host_offsets_cta | 198.80 | 188.00 | 286.92 | 5274.5 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 429.30 | 347.70 | 947.64 | 2442.5 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 461.10 | 386.10 | 995.20 | 2274.1 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 459.50 | 435.80 | 631.10 | 2282.0 |
| gpu_e2e_keep_vram_host_offsets_rows | 342.90 | 311.40 | 658.92 | 3058.0 |
| gpu_e2e_keep_vram_host_parse_plus_chains | 570.90 | 486.30 | 789.96 | 1836.7 |
| cpu_decode_plus_h2d_raw_keep_vram | 494.20 | 463.10 | 793.34 | 2121.8 |
| gpu_e2e_with_d2h_readback | 1010.60 | 879.80 | 1378.46 | 1037.6 |

### photo/i420（1024x1024，7.128 bpp，verify=PASS）

| 操作 | median us | min us | p95 us | MP/s |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 353.20 | 294.37 | 540.61 | 2968.8 |
| cpu_fastpath_scalar_none | 896.50 | 855.90 | 1228.22 | 1169.6 |
| host_row_parse | 270.34 | 252.30 | 323.38 | 3878.7 |
| kernel_decode_rows | 97.81 | 95.50 | 180.50 | 10720.1 |
| kernel_decode_chains | 69.51 | 67.38 | 118.55 | 15085.2 |
| kernel_decode_cta_row | 30.69 | 30.57 | 35.06 | 34161.8 |
| gpu_parse_levels_rows | 273.41 | 241.28 | 382.13 | 3835.2 |
| gpu_parse_init | 9.77 | 7.58 | 11.92 | 107330.5 |
| gpu_parse_doubles | 143.36 | 112.60 | 212.76 | 7314.3 |
| gpu_parse_rowjump_compose | 23.55 | 23.01 | 27.46 | 44521.7 |
| gpu_parse_walk_rows | 72.99 | 70.84 | 133.22 | 14366.3 |
| gpu_parse_compact_init | 53.48 | 49.09 | 120.88 | 19605.1 |
| gpu_parse_compact_transition | 13.74 | 8.66 | 20.18 | 76328.9 |
| gpu_parse_compact_doubles | 58.73 | 47.60 | 116.10 | 17854.3 |
| gpu_parse_compact_rowjump | 8.54 | 4.14 | 21.69 | 122726.6 |
| gpu_parse_compact_walk | 71.42 | 71.32 | 107.31 | 14682.3 |
| gpu_parse_compact_total | 273.00 | 186.03 | 478.60 | 3841.0 |
| gpu_parse_compact_plus_cta | 319.21 | 233.65 | 530.25 | 3284.9 |
| gpu_parse_compact_plus_chains | 314.00 | 248.52 | 448.85 | 3339.4 |
| gpu_parse_plus_decode_rows | 441.34 | 371.46 | 550.81 | 2375.9 |
| gpu_parse_plus_decode_cta_row | 328.13 | 273.87 | 494.00 | 3195.6 |
| gpu_parse_plus_decode_chains | 386.66 | 318.94 | 467.24 | 2711.9 |
| h2d_stream | 76.13 | 75.65 | 77.55 | 13773.9 |
| h2d_raw | 128.38 | 125.18 | 141.53 | 8167.5 |
| d2h_raw | 128.99 | 126.66 | 132.57 | 8129.0 |
| gpu_e2e_keep_vram_parse_plus_rows | 537.30 | 502.50 | 958.38 | 1951.6 |
| gpu_e2e_keep_vram_parse_plus_cta | 441.10 | 409.10 | 803.48 | 2377.2 |
| gpu_e2e_keep_vram_host_offsets_cta | 171.30 | 169.60 | 484.22 | 6121.3 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 368.60 | 342.30 | 574.00 | 2844.8 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 433.20 | 387.80 | 1067.56 | 2420.5 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 508.00 | 440.40 | 675.32 | 2064.1 |
| gpu_e2e_keep_vram_host_offsets_rows | 340.70 | 282.00 | 507.46 | 3077.7 |
| gpu_e2e_keep_vram_host_parse_plus_chains | 569.20 | 503.90 | 801.24 | 1842.2 |
| cpu_decode_plus_h2d_raw_keep_vram | 528.10 | 499.00 | 707.74 | 1985.6 |
| gpu_e2e_with_d2h_readback | 1004.30 | 802.10 | 1487.58 | 1044.1 |

### win_img28/nv12（3840x2400，5.458 bpp，verify=PASS）

| 操作 | median us | min us | p95 us | MP/s |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 8921.33 | 8120.07 | 10082.02 | 1033.0 |
| cpu_fastpath_scalar_none | 11273.60 | 10324.30 | 13643.94 | 817.5 |
| host_row_parse | 2549.86 | 2372.00 | 2668.01 | 3614.3 |
| kernel_decode_rows | 795.52 | 771.65 | 1329.51 | 11584.9 |
| kernel_decode_chains | 447.30 | 436.14 | 767.47 | 20603.8 |
| kernel_decode_cta_row | 691.82 | 665.79 | 1230.54 | 13321.3 |
| gpu_parse_levels_rows | 1814.16 | 1459.02 | 2047.74 | 5080.0 |
| gpu_parse_init | 64.61 | 63.86 | 73.79 | 142644.9 |
| gpu_parse_doubles | 1005.68 | 861.78 | 1539.88 | 9163.9 |
| gpu_parse_rowjump_compose | 232.42 | 230.30 | 501.23 | 39653.0 |
| gpu_parse_walk_rows | 161.76 | 161.12 | 235.22 | 56973.3 |
| gpu_parse_compact_init | 177.09 | 175.33 | 659.21 | 52041.9 |
| gpu_parse_compact_transition | 91.33 | 91.02 | 102.19 | 100911.0 |
| gpu_parse_compact_doubles | 322.32 | 320.59 | 542.42 | 28592.7 |
| gpu_parse_compact_rowjump | 101.31 | 90.54 | 113.47 | 90966.5 |
| gpu_parse_compact_walk | 175.86 | 165.12 | 376.85 | 52406.5 |
| gpu_parse_compact_total | 1033.62 | 992.10 | 1651.10 | 8916.3 |
| gpu_parse_compact_plus_cta | 2132.75 | 1678.78 | 2670.79 | 4321.2 |
| gpu_parse_compact_plus_chains | 1752.86 | 1434.50 | 2581.18 | 5257.7 |
| gpu_parse_plus_decode_rows | 2812.16 | 2227.34 | 3345.39 | 3277.2 |
| gpu_parse_plus_decode_cta_row | 2713.68 | 2118.14 | 3601.52 | 3396.1 |
| gpu_parse_plus_decode_chains | 2586.58 | 1906.35 | 3187.89 | 3563.0 |
| h2d_stream | 511.46 | 495.84 | 543.71 | 18019.1 |
| h2d_raw | 1154.59 | 1088.67 | 1284.50 | 7982.0 |
| d2h_raw | 1175.46 | 1110.46 | 1326.90 | 7840.4 |
| gpu_e2e_keep_vram_parse_plus_rows | 3248.80 | 2804.00 | 4214.42 | 2836.7 |
| gpu_e2e_keep_vram_parse_plus_cta | 3592.70 | 2702.30 | 4791.70 | 2565.2 |
| gpu_e2e_keep_vram_host_offsets_cta | 1339.80 | 1237.10 | 1791.98 | 6878.6 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 2507.40 | 2222.00 | 3750.92 | 3675.5 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 2299.00 | 1991.70 | 3146.52 | 4008.7 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 4021.30 | 3595.90 | 4937.78 | 2291.8 |
| gpu_e2e_keep_vram_host_offsets_rows | 1884.60 | 1472.30 | 2729.84 | 4890.2 |
| gpu_e2e_keep_vram_host_parse_plus_chains | 4205.10 | 3638.30 | 5305.18 | 2191.6 |
| cpu_decode_plus_h2d_raw_keep_vram | 10060.20 | 9089.00 | 11467.14 | 916.1 |
| gpu_e2e_with_d2h_readback | 5519.60 | 4608.60 | 5776.22 | 1669.7 |

### win_img28/i420（3840x2400，5.458 bpp，verify=PASS）

| 操作 | median us | min us | p95 us | MP/s |
| --- | ---: | ---: | ---: | ---: |
| cpu_fastpath_simd_none | 8996.90 | 8314.47 | 10000.12 | 1024.4 |
| cpu_fastpath_scalar_none | 11728.00 | 10372.90 | 13135.60 | 785.8 |
| host_row_parse | 2426.22 | 2316.60 | 2547.52 | 3798.5 |
| kernel_decode_rows | 628.43 | 616.94 | 1025.27 | 14665.1 |
| kernel_decode_chains | 455.36 | 430.08 | 820.43 | 20238.9 |
| kernel_decode_cta_row | 636.94 | 625.02 | 1024.80 | 14469.1 |
| gpu_parse_levels_rows | 1727.57 | 1458.18 | 2159.91 | 5334.7 |
| gpu_parse_init | 74.75 | 64.05 | 94.28 | 123287.7 |
| gpu_parse_doubles | 1048.11 | 861.34 | 1671.51 | 8793.0 |
| gpu_parse_rowjump_compose | 242.37 | 229.89 | 515.82 | 38024.8 |
| gpu_parse_walk_rows | 171.90 | 161.14 | 309.98 | 53611.3 |
| gpu_parse_compact_init | 200.70 | 176.00 | 324.54 | 45918.4 |
| gpu_parse_compact_transition | 93.17 | 90.32 | 113.24 | 98918.1 |
| gpu_parse_compact_doubles | 333.06 | 321.30 | 518.40 | 27671.0 |
| gpu_parse_compact_rowjump | 90.98 | 90.11 | 113.78 | 101301.4 |
| gpu_parse_compact_walk | 175.87 | 165.10 | 237.78 | 52401.7 |
| gpu_parse_compact_total | 1129.07 | 1006.30 | 1629.86 | 8162.5 |
| gpu_parse_compact_plus_cta | 1940.53 | 1619.58 | 2632.84 | 4749.2 |
| gpu_parse_compact_plus_chains | 1619.14 | 1410.08 | 2297.55 | 5691.9 |
| gpu_parse_plus_decode_rows | 2468.26 | 2094.08 | 3039.92 | 3733.8 |
| gpu_parse_plus_decode_cta_row | 2474.24 | 2088.62 | 3469.15 | 3724.8 |
| gpu_parse_plus_decode_chains | 2192.40 | 1892.22 | 2769.72 | 4203.6 |
| h2d_stream | 509.60 | 495.90 | 561.49 | 18084.8 |
| h2d_raw | 1156.77 | 1090.40 | 1303.82 | 7967.0 |
| d2h_raw | 1255.62 | 1139.01 | 1415.07 | 7339.8 |
| gpu_e2e_keep_vram_parse_plus_rows | 2841.40 | 2643.10 | 4408.76 | 3243.5 |
| gpu_e2e_keep_vram_parse_plus_cta | 3122.50 | 2659.20 | 4026.74 | 2951.5 |
| gpu_e2e_keep_vram_host_offsets_cta | 1324.90 | 1188.80 | 1853.32 | 6956.0 |
| gpu_e2e_keep_vram_compact_parse_plus_cta | 2528.30 | 2205.50 | 3620.30 | 3645.1 |
| gpu_e2e_keep_vram_compact_parse_plus_chains | 2153.20 | 1963.60 | 3037.84 | 4280.1 |
| gpu_e2e_keep_vram_host_parse_plus_cta | 3864.30 | 3521.60 | 4997.56 | 2384.9 |
| gpu_e2e_keep_vram_host_offsets_rows | 1323.40 | 1254.60 | 2064.46 | 6963.9 |
| gpu_e2e_keep_vram_host_parse_plus_chains | 3891.10 | 3468.00 | 4901.36 | 2368.5 |
| cpu_decode_plus_h2d_raw_keep_vram | 9853.70 | 9198.60 | 12380.98 | 935.3 |
| gpu_e2e_with_d2h_readback | 5622.50 | 4688.70 | 6572.34 | 1639.1 |

## 核心操作：主测量 / 重复测量 中位数对照（us）

| 场景 | 操作 | 主测量 | 重复测量 |
| --- | --- | ---: | ---: |
| photo/nv12 | cpu_fastpath_simd_none | 467.10 | 322.80 |
| photo/nv12 | cpu_fastpath_scalar_none | 917.30 | 932.00 |
| photo/nv12 | host_row_parse | 271.32 | 287.18 |
| photo/nv12 | kernel_decode_rows | 196.81 | 197.94 |
| photo/nv12 | kernel_decode_chains | 102.43 | 103.21 |
| photo/nv12 | kernel_decode_cta_row | 48.72 | 48.74 |
| photo/nv12 | gpu_parse_levels_rows | 337.93 | 279.35 |
| photo/nv12 | gpu_parse_compact_total | 246.58 | 219.75 |
| photo/nv12 | gpu_parse_compact_plus_cta | 268.09 | 266.88 |
| photo/nv12 | gpu_parse_compact_plus_chains | 338.33 | 316.62 |
| photo/nv12 | gpu_parse_plus_decode_cta_row | 329.06 | 322.33 |
| photo/nv12 | h2d_stream | 82.78 | 76.74 |
| photo/nv12 | h2d_raw | 128.03 | 126.08 |
| photo/nv12 | d2h_raw | 130.91 | 163.39 |
| photo/nv12 | gpu_e2e_keep_vram_host_offsets_cta | 198.80 | 174.30 |
| photo/nv12 | gpu_e2e_keep_vram_compact_parse_plus_cta | 429.30 | 369.50 |
| photo/nv12 | gpu_e2e_keep_vram_compact_parse_plus_chains | 461.10 | 470.70 |
| photo/nv12 | gpu_e2e_keep_vram_host_parse_plus_cta | 459.50 | 466.00 |
| photo/nv12 | cpu_decode_plus_h2d_raw_keep_vram | 494.20 | 637.90 |
| photo/nv12 | gpu_e2e_with_d2h_readback | 1010.60 | 1011.10 |
| photo/i420 | cpu_fastpath_simd_none | 353.20 | 354.97 |
| photo/i420 | cpu_fastpath_scalar_none | 896.50 | 897.80 |
| photo/i420 | host_row_parse | 270.34 | 274.72 |
| photo/i420 | kernel_decode_rows | 97.81 | 97.84 |
| photo/i420 | kernel_decode_chains | 69.51 | 69.86 |
| photo/i420 | kernel_decode_cta_row | 30.69 | 30.70 |
| photo/i420 | gpu_parse_levels_rows | 273.41 | 269.31 |
| photo/i420 | gpu_parse_compact_total | 273.00 | 227.59 |
| photo/i420 | gpu_parse_compact_plus_cta | 319.21 | 268.54 |
| photo/i420 | gpu_parse_compact_plus_chains | 314.00 | 306.31 |
| photo/i420 | gpu_parse_plus_decode_cta_row | 328.13 | 279.68 |
| photo/i420 | h2d_stream | 76.13 | 76.86 |
| photo/i420 | h2d_raw | 128.38 | 126.53 |
| photo/i420 | d2h_raw | 128.99 | 157.70 |
| photo/i420 | gpu_e2e_keep_vram_host_offsets_cta | 171.30 | 185.50 |
| photo/i420 | gpu_e2e_keep_vram_compact_parse_plus_cta | 368.60 | 371.60 |
| photo/i420 | gpu_e2e_keep_vram_compact_parse_plus_chains | 433.20 | 416.00 |
| photo/i420 | gpu_e2e_keep_vram_host_parse_plus_cta | 508.00 | 439.70 |
| photo/i420 | cpu_decode_plus_h2d_raw_keep_vram | 528.10 | 540.50 |
| photo/i420 | gpu_e2e_with_d2h_readback | 1004.30 | 924.30 |
| win_img28/nv12 | cpu_fastpath_simd_none | 8921.33 | 9213.70 |
| win_img28/nv12 | cpu_fastpath_scalar_none | 11273.60 | 11406.60 |
| win_img28/nv12 | host_row_parse | 2549.86 | 2392.68 |
| win_img28/nv12 | kernel_decode_rows | 795.52 | 805.87 |
| win_img28/nv12 | kernel_decode_chains | 447.30 | 437.20 |
| win_img28/nv12 | kernel_decode_cta_row | 691.82 | 687.06 |
| win_img28/nv12 | gpu_parse_levels_rows | 1814.16 | 1673.14 |
| win_img28/nv12 | gpu_parse_compact_total | 1033.62 | 1108.99 |
| win_img28/nv12 | gpu_parse_compact_plus_cta | 2132.75 | 1899.22 |
| win_img28/nv12 | gpu_parse_compact_plus_chains | 1752.86 | 1603.31 |
| win_img28/nv12 | gpu_parse_plus_decode_cta_row | 2713.68 | 2443.02 |
| win_img28/nv12 | h2d_stream | 511.46 | 531.46 |
| win_img28/nv12 | h2d_raw | 1154.59 | 1144.74 |
| win_img28/nv12 | d2h_raw | 1175.46 | 1226.69 |
| win_img28/nv12 | gpu_e2e_keep_vram_host_offsets_cta | 1339.80 | 1297.40 |
| win_img28/nv12 | gpu_e2e_keep_vram_compact_parse_plus_cta | 2507.40 | 2449.90 |
| win_img28/nv12 | gpu_e2e_keep_vram_compact_parse_plus_chains | 2299.00 | 2165.90 |
| win_img28/nv12 | gpu_e2e_keep_vram_host_parse_plus_cta | 4021.30 | 4175.60 |
| win_img28/nv12 | cpu_decode_plus_h2d_raw_keep_vram | 10060.20 | 10620.70 |
| win_img28/nv12 | gpu_e2e_with_d2h_readback | 5519.60 | 5290.20 |
| win_img28/i420 | cpu_fastpath_simd_none | 8996.90 | 9407.73 |
| win_img28/i420 | cpu_fastpath_scalar_none | 11728.00 | 12351.90 |
| win_img28/i420 | host_row_parse | 2426.22 | 2458.20 |
| win_img28/i420 | kernel_decode_rows | 628.43 | 629.76 |
| win_img28/i420 | kernel_decode_chains | 455.36 | 455.68 |
| win_img28/i420 | kernel_decode_cta_row | 636.94 | 638.05 |
| win_img28/i420 | gpu_parse_levels_rows | 1727.57 | 1714.98 |
| win_img28/i420 | gpu_parse_compact_total | 1129.07 | 1211.92 |
| win_img28/i420 | gpu_parse_compact_plus_cta | 1940.53 | 2115.66 |
| win_img28/i420 | gpu_parse_compact_plus_chains | 1619.14 | 1674.50 |
| win_img28/i420 | gpu_parse_plus_decode_cta_row | 2474.24 | 2586.11 |
| win_img28/i420 | h2d_stream | 509.60 | 529.79 |
| win_img28/i420 | h2d_raw | 1156.77 | 1146.30 |
| win_img28/i420 | d2h_raw | 1255.62 | 1195.26 |
| win_img28/i420 | gpu_e2e_keep_vram_host_offsets_cta | 1324.90 | 1252.90 |
| win_img28/i420 | gpu_e2e_keep_vram_compact_parse_plus_cta | 2528.30 | 2538.90 |
| win_img28/i420 | gpu_e2e_keep_vram_compact_parse_plus_chains | 2153.20 | 2220.40 |
| win_img28/i420 | gpu_e2e_keep_vram_host_parse_plus_cta | 3864.30 | 4098.80 |
| win_img28/i420 | cpu_decode_plus_h2d_raw_keep_vram | 9853.70 | 10236.20 |
| win_img28/i420 | gpu_e2e_with_d2h_readback | 5622.50 | 6355.80 |
