# perf14 derived timing tables

- `MB/s` = raw bytes / 1e6 s (same raw denominator for every plugin).
- `layout MB/s` = actual codec input/output layout bytes / 1e6 s; differs from raw MB/s only for `qoy_core` (native block layout).
- `instr/B`, `cycles/B` are per layout byte (layout_bytes_per_pass * passes); hardware counters exclude kernel/hv.

## Throughput summary

| suite | op | label | mode | raw MB/s | layout MB/s | p10–p90 | CV% | stream B | instr/B | cycles/B | hw n |
|---|---|---|---|---:|---:|---|---:|---:|---:|---:|---:|
| rgb_strat | decode | lz4_fast | prealloc | 2325.96 | 2325.96 | 1497.43–2983.13 | 27.94 | 103446071 | 1.647 | 1.314 | 7 |
| rgb_strat | encode | lz4_fast | prealloc | 796.38 | 796.38 | 622.98–855.72 | 13.39 | 103446071 | 7.701 | 5.108 | 7 |
| rgb_strat | decode | lz4_fast | public | 2787.30 | 2787.30 | 2604.09–3757.61 | 17.32 | 103446071 | 1.647 | 1.155 | 7 |
| rgb_strat | encode | lz4_fast | public | 858.19 | 858.19 | 773.86–896.95 | 7.27 | 103446071 | 7.701 | 4.838 | 7 |
| rgb_strat | decode | qn_base | prealloc | 101.06 | 101.06 | 93.42–104.30 | 4.82 | 56112513 | 100.398 | 40.574 | 7 |
| rgb_strat | encode | qn_base | prealloc | 77.03 | 77.03 | 64.63–78.53 | 9.17 | 56112513 | 101.221 | 53.351 | 7 |
| rgb_strat | decode | qn_base | public | 103.52 | 103.52 | 87.01–105.79 | 9.69 | 56112513 | 100.398 | 39.936 | 7 |
| rgb_strat | encode | qn_base | public | 68.93 | 68.93 | 59.89–77.78 | 12.04 | 56112513 | 101.230 | 56.630 | 7 |
| rgb_strat | decode | qn_common | prealloc | 169.67 | 169.67 | 144.05–178.36 | 10.89 | 56112513 | 54.502 | 23.875 | 7 |
| rgb_strat | encode | qn_common | prealloc | 82.76 | 82.76 | 70.80–88.29 | 10.57 | 56112513 | 83.881 | 48.363 | 7 |
| rgb_strat | decode | qn_common | public | 160.50 | 160.50 | 136.29–171.22 | 10.28 | 56112513 | 54.502 | 25.181 | 7 |
| rgb_strat | encode | qn_common | public | 88.07 | 88.07 | 69.09–91.67 | 13.46 | 56112513 | 83.890 | 46.586 | 7 |
| rgb_strat | decode | qn_pruned | prealloc | 156.76 | 156.76 | 141.94–174.78 | 9.04 | 56112513 | 54.502 | 25.717 | 7 |
| rgb_strat | encode | qn_pruned | prealloc | 86.28 | 86.28 | 80.12–92.51 | 6.28 | 56112513 | 83.881 | 47.106 | 7 |
| rgb_strat | decode | qn_pruned | public | 163.50 | 163.50 | 148.23–175.18 | 7.42 | 56112513 | 54.502 | 24.790 | 7 |
| rgb_strat | encode | qn_pruned | public | 82.53 | 82.53 | 68.88–88.72 | 11.37 | 56112513 | 83.890 | 48.381 | 7 |
| rgb_strat | decode | qoi_c | prealloc | 473.23 | 473.23 | 398.72–532.59 | 12.88 | 67372146 | 12.771 | 8.482 | 7 |
| rgb_strat | encode | qoi_c | prealloc | 358.92 | 358.92 | 348.84–379.90 | 3.96 | 67372146 | 18.311 | 11.287 | 7 |
| rgb_strat | decode | qoi_c | public | 459.63 | 459.63 | 326.69–504.78 | 18.78 | 67372146 | 12.771 | 8.556 | 7 |
| rgb_strat | encode | qoi_c | public | 347.80 | 347.80 | 300.86–377.24 | 10.55 | 67372146 | 18.311 | 11.136 | 7 |
| rgba_strat | decode | lz4_fast | prealloc | 4660.52 | 4660.52 | 4220.69–5163.78 | 11.88 | 5470692 | 0.944 | 0.825 | 7 |
| rgba_strat | encode | lz4_fast | prealloc | 1239.80 | 1239.80 | 1084.15–1689.26 | 21.23 | 5470692 | 3.079 | 2.910 | 7 |
| rgba_strat | decode | lz4_fast | public | 4630.47 | 4630.47 | 3723.38–5308.07 | 18.78 | 5470692 | 0.944 | 0.873 | 7 |
| rgba_strat | encode | lz4_fast | public | 1397.73 | 1397.73 | 1107.98–1613.89 | 15.97 | 5470692 | 3.079 | 2.776 | 7 |
| rgba_strat | decode | qn_base | prealloc | 222.80 | 222.80 | 171.17–246.86 | 16.47 | 3541551 | 33.387 | 16.830 | 7 |
| rgba_strat | encode | qn_base | prealloc | 179.29 | 179.29 | 143.13–194.03 | 13.34 | 3541551 | 35.499 | 21.654 | 7 |
| rgba_strat | decode | qn_base | public | 215.05 | 215.05 | 186.77–274.86 | 18.26 | 3541551 | 33.387 | 16.997 | 7 |
| rgba_strat | encode | qn_base | public | 172.25 | 172.25 | 152.63–190.65 | 10.27 | 3541551 | 35.501 | 21.771 | 7 |
| rgba_strat | decode | qn_common | prealloc | 318.96 | 318.96 | 273.28–364.41 | 13.51 | 3541551 | 21.829 | 11.943 | 7 |
| rgba_strat | encode | qn_common | prealloc | 181.15 | 181.15 | 152.39–205.67 | 13.14 | 3541551 | 31.143 | 20.320 | 7 |
| rgba_strat | decode | qn_common | public | 332.58 | 332.58 | 276.18–381.25 | 16.51 | 3541551 | 21.830 | 11.557 | 7 |
| rgba_strat | encode | qn_common | public | 195.43 | 195.43 | 159.84–224.03 | 15.60 | 3541551 | 31.145 | 19.853 | 7 |
| rgba_strat | decode | qn_pruned | prealloc | 320.97 | 320.97 | 260.91–366.11 | 15.90 | 3541551 | 21.829 | 11.954 | 7 |
| rgba_strat | encode | qn_pruned | prealloc | 179.42 | 179.42 | 147.44–200.75 | 14.95 | 3541551 | 31.143 | 19.951 | 7 |
| rgba_strat | decode | qn_pruned | public | 324.91 | 324.91 | 271.41–370.16 | 13.63 | 3541551 | 21.830 | 12.059 | 7 |
| rgba_strat | encode | qn_pruned | public | 198.42 | 198.42 | 175.13–211.47 | 10.11 | 3541551 | 31.145 | 19.761 | 7 |
| rgba_strat | decode | qoi_c | prealloc | 1272.46 | 1272.46 | 991.56–1424.38 | 16.83 | 5891328 | 5.292 | 3.106 | 7 |
| rgba_strat | encode | qoi_c | prealloc | 717.07 | 717.07 | 525.58–818.65 | 20.32 | 5891328 | 9.476 | 5.468 | 7 |
| rgba_strat | decode | qoi_c | public | 1349.63 | 1349.63 | 1231.62–1460.01 | 7.53 | 5891328 | 5.292 | 2.985 | 7 |
| rgba_strat | encode | qoi_c | public | 596.56 | 596.56 | 491.50–810.00 | 23.66 | 5891328 | 9.476 | 5.827 | 7 |
| i420_strat | decode | lz4_fast | prealloc | 2894.81 | 2894.81 | 2335.18–3085.91 | 12.71 | 48602273 | 2.325 | 1.379 | 7 |
| i420_strat | encode | lz4_fast | prealloc | 691.04 | 691.04 | 535.81–708.20 | 12.79 | 48602273 | 9.472 | 5.909 | 7 |
| i420_strat | decode | lz4_fast | public | 2910.68 | 2910.68 | 2326.20–3148.81 | 13.49 | 48602273 | 2.325 | 1.386 | 7 |
| i420_strat | encode | lz4_fast | public | 660.88 | 660.88 | 565.46–707.37 | 11.33 | 48602273 | 9.472 | 6.229 | 7 |
| i420_strat | decode | qn_base | prealloc | 53.90 | 53.90 | 46.23–55.32 | 9.78 | 27244649 | 154.125 | 75.626 | 7 |
| i420_strat | encode | qn_base | prealloc | 44.50 | 44.50 | 34.59–45.46 | 12.83 | 27244649 | 194.588 | 92.299 | 7 |
| i420_strat | decode | qn_base | public | 54.67 | 54.67 | 38.10–56.23 | 18.38 | 27244649 | 154.125 | 75.292 | 7 |
| i420_strat | encode | qn_base | public | 44.71 | 44.71 | 33.74–45.94 | 14.23 | 27244649 | 194.590 | 92.103 | 7 |
| i420_strat | decode | qn_common | prealloc | 86.82 | 86.82 | 70.72–88.36 | 10.16 | 27244649 | 64.324 | 47.544 | 7 |
| i420_strat | encode | qn_common | prealloc | 67.98 | 67.98 | 54.43–68.27 | 14.04 | 27244649 | 108.170 | 60.477 | 7 |
| i420_strat | decode | qn_common | public | 83.68 | 83.68 | 75.14–87.85 | 6.73 | 27244649 | 64.324 | 48.258 | 7 |
| i420_strat | encode | qn_common | public | 65.88 | 65.88 | 51.69–68.34 | 13.08 | 27244649 | 108.172 | 61.588 | 7 |
| i420_strat | decode | qn_pruned | prealloc | 84.58 | 84.58 | 70.37–89.10 | 10.14 | 27244649 | 64.324 | 47.703 | 7 |
| i420_strat | encode | qn_pruned | prealloc | 67.52 | 67.52 | 55.14–69.14 | 15.17 | 27244649 | 108.117 | 61.171 | 7 |
| i420_strat | decode | qn_pruned | public | 83.77 | 83.77 | 72.93–88.56 | 9.56 | 27244649 | 64.324 | 47.987 | 7 |
| i420_strat | encode | qn_pruned | public | 64.19 | 64.19 | 59.78–67.66 | 6.14 | 27244649 | 108.119 | 62.607 | 7 |
| i420_strat | decode | qoy_core | prealloc | 589.28 | 589.32 | 414.17–613.39 | 18.60 | 33749197 | 12.161 | 6.923 | 7 |
| i420_strat | encode | qoy_core | prealloc | 414.65 | 414.68 | 387.56–433.23 | 5.03 | 33749197 | 14.491 | 9.878 | 7 |
| i420_strat | decode | qoy_core | public | 600.38 | 600.42 | 503.15–610.90 | 10.89 | 33749197 | 12.161 | 6.830 | 7 |
| i420_strat | encode | qoy_core | public | 403.08 | 403.11 | 376.42–434.32 | 6.43 | 33749197 | 14.491 | 9.965 | 7 |
| i420_strat | decode | qoy_e2e | prealloc | 451.95 | 451.95 | 374.93–500.19 | 15.43 | 33749197 | 17.001 | 8.945 | 7 |
| i420_strat | encode | qoy_e2e | prealloc | 326.08 | 326.08 | 255.10–371.50 | 16.20 | 33749197 | 19.331 | 12.187 | 7 |
| i420_strat | decode | qoy_e2e | public | 454.67 | 454.67 | 329.05–482.37 | 17.03 | 33749197 | 17.001 | 9.011 | 7 |
| i420_strat | encode | qoy_e2e | public | 369.92 | 369.92 | 246.40–376.33 | 18.19 | 33749197 | 19.331 | 11.089 | 7 |
| yuva_strat | decode | lz4_fast | prealloc | 4226.04 | 4226.04 | 3868.17–4905.80 | 10.36 | 6353483 | 1.471 | 0.938 | 7 |
| yuva_strat | encode | lz4_fast | prealloc | 1330.10 | 1330.10 | 1077.37–1432.17 | 15.16 | 6353483 | 3.242 | 3.004 | 7 |
| yuva_strat | decode | lz4_fast | public | 4248.38 | 4248.38 | 3728.27–4718.35 | 9.88 | 6353483 | 1.471 | 0.973 | 7 |
| yuva_strat | encode | lz4_fast | public | 1245.12 | 1245.12 | 1089.96–1491.40 | 14.04 | 6353483 | 3.242 | 3.212 | 7 |
| yuva_strat | decode | qn_base | prealloc | 197.85 | 197.85 | 188.15–207.03 | 5.36 | 3951939 | 44.392 | 20.447 | 7 |
| yuva_strat | encode | qn_base | prealloc | 90.59 | 90.59 | 88.92–97.76 | 4.86 | 3951939 | 89.877 | 44.310 | 7 |
| yuva_strat | decode | qn_base | public | 192.89 | 192.89 | 182.17–207.75 | 5.96 | 3951939 | 44.392 | 20.779 | 7 |
| yuva_strat | encode | qn_base | public | 89.70 | 89.70 | 82.96–91.83 | 4.81 | 3951939 | 89.880 | 45.391 | 7 |
| yuva_strat | decode | qn_common | prealloc | 311.52 | 311.52 | 287.21–321.06 | 4.99 | 3951939 | 19.997 | 13.153 | 7 |
| yuva_strat | encode | qn_common | prealloc | 128.29 | 128.29 | 109.92–135.87 | 11.37 | 3951939 | 57.313 | 32.221 | 7 |
| yuva_strat | decode | qn_common | public | 339.73 | 339.73 | 300.95–346.26 | 6.83 | 3951939 | 19.997 | 12.205 | 7 |
| yuva_strat | encode | qn_common | public | 121.38 | 121.38 | 111.20–136.35 | 9.47 | 3951939 | 57.315 | 33.332 | 7 |
| yuva_strat | decode | qn_nogap | prealloc | 291.95 | 291.95 | 256.89–311.32 | 8.82 | 4040137 | 21.084 | 14.007 | 7 |
| yuva_strat | encode | qn_nogap | prealloc | 191.09 | 191.09 | 184.12–199.20 | 3.72 | 4040137 | 46.703 | 21.245 | 7 |
| yuva_strat | decode | qn_nogap | public | 302.37 | 302.37 | 268.87–312.57 | 7.95 | 4040137 | 21.085 | 13.603 | 7 |
| yuva_strat | encode | qn_nogap | public | 180.40 | 180.40 | 159.87–199.05 | 11.18 | 4040137 | 46.705 | 22.560 | 7 |
| yuva_strat | decode | qn_pruned | prealloc | 316.07 | 316.07 | 271.26–344.57 | 10.93 | 3951939 | 19.997 | 13.090 | 7 |
| yuva_strat | encode | qn_pruned | prealloc | 165.85 | 165.85 | 154.26–176.06 | 5.81 | 3951939 | 49.703 | 25.010 | 7 |
| yuva_strat | decode | qn_pruned | public | 325.48 | 325.48 | 285.12–337.64 | 10.72 | 3951939 | 19.997 | 12.697 | 7 |
| yuva_strat | encode | qn_pruned | public | 170.25 | 170.25 | 160.49–173.20 | 4.13 | 3951939 | 49.706 | 24.380 | 7 |
| yuva_strat | decode | qoy_core | prealloc | 1094.05 | 1094.05 | 1017.21–1160.10 | 5.65 | 5573189 | 5.499 | 3.740 | 7 |
| yuva_strat | encode | qoy_core | prealloc | 966.15 | 966.15 | 802.74–1038.15 | 12.96 | 5573189 | 8.347 | 4.281 | 7 |
| yuva_strat | decode | qoy_core | public | 1146.11 | 1146.11 | 1071.58–1192.03 | 5.28 | 5573189 | 5.499 | 3.554 | 7 |
| yuva_strat | encode | qoy_core | public | 982.06 | 982.06 | 850.97–1017.55 | 8.03 | 5573189 | 8.347 | 4.263 | 7 |
| yuva_strat | decode | qoy_e2e | prealloc | 745.28 | 745.28 | 603.90–780.67 | 11.95 | 5573189 | 9.504 | 5.516 | 7 |
| yuva_strat | encode | qoy_e2e | prealloc | 653.69 | 653.69 | 443.17–698.24 | 19.95 | 5573189 | 12.251 | 6.146 | 7 |
| yuva_strat | decode | qoy_e2e | public | 698.18 | 698.18 | 550.44–745.04 | 14.07 | 5573189 | 9.504 | 5.676 | 7 |
| yuva_strat | encode | qoy_e2e | public | 641.77 | 641.77 | 552.00–726.99 | 11.98 | 5573189 | 12.251 | 6.259 | 7 |
| ref_rgb_strat | decode | qn798 | public | 100.33 | 100.33 | 91.31–106.26 | 9.22 | 56112513 | 100.236 | 40.182 | 7 |
| ref_rgb_strat | encode | qn798 | public | 71.36 | 71.36 | 67.43–76.14 | 5.51 | 56112513 | 101.382 | 55.726 | 7 |
| ref_rgb_strat | decode | qn_base | public | 97.96 | 97.96 | 89.48–104.71 | 6.78 | 56112513 | 100.398 | 40.505 | 7 |
| ref_rgb_strat | encode | qn_base | public | 74.68 | 74.68 | 61.97–78.30 | 10.76 | 56112513 | 101.230 | 53.809 | 7 |
| ref_rgb_strat | decode | qn_copy799_orig | public | 104.52 | 104.52 | 92.35–106.90 | 8.80 | 56112513 | 99.960 | 39.330 | 7 |
| ref_rgb_strat | encode | qn_copy799_orig | public | 75.03 | 75.03 | 73.24–77.06 | 2.29 | 56112513 | 101.230 | 54.202 | 7 |
| ref_rgb_strat | decode | qn_merged | public | 103.81 | 103.81 | 98.58–106.01 | 3.66 | 56112513 | 79.451 | 39.143 | 7 |
| ref_rgb_strat | encode | qn_merged | public | 72.12 | 72.12 | 68.88–77.38 | 5.34 | 56112513 | 101.230 | 54.217 | 7 |
| ref_rgb_strat | decode | qn_pruned | public | 160.15 | 160.15 | 147.50–172.51 | 6.98 | 56112513 | 54.502 | 24.650 | 7 |
| ref_rgb_strat | encode | qn_pruned | public | 84.46 | 84.46 | 79.64–88.55 | 4.66 | 56112513 | 83.890 | 47.542 | 7 |
| ref_rgba_strat | decode | qn798 | public | 265.24 | 265.24 | 207.26–314.20 | 18.06 | 3558889 | 33.257 | 14.851 | 7 |
| ref_rgba_strat | encode | qn798 | public | 165.08 | 165.08 | 148.29–203.50 | 16.08 | 3558889 | 34.285 | 21.553 | 7 |
| ref_rgba_strat | decode | qn_base | public | 247.09 | 247.09 | 195.49–270.23 | 13.80 | 3541551 | 33.387 | 15.578 | 7 |
| ref_rgba_strat | encode | qn_base | public | 173.87 | 173.87 | 156.94–203.02 | 12.58 | 3541551 | 35.501 | 21.815 | 7 |
| ref_rgba_strat | decode | qn_copy799_orig | public | 254.07 | 254.07 | 229.29–304.28 | 13.88 | 3541551 | 33.108 | 14.992 | 7 |
| ref_rgba_strat | encode | qn_copy799_orig | public | 175.57 | 175.57 | 162.51–207.80 | 11.74 | 3541551 | 35.501 | 21.158 | 7 |
| ref_rgba_strat | decode | qn_merged | public | 269.62 | 269.62 | 243.01–300.15 | 11.46 | 3541551 | 27.933 | 14.128 | 7 |
| ref_rgba_strat | encode | qn_merged | public | 170.46 | 170.46 | 155.65–196.21 | 10.65 | 3541551 | 35.501 | 21.827 | 7 |
| ref_rgba_strat | decode | qn_pruned | public | 363.21 | 363.21 | 294.44–382.38 | 12.22 | 3541551 | 21.830 | 11.279 | 7 |
| ref_rgba_strat | encode | qn_pruned | public | 199.05 | 199.05 | 172.75–217.81 | 10.16 | 3541551 | 31.145 | 19.410 | 7 |
| ref_i420_strat | decode | qn798 | public | 55.81 | 55.81 | 53.56–56.02 | 2.11 | 27244649 | 154.128 | 73.613 | 7 |
| ref_i420_strat | encode | qn798 | public | 44.26 | 44.26 | 40.75–45.88 | 7.98 | 27244649 | 195.674 | 92.539 | 7 |
| ref_i420_strat | decode | qn_base | public | 55.66 | 55.66 | 49.56–56.40 | 8.03 | 27244649 | 154.125 | 73.789 | 7 |
| ref_i420_strat | encode | qn_base | public | 44.55 | 44.55 | 41.66–45.62 | 4.06 | 27244649 | 194.590 | 91.699 | 7 |
| ref_i420_strat | decode | qn_copy799_orig | public | 49.15 | 49.15 | 46.97–50.26 | 3.10 | 27244649 | 153.843 | 83.323 | 7 |
| ref_i420_strat | encode | qn_copy799_orig | public | 44.38 | 44.38 | 42.18–45.57 | 3.69 | 27244649 | 195.766 | 91.969 | 7 |
| ref_i420_strat | decode | qn_merged | public | 69.20 | 69.20 | 64.36–71.68 | 4.71 | 27244649 | 83.172 | 58.643 | 7 |
| ref_i420_strat | encode | qn_merged | public | 43.11 | 43.11 | 41.65–44.27 | 3.52 | 27244649 | 195.812 | 93.725 | 7 |
| ref_i420_strat | decode | qn_pruned | public | 84.77 | 84.77 | 77.76–89.30 | 6.16 | 27244649 | 64.324 | 47.782 | 7 |
| ref_i420_strat | encode | qn_pruned | public | 67.01 | 67.01 | 66.21–69.50 | 2.32 | 27244649 | 108.119 | 60.746 | 7 |
| ref_yuva_strat | decode | qn798 | public | 203.58 | 203.58 | 171.78–218.34 | 12.76 | 3951939 | 44.390 | 20.070 | 7 |
| ref_yuva_strat | encode | qn798 | public | 88.63 | 88.63 | 79.36–94.97 | 7.84 | 3951939 | 90.377 | 45.661 | 7 |
| ref_yuva_strat | decode | qn_base | public | 211.56 | 211.56 | 183.52–219.40 | 9.35 | 3951939 | 44.392 | 19.441 | 7 |
| ref_yuva_strat | encode | qn_base | public | 91.44 | 91.44 | 81.38–98.14 | 10.12 | 3951939 | 89.879 | 44.257 | 7 |
| ref_yuva_strat | decode | qn_copy799_orig | public | 185.48 | 185.48 | 157.32–192.47 | 10.26 | 3951939 | 44.316 | 22.215 | 7 |
| ref_yuva_strat | encode | qn_copy799_orig | public | 94.26 | 94.26 | 78.30–99.65 | 10.93 | 3951939 | 90.414 | 43.975 | 7 |
| ref_yuva_strat | decode | qn_merged | public | 275.36 | 275.36 | 202.64–293.52 | 16.02 | 3951939 | 24.535 | 14.861 | 7 |
| ref_yuva_strat | encode | qn_merged | public | 94.71 | 94.71 | 75.39–97.10 | 13.34 | 3951939 | 90.437 | 43.549 | 7 |
| ref_yuva_strat | decode | qn_pruned | public | 326.19 | 326.19 | 270.47–331.45 | 9.26 | 3951939 | 19.997 | 12.622 | 7 |
| ref_yuva_strat | encode | qn_pruned | public | 161.49 | 161.49 | 139.74–176.17 | 10.87 | 3951939 | 49.705 | 25.312 | 7 |
| rgba_full | decode | lz4_fast | prealloc | 2172.50 | 2172.50 | 1788.42–3993.93 | 41.24 | 77455434 | 1.631 | 1.019 | 5 |
| rgba_full | encode | lz4_fast | prealloc | 925.87 | 925.87 | 575.56–975.80 | 27.57 | 77455434 | 5.994 | 4.407 | 5 |
| rgba_full | decode | lz4_fast | public | 3764.18 | 3764.18 | 1254.98–4078.92 | 50.69 | 77455434 | 1.631 | 1.055 | 5 |
| rgba_full | encode | lz4_fast | public | 867.31 | 867.31 | 649.53–935.66 | 20.35 | 77455434 | 5.994 | 4.564 | 5 |
| rgba_full | decode | qn_base | prealloc | 184.17 | 184.17 | 170.17–189.20 | 6.09 | 40251951 | 51.185 | 21.777 | 5 |
| rgba_full | encode | qn_base | prealloc | 132.38 | 132.38 | 105.27–137.15 | 16.32 | 40251951 | 51.061 | 30.106 | 5 |
| rgba_full | decode | qn_base | public | 184.73 | 184.73 | 158.09–188.21 | 8.93 | 40251951 | 51.185 | 21.748 | 5 |
| rgba_full | encode | qn_base | public | 131.41 | 131.41 | 106.10–136.36 | 14.18 | 40251951 | 51.063 | 30.366 | 5 |
| rgba_full | decode | qn_pruned | prealloc | 226.82 | 226.82 | 195.72–268.90 | 15.95 | 40251951 | 30.535 | 16.202 | 5 |
| rgba_full | encode | qn_pruned | prealloc | 151.25 | 151.25 | 114.73–156.05 | 16.60 | 40251951 | 43.090 | 26.761 | 5 |
| rgba_full | decode | qn_pruned | public | 258.96 | 258.96 | 197.29–275.10 | 16.94 | 40251951 | 30.536 | 15.047 | 5 |
| rgba_full | encode | qn_pruned | public | 140.16 | 140.16 | 120.33–154.14 | 12.19 | 40251951 | 43.092 | 26.959 | 5 |
| rgba_full | decode | qoi_c | prealloc | 667.97 | 667.97 | 499.16–945.35 | 31.11 | 54569269 | 7.170 | 4.654 | 5 |
| rgba_full | encode | qoi_c | prealloc | 560.14 | 560.14 | 410.66–621.06 | 23.32 | 54569269 | 11.450 | 6.894 | 5 |
| rgba_full | decode | qoi_c | public | 816.22 | 816.22 | 644.09–900.40 | 16.36 | 54569269 | 7.171 | 4.602 | 5 |
| rgba_full | encode | qoi_c | public | 557.07 | 557.07 | 482.12–624.28 | 13.95 | 54569269 | 11.451 | 7.028 | 5 |
| yuva_full | decode | lz4_fast | prealloc | 3830.56 | 3830.56 | 2632.37–4098.29 | 21.71 | 35591271 | 1.614 | 1.041 | 5 |
| yuva_full | encode | lz4_fast | prealloc | 968.60 | 968.60 | 941.11–1039.00 | 5.31 | 35591271 | 4.743 | 4.014 | 5 |
| yuva_full | decode | lz4_fast | public | 2622.29 | 2622.29 | 2343.43–4038.46 | 28.32 | 35591271 | 1.615 | 1.055 | 5 |
| yuva_full | encode | lz4_fast | public | 861.64 | 861.64 | 768.73–993.22 | 14.37 | 35591271 | 4.743 | 4.169 | 5 |
| yuva_full | decode | qn_base | prealloc | 127.37 | 127.37 | 124.09–134.38 | 4.03 | 21851087 | 64.740 | 31.013 | 5 |
| yuva_full | encode | qn_base | prealloc | 65.98 | 65.98 | 61.18–67.56 | 5.81 | 21851087 | 111.297 | 59.319 | 5 |
| yuva_full | decode | qn_base | public | 126.92 | 126.92 | 106.37–134.25 | 13.58 | 21851087 | 64.740 | 31.537 | 5 |
| yuva_full | encode | qn_base | public | 63.40 | 63.40 | 54.01–66.84 | 10.77 | 21851087 | 111.300 | 61.611 | 5 |
| yuva_full | decode | qn_nogap | prealloc | 186.94 | 186.94 | 154.79–191.58 | 12.83 | 22324999 | 29.641 | 20.936 | 5 |
| yuva_full | encode | qn_nogap | prealloc | 130.68 | 130.68 | 100.04–139.95 | 17.04 | 22324999 | 56.786 | 30.416 | 5 |
| yuva_full | decode | qn_nogap | public | 200.21 | 200.21 | 166.55–208.95 | 11.39 | 22324999 | 29.641 | 20.426 | 5 |
| yuva_full | encode | qn_nogap | public | 140.53 | 140.53 | 111.79–142.99 | 13.28 | 22324999 | 56.788 | 29.006 | 5 |
| yuva_full | decode | qn_pruned | prealloc | 206.23 | 206.23 | 195.00–208.55 | 3.55 | 21851087 | 28.087 | 19.505 | 5 |
| yuva_full | encode | qn_pruned | prealloc | 119.68 | 119.68 | 78.39–125.64 | 23.30 | 21851087 | 60.167 | 33.259 | 5 |
| yuva_full | decode | qn_pruned | public | 187.79 | 187.79 | 134.51–208.31 | 21.40 | 21851087 | 28.087 | 20.622 | 5 |
| yuva_full | encode | qn_pruned | public | 124.79 | 124.79 | 111.39–128.68 | 8.32 | 21851087 | 60.170 | 32.397 | 5 |
| yuva_full | decode | qoy_e2e | prealloc | 662.50 | 662.50 | 554.51–715.53 | 12.54 | 27562904 | 10.151 | 6.027 | 5 |
| yuva_full | encode | qoy_e2e | prealloc | 517.68 | 517.68 | 430.94–568.09 | 15.90 | 27562904 | 12.954 | 7.412 | 5 |
| yuva_full | decode | qoy_e2e | public | 532.09 | 532.09 | 476.40–622.20 | 13.43 | 27562904 | 10.152 | 6.341 | 5 |
| yuva_full | encode | qoy_e2e | public | 549.14 | 549.14 | 521.31–595.43 | 6.76 | 27562904 | 12.954 | 6.990 | 5 |
| rgb_full | decode | lz4_fast | prealloc | 1972.29 | 1972.29 | 1738.51–2515.53 | 23.72 | 753810451 | 1.862 | 1.208 | 3 |
| rgb_full | encode | lz4_fast | prealloc | 680.89 | 680.89 | 633.74–703.73 | 6.65 | 753810451 | 11.136 | 5.995 | 3 |
| rgb_full | decode | lz4_fast | public | 2961.22 | 2961.22 | 1993.33–3233.09 | 30.49 | 753810451 | 1.862 | 1.224 | 3 |
| rgb_full | encode | lz4_fast | public | 627.71 | 627.71 | 536.71–703.58 | 16.81 | 753810451 | 11.136 | 5.916 | 3 |
| rgb_full | decode | qn_base | prealloc | 85.74 | 85.74 | 82.80–86.72 | 3.00 | 373122995 | 121.983 | 47.499 | 3 |
| rgb_full | encode | qn_base | prealloc | 66.22 | 66.22 | 63.44–67.41 | 3.89 | 373122995 | 117.432 | 62.225 | 3 |
| rgb_full | decode | qn_base | public | 86.35 | 86.35 | 82.92–87.20 | 3.32 | 373122995 | 121.983 | 47.131 | 3 |
| rgb_full | encode | qn_base | public | 65.00 | 65.00 | 64.90–67.07 | 2.32 | 373122995 | 117.436 | 62.568 | 3 |
| rgb_full | decode | qn_pruned | prealloc | 143.98 | 143.98 | 121.19–149.24 | 13.64 | 373122995 | 65.871 | 28.127 | 3 |
| rgb_full | encode | qn_pruned | prealloc | 76.65 | 76.65 | 73.24–77.96 | 4.02 | 373122995 | 97.190 | 53.239 | 3 |
| rgb_full | decode | qn_pruned | public | 146.63 | 146.63 | 126.14–148.19 | 11.08 | 373122995 | 65.871 | 27.687 | 3 |
| rgb_full | encode | qn_pruned | public | 75.97 | 75.97 | 75.08–76.72 | 1.35 | 373122995 | 97.194 | 53.429 | 3 |
| rgb_full | decode | qoi_c | prealloc | 420.38 | 420.38 | 407.16–426.31 | 2.94 | 445288855 | 15.103 | 9.597 | 3 |
| rgb_full | encode | qoi_c | prealloc | 344.72 | 344.72 | 316.99–344.94 | 6.03 | 445288855 | 20.677 | 11.987 | 3 |
| rgb_full | decode | qoi_c | public | 404.75 | 404.75 | 346.33–428.52 | 13.54 | 445288855 | 15.103 | 9.632 | 3 |
| rgb_full | encode | qoi_c | public | 333.84 | 333.84 | 288.00–337.08 | 10.85 | 445288855 | 20.677 | 11.922 | 3 |
| i420_full | decode | lz4_fast | prealloc | 1993.83 | 1993.83 | 1711.70–2140.43 | 14.06 | 1131201503 | 2.514 | 1.425 | 3 |
| i420_full | encode | lz4_fast | prealloc | 634.10 | 634.10 | 628.12–695.39 | 7.08 | 1131201503 | 9.779 | 6.283 | 3 |
| i420_full | decode | lz4_fast | public | 1521.64 | 1521.64 | 1358.77–2617.90 | 44.80 | 1131201503 | 2.514 | 1.587 | 3 |
| i420_full | encode | lz4_fast | public | 606.18 | 606.18 | 512.43–641.83 | 14.36 | 1131201503 | 9.779 | 6.468 | 3 |
| i420_full | decode | qn_base | prealloc | 48.13 | 48.13 | 46.63–52.07 | 7.14 | 618922107 | 162.562 | 82.022 | 3 |
| i420_full | encode | qn_base | prealloc | 40.85 | 40.85 | 36.41–42.22 | 9.59 | 618922107 | 205.975 | 98.081 | 3 |
| i420_full | decode | qn_base | public | 50.53 | 50.53 | 48.50–53.70 | 6.42 | 618922107 | 162.562 | 79.689 | 3 |
| i420_full | encode | qn_base | public | 36.97 | 36.97 | 36.76–38.68 | 3.50 | 618922107 | 205.977 | 103.093 | 3 |
| i420_full | decode | qn_pruned | prealloc | 74.73 | 74.73 | 71.70–79.07 | 6.15 | 618922107 | 67.874 | 51.603 | 3 |
| i420_full | encode | qn_pruned | prealloc | 57.31 | 57.31 | 56.65–62.74 | 7.05 | 618922107 | 114.545 | 67.316 | 3 |
| i420_full | decode | qn_pruned | public | 76.56 | 76.56 | 76.54–78.14 | 1.49 | 618922107 | 67.874 | 50.945 | 3 |
| i420_full | encode | qn_pruned | public | 63.19 | 63.19 | 62.48–63.22 | 0.83 | 618922107 | 114.547 | 64.064 | 3 |
| i420_full | decode | qoy_e2e | prealloc | 376.06 | 376.06 | 363.26–423.30 | 10.13 | 782840259 | 17.541 | 9.258 | 3 |
| i420_full | encode | qoy_e2e | prealloc | 343.64 | 343.64 | 292.67–345.99 | 11.64 | 782840259 | 19.754 | 11.151 | 3 |
| i420_full | decode | qoy_e2e | public | 411.96 | 411.96 | 396.87–415.20 | 3.00 | 782840259 | 17.541 | 9.008 | 3 |
| i420_full | encode | qoy_e2e | public | 360.71 | 360.71 | 302.91–361.98 | 12.51 | 782840259 | 19.754 | 11.240 | 3 |
| ref_rgba_full | decode | qn798 | public | 201.56 | 201.56 | 194.24–202.07 | 2.09 | 40385214 | 51.098 | 20.342 | 5 |
| ref_rgba_full | encode | qn798 | public | 138.33 | 138.33 | 126.30–140.38 | 6.73 | 40385214 | 50.025 | 29.677 | 5 |
| ref_rgba_full | decode | qn_base | public | 192.67 | 192.67 | 185.85–197.82 | 3.09 | 40251951 | 51.185 | 21.323 | 5 |
| ref_rgba_full | encode | qn_base | public | 141.53 | 141.53 | 131.29–141.63 | 4.24 | 40251951 | 51.062 | 29.207 | 5 |
| ref_rgba_full | decode | qn_copy799_orig | public | 196.93 | 196.93 | 188.67–201.04 | 3.40 | 40251951 | 50.869 | 20.778 | 5 |
| ref_rgba_full | encode | qn_copy799_orig | public | 138.59 | 138.59 | 134.16–139.78 | 2.08 | 40251951 | 51.062 | 29.465 | 5 |
| ref_rgba_full | decode | qn_merged | public | 205.85 | 205.85 | 201.83–206.96 | 1.40 | 40251951 | 41.796 | 19.860 | 5 |
| ref_rgba_full | encode | qn_merged | public | 140.16 | 140.16 | 137.36–143.68 | 2.22 | 40251951 | 51.062 | 29.155 | 5 |
| ref_rgba_full | decode | qn_pruned | public | 273.42 | 273.42 | 265.97–280.65 | 2.78 | 40251951 | 30.535 | 14.575 | 5 |
| ref_rgba_full | encode | qn_pruned | public | 154.96 | 154.96 | 153.10–158.67 | 1.78 | 40251951 | 43.091 | 26.239 | 5 |
| ref_yuva_full | decode | qn798 | public | 134.53 | 134.53 | 132.80–136.81 | 1.48 | 21851087 | 64.738 | 30.312 | 5 |
| ref_yuva_full | encode | qn798 | public | 71.62 | 71.62 | 65.17–73.16 | 6.02 | 21851087 | 111.891 | 57.258 | 5 |
| ref_yuva_full | decode | qn_base | public | 135.95 | 135.95 | 129.02–136.69 | 3.21 | 21851087 | 64.740 | 30.311 | 5 |
| ref_yuva_full | encode | qn_base | public | 70.50 | 70.50 | 66.29–73.52 | 5.45 | 21851087 | 111.300 | 57.938 | 5 |
| ref_yuva_full | decode | qn_copy799_orig | public | 123.75 | 123.75 | 120.17–127.39 | 2.92 | 21851087 | 64.623 | 33.404 | 5 |
| ref_yuva_full | encode | qn_copy799_orig | public | 70.69 | 70.69 | 63.04–71.82 | 7.63 | 21851087 | 111.935 | 58.321 | 5 |
| ref_yuva_full | decode | qn_merged | public | 181.59 | 181.59 | 172.50–183.49 | 3.40 | 21851087 | 35.481 | 22.660 | 5 |
| ref_yuva_full | encode | qn_merged | public | 68.92 | 68.92 | 62.63–71.55 | 7.38 | 21851087 | 111.961 | 58.818 | 5 |
| ref_yuva_full | decode | qn_pruned | public | 218.75 | 218.75 | 207.49–222.45 | 3.92 | 21851087 | 28.087 | 18.817 | 5 |
| ref_yuva_full | encode | qn_pruned | public | 126.83 | 126.83 | 122.38–129.80 | 2.91 | 21851087 | 60.170 | 31.995 | 5 |

## Paired contrasts (same-round raw-MB/s ratio A/B; >1 means A faster)

| suite | op | A (mode) | B (mode) | rounds | median ratio | p10–p90 | bootstrap 95% CI | A/B/tie rounds | A MB/s | B MB/s |
|---|---|---|---|---:|---:|---|---|---|---:|---:|
| rgb_strat | encode | qn_common (public) | qn_base (public) | 7 | 1.1969 | 1.0127–1.4867 | 1.1584–1.4654 | 6/1/0 | 88.07 | 68.93 |
| rgb_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.1669 | 0.9524–1.3963 | 1.0279–1.3824 | 6/1/0 | 82.53 | 68.93 |
| rgb_strat | encode | qn_pruned (public) | qn_common (public) | 7 | 0.9531 | 0.8816–1.0380 | 0.9330–1.0257 | 2/5/0 | 82.53 | 88.07 |
| rgb_strat | encode | qoi_c (public) | qn_pruned (public) | 7 | 4.1890 | 3.8213–4.8884 | 3.8450–4.6098 | 7/0/0 | 347.80 | 82.53 |
| rgb_strat | encode | qoi_c (public) | qn_base (public) | 7 | 5.3154 | 3.9971–5.6557 | 4.3186–5.4774 | 7/0/0 | 347.80 | 68.93 |
| rgb_strat | encode | lz4_fast (public) | qn_pruned (public) | 7 | 10.8869 | 9.0275–12.0881 | 9.2275–11.8890 | 7/0/0 | 858.19 | 82.53 |
| rgb_strat | encode | lz4_fast (public) | qn_base (public) | 7 | 12.7327 | 10.1006–14.3109 | 10.1841–13.5670 | 7/0/0 | 858.19 | 68.93 |
| rgb_strat | encode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.1231 | 1.0109–1.2066 | 1.0509–1.1636 | 6/1/0 | 82.76 | 77.03 |
| rgb_strat | encode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.1581 | 1.1349–1.2761 | 1.1446–1.2667 | 7/0/0 | 86.28 | 77.03 |
| rgb_strat | encode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.0605 | 1.0176–1.1351 | 1.0192–1.0886 | 7/0/0 | 86.28 | 82.76 |
| rgb_strat | encode | qoi_c (prealloc) | qn_pruned (prealloc) | 7 | 4.2455 | 3.8891–4.4794 | 3.8943–4.3153 | 7/0/0 | 358.92 | 86.28 |
| rgb_strat | encode | qoi_c (prealloc) | qn_base (prealloc) | 7 | 4.8596 | 4.5652–5.6884 | 4.6018–5.4902 | 7/0/0 | 358.92 | 77.03 |
| rgb_strat | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 9.3387 | 7.3429–9.7494 | 7.6986–9.5688 | 7/0/0 | 796.38 | 86.28 |
| rgb_strat | encode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 10.8156 | 8.5485–12.4156 | 8.8200–12.2309 | 7/0/0 | 796.38 | 77.03 |
| rgb_strat | encode | qn_base (prealloc) | qn_base (public) | 7 | 1.0363 | 0.9173–1.2491 | 0.9446–1.2131 | 5/2/0 | 77.03 | 68.93 |
| rgb_strat | encode | qn_common (prealloc) | qn_common (public) | 7 | 0.9937 | 0.8901–1.0697 | 0.9396–1.0492 | 3/4/0 | 82.76 | 88.07 |
| rgb_strat | encode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 1.1271 | 0.9872–1.1901 | 1.0109–1.1857 | 6/1/0 | 86.28 | 82.53 |
| rgb_strat | encode | qoi_c (prealloc) | qoi_c (public) | 7 | 1.0760 | 0.9491–1.1757 | 0.9508–1.1377 | 5/2/0 | 358.92 | 347.80 |
| rgb_strat | encode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.9073 | 0.8090–1.0362 | 0.8317–0.9932 | 1/6/0 | 796.38 | 858.19 |
| rgb_strat | decode | qn_common (public) | qn_base (public) | 7 | 1.5994 | 1.4351–1.8619 | 1.5198–1.7628 | 7/0/0 | 160.50 | 103.52 |
| rgb_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.6538 | 1.5857–1.7499 | 1.6059–1.7136 | 7/0/0 | 163.50 | 103.52 |
| rgb_strat | decode | qn_pruned (public) | qn_common (public) | 7 | 1.0358 | 0.9116–1.2097 | 0.9710–1.1873 | 4/3/0 | 163.50 | 160.50 |
| rgb_strat | decode | qoi_c (public) | qn_pruned (public) | 7 | 2.9450 | 2.0644–3.0415 | 2.3002–3.0168 | 7/0/0 | 459.63 | 163.50 |
| rgb_strat | decode | qoi_c (public) | qn_base (public) | 7 | 4.6905 | 3.4751–5.2322 | 3.9371–5.0913 | 7/0/0 | 459.63 | 103.52 |
| rgb_strat | decode | lz4_fast (public) | qn_pruned (public) | 7 | 18.2687 | 15.0806–23.5161 | 15.7127–23.2105 | 7/0/0 | 2787.30 | 163.50 |
| rgb_strat | decode | lz4_fast (public) | qn_base (public) | 7 | 30.9016 | 25.3490–38.9665 | 26.9253–36.1041 | 7/0/0 | 2787.30 | 103.52 |
| rgb_strat | decode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.6622 | 1.4727–1.8407 | 1.5258–1.7968 | 7/0/0 | 169.67 | 101.06 |
| rgb_strat | decode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.6248 | 1.4663–1.7166 | 1.5063–1.7139 | 7/0/0 | 156.76 | 101.06 |
| rgb_strat | decode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 0.9539 | 0.8691–1.0877 | 0.9217–1.0352 | 2/5/0 | 156.76 | 169.67 |
| rgb_strat | decode | qoi_c (prealloc) | qn_pruned (prealloc) | 7 | 2.9202 | 2.5874–3.2737 | 2.7135–3.1497 | 7/0/0 | 473.23 | 156.76 |
| rgb_strat | decode | qoi_c (prealloc) | qn_base (prealloc) | 7 | 4.6691 | 4.1089–5.1576 | 4.1103–5.1176 | 7/0/0 | 473.23 | 101.06 |
| rgb_strat | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 15.4808 | 10.5484–17.4628 | 11.0412–17.1684 | 7/0/0 | 2325.96 | 156.76 |
| rgb_strat | decode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 25.1535 | 15.2271–28.8316 | 15.5279–28.3581 | 7/0/0 | 2325.96 | 101.06 |
| rgb_strat | decode | qn_base (prealloc) | qn_base (public) | 7 | 1.0125 | 0.9534–1.1160 | 0.9807–1.0899 | 4/3/0 | 101.06 | 103.52 |
| rgb_strat | decode | qn_common (prealloc) | qn_common (public) | 7 | 1.0514 | 0.8583–1.2989 | 0.8767–1.2533 | 5/2/0 | 169.67 | 160.50 |
| rgb_strat | decode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 0.9823 | 0.9392–1.0190 | 0.9588–0.9977 | 1/6/0 | 156.76 | 163.50 |
| rgb_strat | decode | qoi_c (prealloc) | qoi_c (public) | 7 | 1.0313 | 0.8962–1.3554 | 0.9318–1.3481 | 5/2/0 | 473.23 | 459.63 |
| rgb_strat | decode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.8484 | 0.4972–1.0191 | 0.5805–0.9876 | 1/6/0 | 2325.96 | 2787.30 |
| rgba_strat | encode | qn_common (public) | qn_base (public) | 7 | 1.1466 | 0.9145–1.2663 | 1.0245–1.2614 | 6/1/0 | 195.43 | 172.25 |
| rgba_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.1519 | 0.9893–1.2144 | 1.0108–1.2041 | 6/1/0 | 198.42 | 172.25 |
| rgba_strat | encode | qn_pruned (public) | qn_common (public) | 7 | 1.0212 | 0.8552–1.2141 | 0.8786–1.1243 | 4/3/0 | 198.42 | 195.43 |
| rgba_strat | encode | qoi_c (public) | qn_pruned (public) | 7 | 3.2735 | 2.6798–4.0792 | 2.8245–4.0146 | 7/0/0 | 596.56 | 198.42 |
| rgba_strat | encode | qoi_c (public) | qn_base (public) | 7 | 3.7707 | 2.8974–4.4256 | 2.9166–4.0843 | 7/0/0 | 596.56 | 172.25 |
| rgba_strat | encode | lz4_fast (public) | qn_pruned (public) | 7 | 7.1897 | 6.0443–7.9929 | 6.4098–7.9078 | 7/0/0 | 1397.73 | 198.42 |
| rgba_strat | encode | lz4_fast (public) | qn_base (public) | 7 | 7.9932 | 6.8229–8.7704 | 7.1036–8.6570 | 7/0/0 | 1397.73 | 172.25 |
| rgba_strat | encode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.0182 | 0.8995–1.1896 | 0.9459–1.1875 | 5/2/0 | 181.15 | 179.29 |
| rgba_strat | encode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.0473 | 0.8037–1.1710 | 0.8788–1.1346 | 5/2/0 | 179.42 | 179.29 |
| rgba_strat | encode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 0.9906 | 0.8549–1.1000 | 0.8697–1.0905 | 3/4/0 | 179.42 | 181.15 |
| rgba_strat | encode | qoi_c (prealloc) | qn_pruned (prealloc) | 7 | 3.8064 | 3.0270–5.2357 | 3.1486–4.7819 | 7/0/0 | 717.07 | 179.42 |
| rgba_strat | encode | qoi_c (prealloc) | qn_base (prealloc) | 7 | 4.0888 | 3.0112–4.9355 | 3.1739–4.3188 | 7/0/0 | 717.07 | 179.29 |
| rgba_strat | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 7.5567 | 6.3564–10.0675 | 6.4399–8.0775 | 7/0/0 | 1239.80 | 179.42 |
| rgba_strat | encode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 7.8924 | 6.8983–8.6842 | 7.0701–8.4600 | 7/0/0 | 1239.80 | 179.29 |
| rgba_strat | encode | qn_base (prealloc) | qn_base (public) | 7 | 1.0586 | 0.7521–1.2281 | 0.7882–1.2275 | 4/3/0 | 179.29 | 172.25 |
| rgba_strat | encode | qn_common (prealloc) | qn_common (public) | 7 | 0.9483 | 0.7791–1.1134 | 0.8087–1.0817 | 2/5/0 | 181.15 | 195.43 |
| rgba_strat | encode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 0.8959 | 0.7767–1.0586 | 0.7835–0.9921 | 1/6/0 | 179.42 | 198.42 |
| rgba_strat | encode | qoi_c (prealloc) | qoi_c (public) | 7 | 0.9708 | 0.8363–1.6082 | 0.8395–1.6054 | 3/4/0 | 717.07 | 596.56 |
| rgba_strat | encode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.9416 | 0.6644–1.4714 | 0.6958–1.4119 | 3/4/0 | 1239.80 | 1397.73 |
| rgba_strat | decode | qn_common (public) | qn_base (public) | 7 | 1.5465 | 1.0174–1.8859 | 1.1413–1.7078 | 6/1/0 | 332.58 | 215.05 |
| rgba_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.3938 | 1.0900–1.8127 | 1.1856–1.7464 | 6/1/0 | 324.91 | 215.05 |
| rgba_strat | decode | qn_pruned (public) | qn_common (public) | 7 | 1.0099 | 0.8275–1.1272 | 0.8385–1.1197 | 4/3/0 | 324.91 | 332.58 |
| rgba_strat | decode | qoi_c (public) | qn_pruned (public) | 7 | 3.9848 | 3.8335–5.0022 | 3.9685–4.9222 | 7/0/0 | 1349.63 | 324.91 |
| rgba_strat | decode | qoi_c (public) | qn_base (public) | 7 | 6.6105 | 4.6985–7.0268 | 4.7242–6.9517 | 7/0/0 | 1349.63 | 215.05 |
| rgba_strat | decode | lz4_fast (public) | qn_pruned (public) | 7 | 13.8667 | 11.7398–16.9771 | 12.6776–16.0417 | 7/0/0 | 4630.47 | 324.91 |
| rgba_strat | decode | lz4_fast (public) | qn_base (public) | 7 | 19.7494 | 16.2016–25.1242 | 17.4009–24.2169 | 7/0/0 | 4630.47 | 215.05 |
| rgba_strat | decode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.4489 | 1.3278–1.7708 | 1.3929–1.5250 | 7/0/0 | 318.96 | 222.80 |
| rgba_strat | decode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.3483 | 1.1982–1.9882 | 1.2703–1.7993 | 7/0/0 | 320.97 | 222.80 |
| rgba_strat | decode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.0326 | 0.8390–1.1660 | 0.8967–1.1568 | 4/3/0 | 320.97 | 318.96 |
| rgba_strat | decode | qoi_c (prealloc) | qn_pruned (prealloc) | 7 | 4.0123 | 3.2181–4.3855 | 3.6665–4.3044 | 7/0/0 | 1272.46 | 320.97 |
| rgba_strat | decode | qoi_c (prealloc) | qn_base (prealloc) | 7 | 5.4096 | 4.5355–7.9782 | 4.8248–7.7448 | 7/0/0 | 1272.46 | 222.80 |
| rgba_strat | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 14.0795 | 12.3869–18.0974 | 12.6314–16.2293 | 7/0/0 | 4660.52 | 320.97 |
| rgba_strat | decode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 21.8294 | 19.0914–25.7445 | 19.8953–24.7053 | 7/0/0 | 4660.52 | 222.80 |
| rgba_strat | decode | qn_base (prealloc) | qn_base (public) | 7 | 1.0173 | 0.7424–1.1147 | 0.8356–1.0938 | 4/3/0 | 222.80 | 215.05 |
| rgba_strat | decode | qn_common (prealloc) | qn_common (public) | 7 | 0.9932 | 0.7836–1.2351 | 0.8257–1.0250 | 3/4/0 | 318.96 | 332.58 |
| rgba_strat | decode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 0.9632 | 0.7850–1.2596 | 0.8007–1.1356 | 3/4/0 | 320.97 | 324.91 |
| rgba_strat | decode | qoi_c (prealloc) | qoi_c (public) | 7 | 0.8951 | 0.7171–1.0995 | 0.7254–1.0769 | 3/4/0 | 1272.46 | 1349.63 |
| rgba_strat | decode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 1.0378 | 0.8461–1.3073 | 0.8942–1.0990 | 4/3/0 | 4660.52 | 4630.47 |
| i420_strat | encode | qn_common (public) | qn_base (public) | 7 | 1.5085 | 1.3311–1.7244 | 1.4976–1.6714 | 7/0/0 | 65.88 | 44.71 |
| i420_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.5116 | 1.4247–1.7688 | 1.4355–1.6484 | 7/0/0 | 64.19 | 44.71 |
| i420_strat | encode | qn_pruned (public) | qn_common (public) | 7 | 0.9862 | 0.9414–1.2076 | 0.9432–1.0807 | 3/4/0 | 64.19 | 65.88 |
| i420_strat | encode | qoy_core (public) | qoy_e2e (public) | 7 | 1.1625 | 1.0129–1.6585 | 1.0307–1.5870 | 6/1/0 | 403.08 | 369.92 |
| i420_strat | encode | lz4_fast (public) | qn_pruned (public) | 7 | 10.2687 | 9.2039–10.7587 | 9.5150–10.3335 | 7/0/0 | 660.88 | 64.19 |
| i420_strat | encode | lz4_fast (public) | qn_base (public) | 7 | 14.5555 | 13.9593–19.0426 | 14.1597–16.9268 | 7/0/0 | 660.88 | 44.71 |
| i420_strat | encode | qoy_core (public) | qn_pruned (public) | 7 | 6.2799 | 5.8872–6.8024 | 5.9860–6.7380 | 7/0/0 | 403.08 | 64.19 |
| i420_strat | encode | qoy_core (public) | qn_base (public) | 7 | 9.3966 | 8.7303–11.3758 | 9.0148–11.1804 | 7/0/0 | 403.08 | 44.71 |
| i420_strat | encode | qoy_e2e (public) | qn_pruned (public) | 7 | 5.5680 | 4.0164–5.9638 | 4.3470–5.8926 | 7/0/0 | 369.92 | 64.19 |
| i420_strat | encode | qoy_e2e (public) | qn_base (public) | 7 | 8.0560 | 6.3555–10.4662 | 7.0448–9.5543 | 7/0/0 | 369.92 | 44.71 |
| i420_strat | encode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.5086 | 1.4090–1.6752 | 1.4296–1.5288 | 7/0/0 | 67.98 | 44.50 |
| i420_strat | encode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.4885 | 1.3892–1.6862 | 1.4381–1.5444 | 7/0/0 | 67.52 | 44.50 |
| i420_strat | encode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.0023 | 0.9492–1.0307 | 0.9548–1.0237 | 4/3/0 | 67.52 | 67.98 |
| i420_strat | encode | qoy_core (prealloc) | qoy_e2e (prealloc) | 7 | 1.1863 | 1.1618–1.6095 | 1.1707–1.5507 | 7/0/0 | 414.65 | 326.08 |
| i420_strat | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 10.3526 | 8.8775–11.7493 | 9.5216–10.7997 | 7/0/0 | 691.04 | 67.52 |
| i420_strat | encode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 15.5171 | 13.5333–18.2743 | 14.7050–17.3346 | 7/0/0 | 691.04 | 44.50 |
| i420_strat | encode | qoy_core (prealloc) | qn_pruned (prealloc) | 7 | 6.2987 | 5.8553–7.7541 | 5.9661–6.3857 | 7/0/0 | 414.65 | 67.52 |
| i420_strat | encode | qoy_core (prealloc) | qn_base (prealloc) | 7 | 9.5048 | 9.0347–11.6440 | 9.3381–10.8040 | 7/0/0 | 414.65 | 44.50 |
| i420_strat | encode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 7 | 5.3096 | 4.3963–5.5935 | 4.5819–5.4715 | 7/0/0 | 326.08 | 67.52 |
| i420_strat | encode | qoy_e2e (prealloc) | qn_base (prealloc) | 7 | 8.0549 | 6.8488–8.4005 | 7.3285–8.2001 | 7/0/0 | 326.08 | 44.50 |
| i420_strat | encode | qn_base (prealloc) | qn_base (public) | 7 | 0.9810 | 0.9173–1.1586 | 0.9193–1.0290 | 2/5/0 | 44.50 | 44.71 |
| i420_strat | encode | qn_common (prealloc) | qn_common (public) | 7 | 1.0003 | 0.9273–1.1907 | 0.9885–1.0724 | 4/3/0 | 67.98 | 65.88 |
| i420_strat | encode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 1.0163 | 0.8982–1.0615 | 1.0020–1.0590 | 6/1/0 | 67.52 | 64.19 |
| i420_strat | encode | qoy_core (prealloc) | qoy_core (public) | 7 | 1.0554 | 0.9011–1.1081 | 0.9058–1.1021 | 5/2/0 | 414.65 | 403.08 |
| i420_strat | encode | qoy_e2e (prealloc) | qoy_e2e (public) | 7 | 0.9809 | 0.7826–1.2633 | 0.8372–1.0981 | 2/5/0 | 326.08 | 369.92 |
| i420_strat | encode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 1.0577 | 0.8439–1.1334 | 0.9283–1.1195 | 5/2/0 | 691.04 | 660.88 |
| i420_strat | decode | qn_common (public) | qn_base (public) | 7 | 1.5623 | 1.5067–1.9928 | 1.5093–1.7893 | 7/0/0 | 83.68 | 54.67 |
| i420_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.5652 | 1.4944–1.9049 | 1.5487–1.6259 | 7/0/0 | 83.77 | 54.67 |
| i420_strat | decode | qn_pruned (public) | qn_common (public) | 7 | 1.0018 | 0.9252–1.0351 | 0.9362–1.0201 | 4/3/0 | 83.77 | 83.68 |
| i420_strat | decode | qoy_core (public) | qoy_e2e (public) | 7 | 1.3352 | 1.1999–1.5468 | 1.2624–1.4690 | 7/0/0 | 600.38 | 454.67 |
| i420_strat | decode | lz4_fast (public) | qn_pruned (public) | 7 | 35.3044 | 28.5886–39.5979 | 31.2049–37.2743 | 7/0/0 | 2910.68 | 83.77 |
| i420_strat | decode | lz4_fast (public) | qn_base (public) | 7 | 56.1116 | 41.8968–75.0793 | 44.0918–70.0488 | 7/0/0 | 2910.68 | 54.67 |
| i420_strat | decode | qoy_core (public) | qn_pruned (public) | 7 | 7.0617 | 5.9237–8.0875 | 6.0323–7.7594 | 7/0/0 | 600.38 | 83.77 |
| i420_strat | decode | qoy_core (public) | qn_base (public) | 7 | 11.0530 | 10.4134–13.6103 | 10.9639–13.3841 | 7/0/0 | 600.38 | 54.67 |
| i420_strat | decode | qoy_e2e (public) | qn_pruned (public) | 7 | 5.4538 | 4.6629–5.6675 | 5.1571–5.5714 | 7/0/0 | 454.67 | 83.77 |
| i420_strat | decode | qoy_e2e (public) | qn_base (public) | 7 | 8.5453 | 8.1840–8.8639 | 8.2117–8.6990 | 7/0/0 | 454.67 | 54.67 |
| i420_strat | decode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.6136 | 1.3631–1.7421 | 1.4025–1.6163 | 7/0/0 | 86.82 | 53.90 |
| i420_strat | decode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.6083 | 1.4581–1.6849 | 1.4813–1.6768 | 7/0/0 | 84.58 | 53.90 |
| i420_strat | decode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.0126 | 0.9144–1.0768 | 0.9381–1.0375 | 5/2/0 | 84.58 | 86.82 |
| i420_strat | decode | qoy_core (prealloc) | qoy_e2e (prealloc) | 7 | 1.2713 | 1.0468–1.3877 | 1.1465–1.3181 | 6/1/0 | 589.28 | 451.95 |
| i420_strat | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 33.6499 | 31.4495–35.5812 | 32.0302–34.7522 | 7/0/0 | 2894.81 | 84.58 |
| i420_strat | decode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 55.1979 | 46.8530–55.8394 | 47.8910–55.8043 | 7/0/0 | 2894.81 | 53.90 |
| i420_strat | decode | qoy_core (prealloc) | qn_pruned (prealloc) | 7 | 6.8390 | 5.8894–6.9573 | 6.4983–6.9507 | 7/0/0 | 589.28 | 84.58 |
| i420_strat | decode | qoy_core (prealloc) | qn_base (prealloc) | 7 | 10.5582 | 8.9268–11.3051 | 9.2484–11.0718 | 7/0/0 | 589.28 | 53.90 |
| i420_strat | decode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 7 | 5.2089 | 4.5315–6.4042 | 4.6588–5.8462 | 7/0/0 | 451.95 | 84.58 |
| i420_strat | decode | qoy_e2e (prealloc) | qn_base (prealloc) | 7 | 8.3997 | 7.5758–9.4379 | 7.7159–8.8594 | 7/0/0 | 451.95 | 53.90 |
| i420_strat | decode | qn_base (prealloc) | qn_base (public) | 7 | 1.0144 | 0.9576–1.2172 | 0.9636–1.1881 | 4/3/0 | 53.90 | 54.67 |
| i420_strat | decode | qn_common (prealloc) | qn_common (public) | 7 | 0.9952 | 0.9022–1.0665 | 0.9313–1.0592 | 3/4/0 | 86.82 | 83.68 |
| i420_strat | decode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 1.0008 | 0.9628–1.0464 | 0.9908–1.0417 | 4/3/0 | 84.58 | 83.77 |
| i420_strat | decode | qoy_core (prealloc) | qoy_core (public) | 7 | 0.9652 | 0.7923–1.0595 | 0.7954–0.9970 | 1/6/0 | 589.28 | 600.38 |
| i420_strat | decode | qoy_e2e (prealloc) | qoy_e2e (public) | 7 | 1.0191 | 0.9021–1.2079 | 0.9337–1.0397 | 4/3/0 | 451.95 | 454.67 |
| i420_strat | decode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.9822 | 0.8303–1.1786 | 0.8422–1.0454 | 3/4/0 | 2894.81 | 2910.68 |
| yuva_strat | encode | qn_common (public) | qn_base (public) | 7 | 1.3532 | 1.2770–1.5877 | 1.2908–1.5332 | 7/0/0 | 121.38 | 89.70 |
| yuva_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.9018 | 1.7874–2.0411 | 1.8356–1.9500 | 7/0/0 | 170.25 | 89.70 |
| yuva_strat | encode | qn_pruned (public) | qn_common (public) | 7 | 1.4093 | 1.2191–1.4887 | 1.2861–1.4465 | 7/0/0 | 170.25 | 121.38 |
| yuva_strat | encode | qn_nogap (public) | qn_pruned (public) | 7 | 1.0760 | 0.9516–1.1748 | 1.0126–1.1668 | 6/1/0 | 180.40 | 170.25 |
| yuva_strat | encode | qn_nogap (public) | qn_base (public) | 7 | 2.0012 | 1.7860–2.3289 | 1.8588–2.2635 | 7/0/0 | 180.40 | 89.70 |
| yuva_strat | encode | qoy_core (public) | qoy_e2e (public) | 7 | 1.4062 | 1.3372–1.7047 | 1.3561–1.6124 | 7/0/0 | 982.06 | 641.77 |
| yuva_strat | encode | lz4_fast (public) | qn_pruned (public) | 7 | 7.1657 | 6.4698–8.9313 | 6.4707–8.7496 | 7/0/0 | 1245.12 | 170.25 |
| yuva_strat | encode | lz4_fast (public) | qn_base (public) | 7 | 15.3866 | 12.3193–16.4974 | 12.6136–16.3910 | 7/0/0 | 1245.12 | 89.70 |
| yuva_strat | encode | qoy_core (public) | qn_pruned (public) | 7 | 5.7683 | 5.0951–6.2420 | 5.2207–6.0890 | 7/0/0 | 982.06 | 170.25 |
| yuva_strat | encode | qoy_core (public) | qn_base (public) | 7 | 11.0998 | 9.7110–11.6458 | 10.1803–11.6122 | 7/0/0 | 982.06 | 89.70 |
| yuva_strat | encode | qoy_e2e (public) | qn_pruned (public) | 7 | 3.7493 | 3.2773–4.5113 | 3.3036–4.3374 | 7/0/0 | 641.77 | 170.25 |
| yuva_strat | encode | qoy_e2e (public) | qn_base (public) | 7 | 7.6846 | 6.3083–8.2105 | 6.3136–8.1849 | 7/0/0 | 641.77 | 89.70 |
| yuva_strat | encode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.3928 | 1.2148–1.4621 | 1.3011–1.4348 | 7/0/0 | 128.29 | 90.59 |
| yuva_strat | encode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.7791 | 1.6902–1.8857 | 1.6997–1.8573 | 7/0/0 | 165.85 | 90.59 |
| yuva_strat | encode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.2909 | 1.1862–1.5449 | 1.1982–1.4820 | 7/0/0 | 165.85 | 128.29 |
| yuva_strat | encode | qn_nogap (prealloc) | qn_pruned (prealloc) | 7 | 1.1501 | 1.0497–1.2763 | 1.0720–1.2375 | 7/0/0 | 191.09 | 165.85 |
| yuva_strat | encode | qn_nogap (prealloc) | qn_base (prealloc) | 7 | 2.1093 | 1.9197–2.2296 | 1.9548–2.2249 | 7/0/0 | 191.09 | 90.59 |
| yuva_strat | encode | qoy_core (prealloc) | qoy_e2e (prealloc) | 7 | 1.5173 | 1.3647–1.8712 | 1.4027–1.6438 | 7/0/0 | 966.15 | 653.69 |
| yuva_strat | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 8.3108 | 6.3450–8.7052 | 6.8170–8.5916 | 7/0/0 | 1330.10 | 165.85 |
| yuva_strat | encode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 14.6028 | 11.8986–15.1688 | 13.1451–14.8754 | 7/0/0 | 1330.10 | 90.59 |
| yuva_strat | encode | qoy_core (prealloc) | qn_pruned (prealloc) | 7 | 5.8450 | 4.7845–6.5564 | 4.9012–6.3664 | 7/0/0 | 966.15 | 165.85 |
| yuva_strat | encode | qoy_core (prealloc) | qn_base (prealloc) | 7 | 10.0939 | 8.9419–11.6092 | 9.4360–11.4660 | 7/0/0 | 966.15 | 90.59 |
| yuva_strat | encode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 7 | 4.0036 | 2.7090–4.1906 | 3.0380–4.1619 | 7/0/0 | 653.69 | 165.85 |
| yuva_strat | encode | qoy_e2e (prealloc) | qn_base (prealloc) | 7 | 7.0668 | 4.9518–7.3037 | 5.4049–7.2156 | 7/0/0 | 653.69 | 90.59 |
| yuva_strat | encode | qn_base (prealloc) | qn_base (public) | 7 | 1.0479 | 0.9941–1.1134 | 0.9956–1.1093 | 5/2/0 | 90.59 | 89.70 |
| yuva_strat | encode | qn_common (prealloc) | qn_common (public) | 7 | 1.0276 | 0.9190–1.1147 | 0.9282–1.1058 | 4/3/0 | 128.29 | 121.38 |
| yuva_strat | encode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 0.9692 | 0.9504–1.0449 | 0.9504–1.0314 | 2/5/0 | 165.85 | 170.25 |
| yuva_strat | encode | qn_nogap (prealloc) | qn_nogap (public) | 7 | 1.0433 | 0.9763–1.2155 | 0.9786–1.1086 | 5/2/0 | 191.09 | 180.40 |
| yuva_strat | encode | qoy_core (prealloc) | qoy_core (public) | 7 | 1.0137 | 0.8566–1.0872 | 0.8649–1.0451 | 4/3/0 | 966.15 | 982.06 |
| yuva_strat | encode | qoy_e2e (prealloc) | qoy_e2e (public) | 7 | 1.0201 | 0.7248–1.1139 | 0.8453–1.0732 | 4/3/0 | 653.69 | 641.77 |
| yuva_strat | encode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.9797 | 0.8604–1.1862 | 0.8785–1.1357 | 3/4/0 | 1330.10 | 1245.12 |
| yuva_strat | decode | qn_common (public) | qn_base (public) | 7 | 1.7320 | 1.5711–1.8216 | 1.6223–1.7752 | 7/0/0 | 339.73 | 192.89 |
| yuva_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.6694 | 1.4507–1.7355 | 1.5053–1.7226 | 7/0/0 | 325.48 | 192.89 |
| yuva_strat | decode | qn_pruned (public) | qn_common (public) | 7 | 0.9608 | 0.8912–1.0309 | 0.9228–0.9745 | 1/6/0 | 325.48 | 339.73 |
| yuva_strat | decode | qn_nogap (public) | qn_pruned (public) | 7 | 0.9367 | 0.8680–1.0083 | 0.8746–1.0035 | 2/5/0 | 302.37 | 325.48 |
| yuva_strat | decode | qn_nogap (public) | qn_base (public) | 7 | 1.5105 | 1.4155–1.6186 | 1.4325–1.6173 | 7/0/0 | 302.37 | 192.89 |
| yuva_strat | decode | qoy_core (public) | qoy_e2e (public) | 7 | 1.7097 | 1.4641–2.0820 | 1.5483–1.9811 | 7/0/0 | 1146.11 | 698.18 |
| yuva_strat | decode | lz4_fast (public) | qn_pruned (public) | 7 | 13.1562 | 11.2495–16.8948 | 11.3698–15.3784 | 7/0/0 | 4248.38 | 325.48 |
| yuva_strat | decode | lz4_fast (public) | qn_base (public) | 7 | 22.6848 | 19.0329–24.3855 | 19.0676–23.1495 | 7/0/0 | 4248.38 | 192.89 |
| yuva_strat | decode | qoy_core (public) | qn_pruned (public) | 7 | 3.5396 | 3.2573–4.1513 | 3.4549–3.7990 | 7/0/0 | 1146.11 | 325.48 |
| yuva_strat | decode | qoy_core (public) | qn_base (public) | 7 | 6.0228 | 5.4054–6.2699 | 5.7187–6.1793 | 7/0/0 | 1146.11 | 192.89 |
| yuva_strat | decode | qoy_e2e (public) | qn_pruned (public) | 7 | 2.1102 | 1.8310–2.2725 | 1.8668–2.2315 | 7/0/0 | 698.18 | 325.48 |
| yuva_strat | decode | qoy_e2e (public) | qn_base (public) | 7 | 3.5134 | 3.0188–3.7356 | 3.1191–3.6887 | 7/0/0 | 698.18 | 192.89 |
| yuva_strat | decode | qn_common (prealloc) | qn_base (prealloc) | 7 | 1.5499 | 1.4477–1.6690 | 1.4670–1.6047 | 7/0/0 | 311.52 | 197.85 |
| yuva_strat | decode | qn_pruned (prealloc) | qn_base (prealloc) | 7 | 1.6652 | 1.3769–1.7408 | 1.3846–1.7071 | 7/0/0 | 316.07 | 197.85 |
| yuva_strat | decode | qn_pruned (prealloc) | qn_common (prealloc) | 7 | 1.0146 | 0.8991–1.1259 | 0.9286–1.0744 | 4/3/0 | 316.07 | 311.52 |
| yuva_strat | decode | qn_nogap (prealloc) | qn_pruned (prealloc) | 7 | 0.9237 | 0.8948–0.9705 | 0.9047–0.9443 | 1/6/0 | 291.95 | 316.07 |
| yuva_strat | decode | qn_nogap (prealloc) | qn_base (prealloc) | 7 | 1.4654 | 1.2800–1.6128 | 1.2941–1.5849 | 7/0/0 | 291.95 | 197.85 |
| yuva_strat | decode | qoy_core (prealloc) | qoy_e2e (prealloc) | 7 | 1.5539 | 1.3905–1.7389 | 1.4131–1.7087 | 7/0/0 | 1094.05 | 745.28 |
| yuva_strat | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 7 | 14.4477 | 12.2901–15.6142 | 12.5083–15.4934 | 7/0/0 | 4226.04 | 316.07 |
| yuva_strat | decode | lz4_fast (prealloc) | qn_base (prealloc) | 7 | 20.8287 | 19.5567–25.8995 | 20.0790–24.6637 | 7/0/0 | 4226.04 | 197.85 |
| yuva_strat | decode | qoy_core (prealloc) | qn_pruned (prealloc) | 7 | 3.5600 | 3.2411–3.8319 | 3.2659–3.8245 | 7/0/0 | 1094.05 | 316.07 |
| yuva_strat | decode | qoy_core (prealloc) | qn_base (prealloc) | 7 | 5.4384 | 5.1728–6.0780 | 5.2219–5.9752 | 7/0/0 | 1094.05 | 197.85 |
| yuva_strat | decode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 7 | 2.1889 | 2.1211–2.5144 | 2.1537–2.3112 | 7/0/0 | 745.28 | 316.07 |
| yuva_strat | decode | qoy_e2e (prealloc) | qn_base (prealloc) | 7 | 3.7368 | 2.9915–3.8489 | 2.9963–3.8485 | 7/0/0 | 745.28 | 197.85 |
| yuva_strat | decode | qn_base (prealloc) | qn_base (public) | 7 | 1.0257 | 0.9331–1.0979 | 0.9616–1.0927 | 5/2/0 | 197.85 | 192.89 |
| yuva_strat | decode | qn_common (prealloc) | qn_common (public) | 7 | 0.9222 | 0.8753–1.0120 | 0.9075–0.9608 | 1/6/0 | 311.52 | 339.73 |
| yuva_strat | decode | qn_pruned (prealloc) | qn_pruned (public) | 7 | 0.9849 | 0.8712–1.1093 | 0.8913–1.1030 | 2/5/0 | 316.07 | 325.48 |
| yuva_strat | decode | qn_nogap (prealloc) | qn_nogap (public) | 7 | 1.0075 | 0.8509–1.0558 | 0.8512–1.0283 | 4/3/0 | 291.95 | 302.37 |
| yuva_strat | decode | qoy_core (prealloc) | qoy_core (public) | 7 | 0.9617 | 0.8927–1.0294 | 0.9014–1.0052 | 2/5/0 | 1094.05 | 1146.11 |
| yuva_strat | decode | qoy_e2e (prealloc) | qoy_e2e (public) | 7 | 1.0199 | 0.9069–1.3295 | 0.9381–1.2265 | 4/3/0 | 745.28 | 698.18 |
| yuva_strat | decode | lz4_fast (prealloc) | lz4_fast (public) | 7 | 0.9893 | 0.8920–1.2184 | 0.9088–1.1628 | 3/4/0 | 4226.04 | 4248.38 |
| ref_rgb_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.1196 | 1.0753–1.4064 | 1.0801–1.3869 | 7/0/0 | 84.46 | 74.68 |
| ref_rgb_strat | encode | qn_copy799_orig (public) | qn798 (public) | 7 | 1.0272 | 0.9784–1.1436 | 0.9844–1.1140 | 5/2/0 | 75.03 | 71.36 |
| ref_rgb_strat | encode | qn_merged (public) | qn798 (public) | 7 | 1.0158 | 0.9633–1.0651 | 0.9684–1.0589 | 5/2/0 | 72.12 | 71.36 |
| ref_rgb_strat | encode | qn_merged (public) | qn_copy799_orig (public) | 7 | 0.9858 | 0.8904–1.0238 | 0.9044–1.0186 | 3/4/0 | 72.12 | 75.03 |
| ref_rgb_strat | encode | qn_base (public) | qn798 (public) | 7 | 1.0211 | 0.9079–1.0821 | 0.9766–1.0465 | 5/2/0 | 74.68 | 71.36 |
| ref_rgb_strat | encode | qn_base (public) | qn_copy799_orig (public) | 7 | 1.0188 | 0.8069–1.0470 | 0.8221–1.0373 | 4/3/0 | 74.68 | 75.03 |
| ref_rgb_strat | encode | qn_base (public) | qn_merged (public) | 7 | 1.0057 | 0.8494–1.1151 | 0.9090–1.0767 | 4/3/0 | 74.68 | 72.12 |
| ref_rgb_strat | encode | qn_pruned (public) | qn798 (public) | 7 | 1.1555 | 1.1218–1.2777 | 1.1245–1.2265 | 7/0/0 | 84.46 | 71.36 |
| ref_rgb_strat | encode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.1257 | 1.0789–1.1785 | 1.0882–1.1591 | 7/0/0 | 84.46 | 75.03 |
| ref_rgb_strat | encode | qn_pruned (public) | qn_merged (public) | 7 | 1.1380 | 1.0844–1.2630 | 1.0912–1.2606 | 7/0/0 | 84.46 | 72.12 |
| ref_rgb_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.6348 | 1.4091–1.8859 | 1.4304–1.8765 | 7/0/0 | 160.15 | 97.96 |
| ref_rgb_strat | decode | qn_copy799_orig (public) | qn798 (public) | 7 | 1.0050 | 0.9238–1.1459 | 0.9915–1.0172 | 4/3/0 | 104.52 | 100.33 |
| ref_rgb_strat | decode | qn_merged (public) | qn798 (public) | 7 | 1.0053 | 0.9677–1.1544 | 0.9678–1.0574 | 4/3/0 | 103.81 | 100.33 |
| ref_rgb_strat | decode | qn_merged (public) | qn_copy799_orig (public) | 7 | 1.0111 | 0.9641–1.1021 | 0.9709–1.0522 | 4/3/0 | 103.81 | 104.52 |
| ref_rgb_strat | decode | qn_base (public) | qn798 (public) | 7 | 0.9807 | 0.9038–1.0937 | 0.9061–1.0735 | 3/4/0 | 97.96 | 100.33 |
| ref_rgb_strat | decode | qn_base (public) | qn_copy799_orig (public) | 7 | 0.9327 | 0.8733–1.1193 | 0.8958–0.9951 | 1/6/0 | 97.96 | 104.52 |
| ref_rgb_strat | decode | qn_base (public) | qn_merged (public) | 7 | 0.9764 | 0.8593–1.0507 | 0.8647–1.0117 | 2/5/0 | 97.96 | 103.81 |
| ref_rgb_strat | decode | qn_pruned (public) | qn798 (public) | 7 | 1.5469 | 1.4482–1.8679 | 1.4785–1.6892 | 7/0/0 | 160.15 | 100.33 |
| ref_rgb_strat | decode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.5951 | 1.4722–1.7278 | 1.5103–1.6809 | 7/0/0 | 160.15 | 104.52 |
| ref_rgb_strat | decode | qn_pruned (public) | qn_merged (public) | 7 | 1.5976 | 1.4680–1.6312 | 1.4820–1.6234 | 7/0/0 | 160.15 | 103.81 |
| ref_rgba_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.0896 | 0.9593–1.2544 | 0.9646–1.1977 | 5/2/0 | 199.05 | 173.87 |
| ref_rgba_strat | encode | qn_copy799_orig (public) | qn798 (public) | 7 | 1.0404 | 0.9127–1.2355 | 0.9133–1.1785 | 4/3/0 | 175.57 | 165.08 |
| ref_rgba_strat | encode | qn_merged (public) | qn798 (public) | 7 | 1.0391 | 0.8222–1.1979 | 0.8307–1.1780 | 4/3/0 | 170.46 | 165.08 |
| ref_rgba_strat | encode | qn_merged (public) | qn_copy799_orig (public) | 7 | 0.9095 | 0.8902–1.0634 | 0.8918–1.0418 | 2/5/0 | 170.46 | 175.57 |
| ref_rgba_strat | encode | qn_base (public) | qn798 (public) | 7 | 1.0545 | 0.9084–1.1446 | 0.9111–1.0743 | 5/2/0 | 173.87 | 165.08 |
| ref_rgba_strat | encode | qn_base (public) | qn_copy799_orig (public) | 7 | 0.9903 | 0.9324–1.0428 | 0.9463–1.0081 | 2/5/0 | 173.87 | 175.57 |
| ref_rgba_strat | encode | qn_base (public) | qn_merged (public) | 7 | 1.0611 | 0.9494–1.1064 | 0.9991–1.0937 | 5/2/0 | 173.87 | 170.46 |
| ref_rgba_strat | encode | qn_pruned (public) | qn798 (public) | 7 | 1.1381 | 1.0103–1.2854 | 1.0221–1.2058 | 6/1/0 | 199.05 | 165.08 |
| ref_rgba_strat | encode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.0583 | 0.9776–1.2518 | 1.0207–1.1862 | 6/1/0 | 199.05 | 175.57 |
| ref_rgba_strat | encode | qn_pruned (public) | qn_merged (public) | 7 | 1.1804 | 0.9680–1.3233 | 0.9797–1.3041 | 5/2/0 | 199.05 | 170.46 |
| ref_rgba_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.4251 | 1.4002–1.6164 | 1.4003–1.5382 | 7/0/0 | 363.21 | 247.09 |
| ref_rgba_strat | decode | qn_copy799_orig (public) | qn798 (public) | 7 | 0.9868 | 0.9284–1.1235 | 0.9549–1.0199 | 2/5/0 | 254.07 | 265.24 |
| ref_rgba_strat | decode | qn_merged (public) | qn798 (public) | 7 | 1.0122 | 0.9102–1.2118 | 0.9541–1.1310 | 5/2/0 | 269.62 | 265.24 |
| ref_rgba_strat | decode | qn_merged (public) | qn_copy799_orig (public) | 7 | 1.0321 | 0.9360–1.1432 | 0.9895–1.1430 | 4/3/0 | 269.62 | 254.07 |
| ref_rgba_strat | decode | qn_base (public) | qn798 (public) | 7 | 0.9089 | 0.7463–1.0711 | 0.7534–1.0340 | 2/5/0 | 247.09 | 265.24 |
| ref_rgba_strat | decode | qn_base (public) | qn_copy799_orig (public) | 7 | 0.8846 | 0.8020–0.9928 | 0.8277–0.9518 | 1/6/0 | 247.09 | 254.07 |
| ref_rgba_strat | decode | qn_base (public) | qn_merged (public) | 7 | 0.8922 | 0.7539–0.9802 | 0.7739–0.9526 | 1/6/0 | 247.09 | 269.62 |
| ref_rgba_strat | decode | qn_pruned (public) | qn798 (public) | 7 | 1.2756 | 1.1990–1.5152 | 1.2727–1.4735 | 7/0/0 | 363.21 | 265.24 |
| ref_rgba_strat | decode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.3328 | 1.1815–1.4621 | 1.2337–1.4351 | 7/0/0 | 363.21 | 254.07 |
| ref_rgba_strat | decode | qn_pruned (public) | qn_merged (public) | 7 | 1.2619 | 1.1877–1.3826 | 1.1905–1.3339 | 7/0/0 | 363.21 | 269.62 |
| ref_i420_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.5398 | 1.4612–1.6304 | 1.4762–1.6156 | 7/0/0 | 67.01 | 44.55 |
| ref_i420_strat | encode | qn_copy799_orig (public) | qn798 (public) | 7 | 1.0073 | 0.9405–1.1115 | 0.9443–1.0300 | 4/3/0 | 44.38 | 44.26 |
| ref_i420_strat | encode | qn_merged (public) | qn798 (public) | 7 | 0.9733 | 0.9180–1.0753 | 0.9279–0.9933 | 1/6/0 | 43.11 | 44.26 |
| ref_i420_strat | encode | qn_merged (public) | qn_copy799_orig (public) | 7 | 0.9662 | 0.9157–1.0547 | 0.9394–1.0496 | 2/5/0 | 43.11 | 44.38 |
| ref_i420_strat | encode | qn_base (public) | qn798 (public) | 7 | 1.0063 | 0.9233–1.1068 | 0.9504–1.0388 | 5/2/0 | 44.55 | 44.26 |
| ref_i420_strat | encode | qn_base (public) | qn_copy799_orig (public) | 7 | 0.9942 | 0.9476–1.0450 | 0.9729–1.0313 | 3/4/0 | 44.55 | 44.38 |
| ref_i420_strat | encode | qn_base (public) | qn_merged (public) | 7 | 1.0154 | 0.9546–1.0923 | 0.9568–1.0673 | 5/2/0 | 44.55 | 43.11 |
| ref_i420_strat | encode | qn_pruned (public) | qn798 (public) | 7 | 1.5430 | 1.4390–1.6975 | 1.4476–1.5874 | 7/0/0 | 67.01 | 44.26 |
| ref_i420_strat | encode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.5098 | 1.4688–1.6176 | 1.4696–1.5759 | 7/0/0 | 67.01 | 44.38 |
| ref_i420_strat | encode | qn_pruned (public) | qn_merged (public) | 7 | 1.5814 | 1.5064–1.6457 | 1.5368–1.6310 | 7/0/0 | 67.01 | 43.11 |
| ref_i420_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.5667 | 1.4408–1.7064 | 1.4593–1.6135 | 7/0/0 | 84.77 | 55.66 |
| ref_i420_strat | decode | qn_copy799_orig (public) | qn798 (public) | 7 | 0.8837 | 0.8478–0.9124 | 0.8545–0.9010 | 0/7/0 | 49.15 | 55.81 |
| ref_i420_strat | decode | qn_merged (public) | qn798 (public) | 7 | 1.2817 | 1.1534–1.2912 | 1.1571–1.2898 | 7/0/0 | 69.20 | 55.81 |
| ref_i420_strat | decode | qn_merged (public) | qn_copy799_orig (public) | 7 | 1.4191 | 1.3661–1.4616 | 1.3813–1.4603 | 7/0/0 | 69.20 | 49.15 |
| ref_i420_strat | decode | qn_base (public) | qn798 (public) | 7 | 0.9974 | 0.9125–1.0248 | 0.9919–1.0062 | 2/5/0 | 55.66 | 55.81 |
| ref_i420_strat | decode | qn_base (public) | qn_copy799_orig (public) | 7 | 1.1225 | 1.0356–1.1617 | 1.1070–1.1464 | 6/1/0 | 55.66 | 49.15 |
| ref_i420_strat | decode | qn_base (public) | qn_merged (public) | 7 | 0.7844 | 0.7367–0.8327 | 0.7670–0.8161 | 0/7/0 | 55.66 | 69.20 |
| ref_i420_strat | decode | qn_pruned (public) | qn798 (public) | 7 | 1.5765 | 1.4294–1.5961 | 1.4476–1.5872 | 7/0/0 | 84.77 | 55.81 |
| ref_i420_strat | decode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.7137 | 1.6596–1.7901 | 1.6739–1.7861 | 7/0/0 | 84.77 | 49.15 |
| ref_i420_strat | decode | qn_pruned (public) | qn_merged (public) | 7 | 1.2300 | 1.1748–1.2627 | 1.2119–1.2540 | 7/0/0 | 84.77 | 69.20 |
| ref_yuva_strat | encode | qn_pruned (public) | qn_base (public) | 7 | 1.7639 | 1.6525–1.8844 | 1.6576–1.8081 | 7/0/0 | 161.49 | 91.44 |
| ref_yuva_strat | encode | qn_copy799_orig (public) | qn798 (public) | 7 | 1.0448 | 0.9863–1.0710 | 1.0160–1.0483 | 6/1/0 | 94.26 | 88.63 |
| ref_yuva_strat | encode | qn_merged (public) | qn798 (public) | 7 | 1.0505 | 0.9001–1.0953 | 0.9504–1.0890 | 5/2/0 | 94.71 | 88.63 |
| ref_yuva_strat | encode | qn_merged (public) | qn_copy799_orig (public) | 7 | 1.0061 | 0.8943–1.0427 | 0.9066–1.0328 | 4/3/0 | 94.71 | 94.26 |
| ref_yuva_strat | encode | qn_base (public) | qn798 (public) | 7 | 1.0174 | 0.9614–1.1004 | 0.9898–1.0952 | 5/2/0 | 91.44 | 88.63 |
| ref_yuva_strat | encode | qn_base (public) | qn_copy799_orig (public) | 7 | 0.9757 | 0.9403–1.0676 | 0.9701–1.0607 | 3/4/0 | 91.44 | 94.26 |
| ref_yuva_strat | encode | qn_base (public) | qn_merged (public) | 7 | 1.0031 | 0.9421–1.0879 | 0.9642–1.0705 | 4/3/0 | 91.44 | 94.71 |
| ref_yuva_strat | encode | qn_pruned (public) | qn798 (public) | 7 | 1.7314 | 1.6531–2.0130 | 1.6544–2.0038 | 7/0/0 | 161.49 | 88.63 |
| ref_yuva_strat | encode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.7569 | 1.5554–1.9263 | 1.5962–1.9178 | 7/0/0 | 161.49 | 94.26 |
| ref_yuva_strat | encode | qn_pruned (public) | qn_merged (public) | 7 | 1.8137 | 1.5954–1.9587 | 1.6482–1.9273 | 7/0/0 | 161.49 | 94.71 |
| ref_yuva_strat | decode | qn_pruned (public) | qn_base (public) | 7 | 1.5282 | 1.4314–1.6128 | 1.4774–1.5920 | 7/0/0 | 326.19 | 211.56 |
| ref_yuva_strat | decode | qn_copy799_orig (public) | qn798 (public) | 7 | 0.9026 | 0.8124–0.9944 | 0.8398–0.9671 | 1/6/0 | 185.48 | 203.58 |
| ref_yuva_strat | decode | qn_merged (public) | qn798 (public) | 7 | 1.3246 | 1.0733–1.4780 | 1.1705–1.4173 | 6/1/0 | 275.36 | 203.58 |
| ref_yuva_strat | decode | qn_merged (public) | qn_copy799_orig (public) | 7 | 1.5152 | 1.1719–1.6054 | 1.2553–1.5773 | 7/0/0 | 275.36 | 185.48 |
| ref_yuva_strat | decode | qn_base (public) | qn798 (public) | 7 | 1.0029 | 0.9495–1.1497 | 0.9570–1.1296 | 4/3/0 | 211.56 | 203.58 |
| ref_yuva_strat | decode | qn_base (public) | qn_copy799_orig (public) | 7 | 1.1681 | 1.0897–1.1922 | 1.1319–1.1760 | 7/0/0 | 211.56 | 185.48 |
| ref_yuva_strat | decode | qn_base (public) | qn_merged (public) | 7 | 0.7520 | 0.7420–0.9231 | 0.7444–0.8175 | 1/6/0 | 211.56 | 275.36 |
| ref_yuva_strat | decode | qn_pruned (public) | qn798 (public) | 7 | 1.5327 | 1.4077–1.7888 | 1.4769–1.7433 | 7/0/0 | 326.19 | 203.58 |
| ref_yuva_strat | decode | qn_pruned (public) | qn_copy799_orig (public) | 7 | 1.7586 | 1.5694–1.9268 | 1.6835–1.9202 | 7/0/0 | 326.19 | 185.48 |
| ref_yuva_strat | decode | qn_pruned (public) | qn_merged (public) | 7 | 1.1754 | 1.1127–1.4647 | 1.1138–1.3394 | 7/0/0 | 326.19 | 275.36 |
| rgba_full | encode | qn_pruned (public) | qn_base (public) | 5 | 1.0896 | 1.0074–1.2362 | 0.9680–1.2822 | 4/1/0 | 140.16 | 131.41 |
| rgba_full | encode | qoi_c (public) | qn_pruned (public) | 5 | 4.0672 | 3.6374–4.5010 | 3.5862–4.6313 | 5/0/0 | 557.07 | 140.16 |
| rgba_full | encode | qoi_c (public) | qn_base (public) | 5 | 4.5921 | 4.2214–4.6879 | 4.0471–4.7476 | 5/0/0 | 557.07 | 131.41 |
| rgba_full | encode | lz4_fast (public) | qn_pruned (public) | 5 | 6.1810 | 4.9719–6.6293 | 4.4313–6.8423 | 5/0/0 | 867.31 | 140.16 |
| rgba_full | encode | lz4_fast (public) | qn_base (public) | 5 | 6.6230 | 5.9294–7.0210 | 5.6818–7.2151 | 5/0/0 | 867.31 | 131.41 |
| rgba_full | encode | qn_pruned (prealloc) | qn_base (prealloc) | 5 | 1.1381 | 1.0654–1.1554 | 1.0197–1.1655 | 5/0/0 | 151.25 | 132.38 |
| rgba_full | encode | qoi_c (prealloc) | qn_pruned (prealloc) | 5 | 3.7410 | 3.3868–4.0973 | 3.2029–4.1602 | 5/0/0 | 560.14 | 151.25 |
| rgba_full | encode | qoi_c (prealloc) | qn_base (prealloc) | 5 | 4.1537 | 3.8199–4.5903 | 3.6454–4.7436 | 5/0/0 | 560.14 | 132.38 |
| rgba_full | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 5 | 6.0542 | 4.0164–8.0993 | 3.2719–9.2834 | 5/0/0 | 925.87 | 151.25 |
| rgba_full | encode | lz4_fast (prealloc) | qn_base (prealloc) | 5 | 6.8657 | 4.3950–9.2235 | 3.3363–10.5659 | 5/0/0 | 925.87 | 132.38 |
| rgba_full | encode | qn_base (prealloc) | qn_base (public) | 5 | 1.0033 | 0.9437–1.0735 | 0.9428–1.1176 | 3/2/0 | 132.38 | 131.41 |
| rgba_full | encode | qn_pruned (prealloc) | qn_pruned (public) | 5 | 0.9747 | 0.8886–1.1933 | 0.8389–1.3165 | 2/3/0 | 151.25 | 140.16 |
| rgba_full | encode | qoi_c (prealloc) | qoi_c (public) | 5 | 0.8954 | 0.8007–1.1159 | 0.7493–1.1826 | 2/3/0 | 560.14 | 557.07 |
| rgba_full | encode | lz4_fast (prealloc) | lz4_fast (public) | 5 | 0.9547 | 0.6577–1.5412 | 0.4994–1.7576 | 2/3/0 | 925.87 | 867.31 |
| rgba_full | decode | qn_pruned (public) | qn_base (public) | 5 | 1.3710 | 1.1687–1.6195 | 1.1437–1.7183 | 5/0/0 | 258.96 | 184.73 |
| rgba_full | decode | qoi_c (public) | qn_pruned (public) | 5 | 3.1060 | 2.6141–4.0223 | 2.3546–4.1027 | 5/0/0 | 816.22 | 258.96 |
| rgba_full | decode | qoi_c (public) | qn_base (public) | 5 | 4.4623 | 3.7043–5.1820 | 3.2281–5.3371 | 5/0/0 | 816.22 | 184.73 |
| rgba_full | decode | lz4_fast (public) | qn_pruned (public) | 5 | 13.5728 | 6.2766–15.2958 | 5.6925–15.3561 | 5/0/0 | 3764.18 | 258.96 |
| rgba_full | decode | lz4_fast (public) | qn_base (public) | 5 | 20.8461 | 7.3577–23.0300 | 6.5103–23.3226 | 5/0/0 | 3764.18 | 184.73 |
| rgba_full | decode | qn_pruned (prealloc) | qn_base (prealloc) | 5 | 1.2479 | 1.1303–1.4438 | 1.1190–1.4607 | 5/0/0 | 226.82 | 184.17 |
| rgba_full | decode | qoi_c (prealloc) | qn_pruned (prealloc) | 5 | 2.9449 | 2.5400–3.5155 | 2.4429–3.5255 | 5/0/0 | 667.97 | 226.82 |
| rgba_full | decode | qoi_c (prealloc) | qn_base (prealloc) | 5 | 3.6750 | 2.8726–5.0761 | 2.7337–5.1496 | 5/0/0 | 667.97 | 184.17 |
| rgba_full | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 5 | 9.5780 | 8.1076–16.9628 | 7.5264–18.3380 | 5/0/0 | 2172.50 | 226.82 |
| rgba_full | decode | lz4_fast (prealloc) | qn_base (prealloc) | 5 | 11.9525 | 10.2998–21.4732 | 10.0483–21.7638 | 5/0/0 | 2172.50 | 184.17 |
| rgba_full | decode | qn_base (prealloc) | qn_base (public) | 5 | 1.0255 | 0.9709–1.1188 | 0.9623–1.1700 | 3/2/0 | 184.17 | 184.73 |
| rgba_full | decode | qn_pruned (prealloc) | qn_pruned (public) | 5 | 0.9889 | 0.8190–1.1226 | 0.7811–1.1913 | 2/3/0 | 226.82 | 258.96 |
| rgba_full | decode | qoi_c (prealloc) | qoi_c (public) | 5 | 1.0237 | 0.6532–1.1297 | 0.6384–1.1526 | 3/2/0 | 667.97 | 816.22 |
| rgba_full | decode | lz4_fast (prealloc) | lz4_fast (public) | 5 | 1.0553 | 0.5115–2.1323 | 0.4847–2.4817 | 3/2/0 | 2172.50 | 3764.18 |
| yuva_full | encode | qn_pruned (public) | qn_base (public) | 5 | 1.9662 | 1.8803–2.1797 | 1.8678–2.2854 | 5/0/0 | 124.79 | 63.40 |
| yuva_full | encode | qn_nogap (public) | qn_pruned (public) | 5 | 1.0891 | 1.0019–1.1339 | 0.9841–1.1509 | 4/1/0 | 140.53 | 124.79 |
| yuva_full | encode | qn_nogap (public) | qn_base (public) | 5 | 2.2406 | 1.9351–2.3155 | 1.8690–2.3506 | 5/0/0 | 140.53 | 63.40 |
| yuva_full | encode | lz4_fast (public) | qn_pruned (public) | 5 | 6.7237 | 6.0706–8.6308 | 5.7167–8.7282 | 5/0/0 | 861.64 | 124.79 |
| yuva_full | encode | lz4_fast (public) | qn_base (public) | 5 | 13.5908 | 11.6761–18.4139 | 11.2403–19.9472 | 5/0/0 | 861.64 | 63.40 |
| yuva_full | encode | qoy_e2e (public) | qn_pruned (public) | 5 | 4.4975 | 4.0519–5.2763 | 3.9321–5.5545 | 5/0/0 | 549.14 | 124.79 |
| yuva_full | encode | qoy_e2e (public) | qn_base (public) | 5 | 9.5543 | 7.8278–10.4407 | 7.3443–10.5489 | 5/0/0 | 549.14 | 63.40 |
| yuva_full | encode | qn_pruned (prealloc) | qn_base (prealloc) | 5 | 1.7706 | 1.1826–2.0537 | 1.0772–2.1819 | 5/0/0 | 119.68 | 65.98 |
| yuva_full | encode | qn_nogap (prealloc) | qn_pruned (prealloc) | 5 | 1.0709 | 1.0152–1.4519 | 1.0089–1.6089 | 5/0/0 | 130.68 | 119.68 |
| yuva_full | encode | qn_nogap (prealloc) | qn_base (prealloc) | 5 | 1.9936 | 1.5048–2.2029 | 1.3525–2.2359 | 5/0/0 | 130.68 | 65.98 |
| yuva_full | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 5 | 8.9139 | 7.8051–12.1879 | 7.5953–13.3688 | 5/0/0 | 968.60 | 119.68 |
| yuva_full | encode | lz4_fast (prealloc) | qn_base (prealloc) | 5 | 15.1156 | 14.1390–16.2562 | 13.9643–16.5719 | 5/0/0 | 968.60 | 65.98 |
| yuva_full | encode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 5 | 5.0047 | 4.1350–5.5398 | 4.0594–5.6627 | 5/0/0 | 517.68 | 119.68 |
| yuva_full | encode | qoy_e2e (prealloc) | qn_base (prealloc) | 5 | 7.9086 | 6.4979–8.8595 | 5.7689–8.8611 | 5/0/0 | 517.68 | 65.98 |
| yuva_full | encode | qn_base (prealloc) | qn_base (public) | 5 | 1.0650 | 0.9352–1.2339 | 0.9219–1.2637 | 3/2/0 | 65.98 | 63.40 |
| yuva_full | encode | qn_pruned (prealloc) | qn_pruned (public) | 5 | 0.9519 | 0.7012–0.9807 | 0.6745–0.9951 | 0/5/0 | 119.68 | 124.79 |
| yuva_full | encode | qn_nogap (prealloc) | qn_nogap (public) | 5 | 0.9360 | 0.8043–1.0670 | 0.7272–1.1027 | 2/3/0 | 130.68 | 140.53 |
| yuva_full | encode | qoy_e2e (prealloc) | qoy_e2e (public) | 5 | 0.9547 | 0.7635–1.0122 | 0.6503–1.0285 | 1/4/0 | 517.68 | 549.14 |
| yuva_full | encode | lz4_fast (prealloc) | lz4_fast (public) | 5 | 1.1241 | 0.9559–1.3656 | 0.8847–1.4954 | 4/1/0 | 968.60 | 861.64 |
| yuva_full | decode | qn_pruned (public) | qn_base (public) | 5 | 1.4071 | 1.0399–1.9926 | 0.9636–2.2529 | 4/1/0 | 187.79 | 126.92 |
| yuva_full | decode | qn_nogap (public) | qn_pruned (public) | 5 | 1.1420 | 0.8571–1.3703 | 0.7706–1.4259 | 3/2/0 | 200.21 | 187.79 |
| yuva_full | decode | qn_nogap (public) | qn_base (public) | 5 | 1.5812 | 1.4186–1.6844 | 1.3740–1.7360 | 5/0/0 | 200.21 | 126.92 |
| yuva_full | decode | lz4_fast (public) | qn_pruned (public) | 5 | 21.7689 | 11.2618–23.7055 | 10.7517–24.7151 | 5/0/0 | 2622.29 | 187.79 |
| yuva_full | decode | lz4_fast (public) | qn_base (public) | 5 | 24.2227 | 19.9520–30.1477 | 19.2692–31.2262 | 5/0/0 | 2622.29 | 126.92 |
| yuva_full | decode | qoy_e2e (public) | qn_pruned (public) | 5 | 3.4085 | 2.3233–4.0988 | 2.1277–4.2801 | 5/0/0 | 532.09 | 187.79 |
| yuva_full | decode | qoy_e2e (public) | qn_base (public) | 5 | 4.4174 | 4.1515–4.7952 | 4.1243–4.7963 | 5/0/0 | 532.09 | 126.92 |
| yuva_full | decode | qn_pruned (prealloc) | qn_base (prealloc) | 5 | 1.5658 | 1.5148–1.6312 | 1.4828–1.6326 | 5/0/0 | 206.23 | 127.37 |
| yuva_full | decode | qn_nogap (prealloc) | qn_pruned (prealloc) | 5 | 0.9005 | 0.7477–0.9729 | 0.6672–0.9752 | 0/5/0 | 186.94 | 206.23 |
| yuva_full | decode | qn_nogap (prealloc) | qn_base (prealloc) | 5 | 1.4178 | 1.2151–1.4913 | 1.0869–1.5270 | 5/0/0 | 186.94 | 127.37 |
| yuva_full | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 5 | 18.5743 | 13.2703–19.9458 | 13.0403–20.3917 | 5/0/0 | 3830.56 | 206.23 |
| yuva_full | decode | lz4_fast (prealloc) | qn_base (prealloc) | 5 | 28.5836 | 21.1427–31.2254 | 20.4189–31.8702 | 5/0/0 | 3830.56 | 127.37 |
| yuva_full | decode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 5 | 3.3134 | 2.7751–3.4309 | 2.5837–3.4405 | 5/0/0 | 662.50 | 206.23 |
| yuva_full | decode | qoy_e2e (prealloc) | qn_base (prealloc) | 5 | 4.9131 | 4.4433–5.4975 | 4.2089–5.5778 | 5/0/0 | 662.50 | 127.37 |
| yuva_full | decode | qn_base (prealloc) | qn_base (public) | 5 | 1.0036 | 0.9844–1.2128 | 0.9793–1.3477 | 3/2/0 | 127.37 | 126.92 |
| yuva_full | decode | qn_pruned (prealloc) | qn_pruned (public) | 5 | 1.0647 | 0.9938–1.4920 | 0.9745–1.5914 | 4/1/0 | 206.23 | 187.79 |
| yuva_full | decode | qn_nogap (prealloc) | qn_nogap (public) | 5 | 0.9040 | 0.8662–1.0289 | 0.8438–1.0883 | 1/4/0 | 186.94 | 200.21 |
| yuva_full | decode | qoy_e2e (prealloc) | qoy_e2e (public) | 5 | 1.1834 | 1.0764–1.2841 | 1.0350–1.3352 | 5/0/0 | 662.50 | 532.09 |
| yuva_full | decode | lz4_fast (prealloc) | lz4_fast (public) | 5 | 1.1081 | 0.9363–1.4732 | 0.9249–1.6835 | 3/2/0 | 3830.56 | 2622.29 |
| rgb_full | encode | qn_pruned (public) | qn_base (public) | 3 | 1.1518 | 1.1407–1.1671 | 1.1379–1.1709 | 3/0/0 | 75.97 | 65.00 |
| rgb_full | encode | qoi_c (public) | qn_pruned (public) | 3 | 4.3411 | 3.7804–4.4790 | 3.6402–4.5135 | 3/0/0 | 333.84 | 75.97 |
| rgb_full | encode | qoi_c (public) | qn_base (public) | 3 | 4.9396 | 4.3978–5.1467 | 4.2623–5.1984 | 3/0/0 | 333.84 | 65.00 |
| rgb_full | encode | lz4_fast (public) | qn_pruned (public) | 3 | 8.3848 | 7.0892–9.1935 | 6.7654–9.3957 | 3/0/0 | 627.71 | 75.97 |
| rgb_full | encode | lz4_fast (public) | qn_base (public) | 3 | 9.6572 | 8.2687–10.4844 | 7.9216–10.6912 | 3/0/0 | 627.71 | 65.00 |
| rgb_full | encode | qn_pruned (prealloc) | qn_base (prealloc) | 3 | 1.1537 | 1.1364–1.1765 | 1.1321–1.1822 | 3/0/0 | 76.65 | 66.22 |
| rgb_full | encode | qoi_c (prealloc) | qn_pruned (prealloc) | 3 | 4.4067 | 4.3078–4.4792 | 4.2831–4.4974 | 3/0/0 | 344.72 | 76.65 |
| rgb_full | encode | qoi_c (prealloc) | qn_base (prealloc) | 3 | 5.0913 | 4.9715–5.1859 | 4.9416–5.2096 | 3/0/0 | 344.72 | 66.22 |
| rgb_full | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 3 | 8.6971 | 8.6127–9.1440 | 8.5916–9.2557 | 3/0/0 | 680.89 | 76.65 |
| rgb_full | encode | lz4_fast (prealloc) | qn_base (prealloc) | 3 | 10.2816 | 9.9863–10.4387 | 9.9125–10.4780 | 3/0/0 | 680.89 | 66.22 |
| rgb_full | encode | qn_base (prealloc) | qn_base (public) | 3 | 0.9799 | 0.9696–1.0293 | 0.9671–1.0417 | 1/2/0 | 66.22 | 65.00 |
| rgb_full | encode | qn_pruned (prealloc) | qn_pruned (public) | 3 | 1.0180 | 0.9659–1.0227 | 0.9529–1.0239 | 2/1/0 | 76.65 | 75.97 |
| rgb_full | encode | qoi_c (prealloc) | qoi_c (public) | 3 | 1.0334 | 1.0229–1.1036 | 1.0202–1.1212 | 3/0/0 | 344.72 | 333.84 |
| rgb_full | encode | lz4_fast (prealloc) | lz4_fast (public) | 3 | 1.1302 | 0.9799–1.1941 | 0.9423–1.2101 | 2/1/0 | 680.89 | 627.71 |
| rgb_full | decode | qn_pruned (public) | qn_base (public) | 3 | 1.6981 | 1.5194–1.6994 | 1.4747–1.6997 | 3/0/0 | 146.63 | 86.35 |
| rgb_full | decode | qoi_c (public) | qn_pruned (public) | 3 | 2.9242 | 2.3947–3.2604 | 2.2623–3.3445 | 3/0/0 | 404.75 | 146.63 |
| rgb_full | decode | qoi_c (public) | qn_base (public) | 3 | 4.9321 | 4.0597–4.9627 | 3.8416–4.9703 | 3/0/0 | 404.75 | 86.35 |
| rgb_full | decode | lz4_fast (public) | qn_pruned (public) | 3 | 22.2183 | 13.9987–24.0189 | 11.9437–24.4690 | 3/0/0 | 2961.22 | 146.63 |
| rgb_full | decode | lz4_fast (public) | qn_base (public) | 3 | 36.0843 | 23.4422–37.4284 | 20.2817–37.7645 | 3/0/0 | 2961.22 | 86.35 |
| rgb_full | decode | qn_pruned (prealloc) | qn_base (prealloc) | 3 | 1.7312 | 1.4238–1.7498 | 1.3470–1.7544 | 3/0/0 | 143.98 | 85.74 |
| rgb_full | decode | qoi_c (prealloc) | qn_pruned (prealloc) | 3 | 2.8049 | 2.7948–3.5243 | 2.7922–3.7042 | 3/0/0 | 420.38 | 143.98 |
| rgb_full | decode | qoi_c (prealloc) | qn_base (prealloc) | 3 | 4.9209 | 4.8513–4.9758 | 4.8338–4.9896 | 3/0/0 | 420.38 | 85.74 |
| rgb_full | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 3 | 14.5478 | 13.8681–16.9979 | 13.6982–17.6105 | 3/0/0 | 1972.29 | 143.98 |
| rgb_full | decode | lz4_fast (prealloc) | qn_base (prealloc) | 3 | 24.0323 | 20.4831–29.1960 | 19.5958–30.4869 | 3/0/0 | 1972.29 | 85.74 |
| rgb_full | decode | qn_base (prealloc) | qn_base (public) | 3 | 0.9949 | 0.9593–1.0348 | 0.9504–1.0447 | 1/2/0 | 85.74 | 86.35 |
| rgb_full | decode | qn_pruned (prealloc) | qn_pruned (public) | 3 | 0.9819 | 0.9598–1.0070 | 0.9543–1.0133 | 1/2/0 | 143.98 | 146.63 |
| rgb_full | decode | qoi_c (prealloc) | qoi_c (public) | 3 | 1.0569 | 0.9855–1.1853 | 0.9676–1.2174 | 2/1/0 | 420.38 | 404.75 |
| rgb_full | decode | lz4_fast (prealloc) | lz4_fast (public) | 3 | 0.8032 | 0.6145–1.0616 | 0.5674–1.1261 | 1/2/0 | 1972.29 | 2961.22 |
| i420_full | encode | qn_pruned (public) | qn_base (public) | 3 | 1.7100 | 1.6165–1.7193 | 1.5931–1.7216 | 3/0/0 | 63.19 | 36.97 |
| i420_full | encode | lz4_fast (public) | qn_pruned (public) | 3 | 9.7290 | 8.1330–10.1837 | 7.7340–10.2974 | 3/0/0 | 606.18 | 63.19 |
| i420_full | encode | lz4_fast (public) | qn_base (public) | 3 | 15.4996 | 13.6801–17.2826 | 13.2253–17.7283 | 3/0/0 | 606.18 | 36.97 |
| i420_full | encode | qoy_e2e (public) | qn_pruned (public) | 3 | 5.7051 | 4.8448–5.7274 | 4.6298–5.7329 | 3/0/0 | 360.71 | 63.19 |
| i420_full | encode | qoy_e2e (public) | qn_base (public) | 3 | 9.7558 | 7.8518–9.8472 | 7.3758–9.8700 | 3/0/0 | 360.71 | 36.97 |
| i420_full | encode | qn_pruned (prealloc) | qn_base (prealloc) | 3 | 1.5059 | 1.4074–1.5998 | 1.3828–1.6233 | 3/0/0 | 57.31 | 40.85 |
| i420_full | encode | lz4_fast (prealloc) | qn_pruned (prealloc) | 3 | 10.9345 | 10.1005–12.2520 | 9.8920–12.5814 | 3/0/0 | 634.10 | 57.31 |
| i420_full | encode | lz4_fast (prealloc) | qn_base (prealloc) | 3 | 17.3978 | 15.3967–17.6796 | 14.8964–17.7500 | 3/0/0 | 634.10 | 40.85 |
| i420_full | encode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 3 | 5.3608 | 4.9800–5.9804 | 4.8848–6.1353 | 3/0/0 | 343.64 | 57.31 |
| i420_full | encode | qoy_e2e (prealloc) | qn_base (prealloc) | 3 | 8.0728 | 7.9582–8.4018 | 7.9295–8.4841 | 3/0/0 | 343.64 | 40.85 |
| i420_full | encode | qn_base (prealloc) | qn_base (public) | 3 | 1.1049 | 0.9431–1.1487 | 0.9027–1.1597 | 2/1/0 | 40.85 | 36.97 |
| i420_full | encode | qn_pruned (prealloc) | qn_pruned (public) | 3 | 0.9198 | 0.8987–0.9954 | 0.8935–1.0144 | 1/2/0 | 57.31 | 63.19 |
| i420_full | encode | qoy_e2e (prealloc) | qoy_e2e (public) | 3 | 0.9608 | 0.9510–0.9685 | 0.9485–0.9704 | 0/3/0 | 343.64 | 360.71 |
| i420_full | encode | lz4_fast (prealloc) | lz4_fast (public) | 3 | 1.0337 | 0.9863–1.3695 | 0.9744–1.4534 | 2/1/0 | 634.10 | 606.18 |
| i420_full | decode | qn_pruned (public) | qn_base (public) | 3 | 1.5542 | 1.4344–1.5869 | 1.4044–1.5950 | 3/0/0 | 76.56 | 50.53 |
| i420_full | decode | lz4_fast (public) | qn_pruned (public) | 3 | 19.8827 | 17.7500–33.4341 | 17.2168–36.8220 | 3/0/0 | 1521.64 | 76.56 |
| i420_full | decode | lz4_fast (public) | qn_base (public) | 3 | 27.9231 | 27.5535–51.3680 | 27.4611–57.2292 | 3/0/0 | 1521.64 | 50.53 |
| i420_full | decode | qoy_e2e (public) | qn_pruned (public) | 3 | 5.2453 | 5.1568–5.3977 | 5.1347–5.4358 | 3/0/0 | 411.96 | 76.56 |
| i420_full | decode | qoy_e2e (public) | qn_base (public) | 3 | 8.1524 | 7.7377–8.1825 | 7.6340–8.1900 | 3/0/0 | 411.96 | 50.53 |
| i420_full | decode | qn_pruned (prealloc) | qn_base (prealloc) | 3 | 1.5109 | 1.4815–1.5948 | 1.4741–1.6157 | 3/0/0 | 74.73 | 48.13 |
| i420_full | decode | lz4_fast (prealloc) | qn_pruned (prealloc) | 3 | 26.6788 | 21.7159–29.8849 | 20.4752–30.6864 | 3/0/0 | 1993.83 | 74.73 |
| i420_full | decode | lz4_fast (prealloc) | qn_base (prealloc) | 3 | 43.1061 | 33.3694–44.8097 | 30.9352–45.2356 | 3/0/0 | 1993.83 | 48.13 |
| i420_full | decode | qoy_e2e (prealloc) | qn_pruned (prealloc) | 3 | 5.0319 | 4.6001–5.9128 | 4.4921–6.1330 | 3/0/0 | 376.06 | 74.73 |
| i420_full | decode | qoy_e2e (prealloc) | qn_base (prealloc) | 3 | 8.1302 | 7.0556–8.8587 | 6.7870–9.0408 | 3/0/0 | 376.06 | 48.13 |
| i420_full | decode | qn_base (prealloc) | qn_base (public) | 3 | 1.0027 | 0.8796–1.0404 | 0.8488–1.0498 | 2/1/0 | 48.13 | 50.53 |
| i420_full | decode | qn_pruned (prealloc) | qn_pruned (public) | 3 | 0.9765 | 0.9367–1.0118 | 0.9267–1.0206 | 1/2/0 | 74.73 | 76.56 |
| i420_full | decode | qoy_e2e (prealloc) | qoy_e2e (public) | 3 | 0.9040 | 0.8800–1.0663 | 0.8740–1.1069 | 1/2/0 | 376.06 | 411.96 |
| i420_full | decode | lz4_fast (prealloc) | lz4_fast (public) | 3 | 1.3103 | 0.7161–1.5835 | 0.5675–1.6517 | 2/1/0 | 1993.83 | 1521.64 |
| ref_rgba_full | encode | qn_pruned (public) | qn_base (public) | 5 | 1.1231 | 1.1034–1.1670 | 1.0939–1.1921 | 5/0/0 | 154.96 | 141.53 |
| ref_rgba_full | encode | qn_copy799_orig (public) | qn798 (public) | 5 | 1.0019 | 0.9701–1.0871 | 0.9498–1.1350 | 4/1/0 | 138.59 | 138.33 |
| ref_rgba_full | encode | qn_merged (public) | qn798 (public) | 5 | 1.0156 | 0.9919–1.1240 | 0.9903–1.1783 | 3/2/0 | 140.16 | 138.33 |
| ref_rgba_full | encode | qn_merged (public) | qn_copy799_orig (public) | 5 | 1.0381 | 0.9836–1.0578 | 0.9794–1.0693 | 3/2/0 | 140.16 | 138.59 |
| ref_rgba_full | encode | qn_base (public) | qn798 (public) | 5 | 1.0234 | 0.9520–1.0971 | 0.9126–1.1407 | 4/1/0 | 141.53 | 138.33 |
| ref_rgba_full | encode | qn_base (public) | qn_copy799_orig (public) | 5 | 1.0107 | 0.9785–1.0194 | 0.9608–1.0215 | 4/1/0 | 141.53 | 138.59 |
| ref_rgba_full | encode | qn_base (public) | qn_merged (public) | 5 | 0.9815 | 0.9264–1.0310 | 0.8986–1.0376 | 2/3/0 | 141.53 | 140.16 |
| ref_rgba_full | encode | qn_pruned (public) | qn798 (public) | 5 | 1.1301 | 1.1041–1.2327 | 1.0879–1.2882 | 5/0/0 | 154.96 | 138.33 |
| ref_rgba_full | encode | qn_pruned (public) | qn_copy799_orig (public) | 5 | 1.1349 | 1.1188–1.1465 | 1.1116–1.1472 | 5/0/0 | 154.96 | 138.59 |
| ref_rgba_full | encode | qn_pruned (public) | qn_merged (public) | 5 | 1.1024 | 1.0800–1.1387 | 1.0712–1.1413 | 5/0/0 | 154.96 | 140.16 |
| ref_rgba_full | decode | qn_pruned (public) | qn_base (public) | 5 | 1.4419 | 1.3559–1.4866 | 1.3466–1.4963 | 5/0/0 | 273.42 | 192.67 |
| ref_rgba_full | decode | qn_copy799_orig (public) | qn798 (public) | 5 | 0.9749 | 0.9572–1.0175 | 0.9567–1.0444 | 1/4/0 | 196.93 | 201.56 |
| ref_rgba_full | decode | qn_merged (public) | qn798 (public) | 5 | 1.0297 | 1.0016–1.0562 | 0.9903–1.0562 | 4/1/0 | 205.85 | 201.56 |
| ref_rgba_full | decode | qn_merged (public) | qn_copy799_orig (public) | 5 | 1.0540 | 1.0130–1.0872 | 1.0113–1.1023 | 5/0/0 | 205.85 | 196.93 |
| ref_rgba_full | decode | qn_base (public) | qn798 (public) | 5 | 0.9559 | 0.9386–1.0003 | 0.9289–1.0229 | 1/4/0 | 192.67 | 201.56 |
| ref_rgba_full | decode | qn_base (public) | qn_copy799_orig (public) | 5 | 0.9794 | 0.9739–0.9934 | 0.9709–0.9950 | 0/5/0 | 192.67 | 196.93 |
| ref_rgba_full | decode | qn_base (public) | qn_merged (public) | 5 | 0.9283 | 0.9064–0.9728 | 0.9026–0.9757 | 0/5/0 | 192.67 | 205.85 |
| ref_rgba_full | decode | qn_pruned (public) | qn798 (public) | 5 | 1.4014 | 1.3164–1.4186 | 1.3011–1.4264 | 5/0/0 | 273.42 | 201.56 |
| ref_rgba_full | decode | qn_pruned (public) | qn_copy799_orig (public) | 5 | 1.3999 | 1.3374–1.4693 | 1.3346–1.4888 | 5/0/0 | 273.42 | 196.93 |
| ref_rgba_full | decode | qn_pruned (public) | qn_merged (public) | 5 | 1.3268 | 1.3143–1.3601 | 1.3139–1.3664 | 5/0/0 | 273.42 | 205.85 |
| ref_yuva_full | encode | qn_pruned (public) | qn_base (public) | 5 | 1.7849 | 1.7340–1.8800 | 1.7204–1.9188 | 5/0/0 | 126.83 | 70.50 |
| ref_yuva_full | encode | qn_copy799_orig (public) | qn798 (public) | 5 | 0.9749 | 0.9472–1.0109 | 0.9382–1.0130 | 2/3/0 | 70.69 | 71.62 |
| ref_yuva_full | encode | qn_merged (public) | qn798 (public) | 5 | 0.9374 | 0.9333–1.0286 | 0.9311–1.0450 | 2/3/0 | 68.92 | 71.62 |
| ref_yuva_full | encode | qn_merged (public) | qn_copy799_orig (public) | 5 | 0.9910 | 0.9630–1.0218 | 0.9550–1.0370 | 1/4/0 | 68.92 | 70.69 |
| ref_yuva_full | encode | qn_base (public) | qn798 (public) | 5 | 1.0162 | 0.9720–1.0313 | 0.9442–1.0374 | 4/1/0 | 70.50 | 71.62 |
| ref_yuva_full | encode | qn_base (public) | qn_copy799_orig (public) | 5 | 1.0293 | 0.9933–1.0652 | 0.9827–1.0804 | 4/1/0 | 70.50 | 70.69 |
| ref_yuva_full | encode | qn_base (public) | qn_merged (public) | 5 | 1.0184 | 0.9988–1.0874 | 0.9926–1.0914 | 4/1/0 | 70.50 | 68.92 |
| ref_yuva_full | encode | qn_pruned (public) | qn798 (public) | 5 | 1.8248 | 1.6932–1.9228 | 1.6564–1.9448 | 5/0/0 | 126.83 | 71.62 |
| ref_yuva_full | encode | qn_pruned (public) | qn_copy799_orig (public) | 5 | 1.8015 | 1.7517–1.9939 | 1.7240–2.0730 | 5/0/0 | 126.83 | 70.69 |
| ref_yuva_full | encode | qn_pruned (public) | qn_merged (public) | 5 | 1.8178 | 1.7844–1.9959 | 1.7684–2.0747 | 5/0/0 | 126.83 | 68.92 |
| ref_yuva_full | decode | qn_pruned (public) | qn_base (public) | 5 | 1.6059 | 1.5906–1.6540 | 1.5882–1.6716 | 5/0/0 | 218.75 | 135.95 |
| ref_yuva_full | decode | qn_copy799_orig (public) | qn798 (public) | 5 | 0.9232 | 0.8943–0.9428 | 0.8898–0.9530 | 0/5/0 | 123.75 | 134.53 |
| ref_yuva_full | decode | qn_merged (public) | qn798 (public) | 5 | 1.3441 | 1.2878–1.3567 | 1.2648–1.3603 | 5/0/0 | 181.59 | 134.53 |
| ref_yuva_full | decode | qn_merged (public) | qn_copy799_orig (public) | 5 | 1.4559 | 1.4238–1.4632 | 1.4214–1.4674 | 5/0/0 | 181.59 | 123.75 |
| ref_yuva_full | decode | qn_base (public) | qn798 (public) | 5 | 0.9899 | 0.9629–1.0208 | 0.9478–1.0299 | 2/3/0 | 135.95 | 134.53 |
| ref_yuva_full | decode | qn_base (public) | qn_copy799_orig (public) | 5 | 1.0860 | 1.0466–1.1088 | 1.0342–1.1156 | 5/0/0 | 135.95 | 123.75 |
| ref_yuva_full | decode | qn_base (public) | qn_merged (public) | 5 | 0.7487 | 0.7328–0.7595 | 0.7245–0.7662 | 0/5/0 | 135.95 | 181.59 |
| ref_yuva_full | decode | qn_pruned (public) | qn798 (public) | 5 | 1.6393 | 1.5355–1.6514 | 1.5110–1.6539 | 5/0/0 | 218.75 | 134.53 |
| ref_yuva_full | decode | qn_pruned (public) | qn_copy799_orig (public) | 5 | 1.7448 | 1.7104–1.7819 | 1.6981–1.7915 | 5/0/0 | 218.75 | 123.75 |
| ref_yuva_full | decode | qn_pruned (public) | qn_merged (public) | 5 | 1.2111 | 1.1913–1.2235 | 1.1891–1.2305 | 5/0/0 | 218.75 | 181.59 |

## Stream byte changes (baseline_bytes - variant_bytes; saved_pct relative to baseline)

| view | items | raw B | comparison | baseline | baseline B | variant | variant B | delta B | saved % |
|---|---:|---:|---|---|---:|---|---:|---:|---:|
| rgba_full148 | 148 | 318129564 | copy799_vs_798 | qn798 | 40385214 | qn_copy799_orig | 40251951 | 133263 | 0.3300 |
| rgba_full148 | 148 | 318129564 | merged_vs_798 | qn798 | 40385214 | qn_merged | 40251951 | 133263 | 0.3300 |
| rgba_full144 | 144 | 313405260 | copy799_vs_798 | qn798 | 38929148 | qn_copy799_orig | 38796880 | 132268 | 0.3398 |
| rgba_full144 | 144 | 313405260 | merged_vs_798 | qn798 | 38929148 | qn_merged | 38796880 | 132268 | 0.3398 |
| rgba_main7 | 7 | 10335248 | copy799_vs_798 | qn798 | 329255 | qn_copy799_orig | 325177 | 4078 | 1.2386 |
| rgba_main7 | 7 | 10335248 | merged_vs_798 | qn798 | 329255 | qn_merged | 325177 | 4078 | 1.2386 |
| yuva_full119 | 119 | 187906340 | copy799_vs_798 | qn798 | 21851087 | qn_copy799_orig | 21851087 | 0 | 0.0000 |
| yuva_full119 | 119 | 187906340 | merged_vs_798 | qn798 | 21851087 | qn_merged | 21851087 | 0 | 0.0000 |
| yuva_full119 | 119 | 187906340 | gap8_vs_nogap | qn_nogap | 22324999 | qn_base | 21851087 | 473912 | 2.1228 |
| yuva_main7 | 7 | 11979530 | copy799_vs_798 | qn798 | 367118 | qn_copy799_orig | 367118 | 0 | 0.0000 |
| yuva_main7 | 7 | 11979530 | merged_vs_798 | qn798 | 367118 | qn_merged | 367118 | 0 | 0.0000 |
| yuva_main7 | 7 | 11979530 | gap8_vs_nogap | qn_nogap | 385226 | qn_base | 367118 | 18108 | 4.7006 |
| i420_full320 | 320 | 2078679780 | copy799_vs_798 | qn798 | 618922107 | qn_copy799_orig | 618922107 | 0 | 0.0000 |
| i420_full320 | 320 | 2078679780 | merged_vs_798 | qn798 | 618922107 | qn_merged | 618922107 | 0 | 0.0000 |
| i420_full320 | 320 | 2078679780 | gap8_vs_nogap | qn_nogap | 618922107 | qn_base | 618922107 | 0 | 0.0000 |
| i420_main8 | 8 | 17011956 | copy799_vs_798 | qn798 | 3803167 | qn_copy799_orig | 3803167 | 0 | 0.0000 |
| i420_main8 | 8 | 17011956 | merged_vs_798 | qn798 | 3803167 | qn_merged | 3803167 | 0 | 0.0000 |
| i420_main8 | 8 | 17011956 | gap8_vs_nogap | qn_nogap | 3803167 | qn_base | 3803167 | 0 | 0.0000 |
| rgb_full59 | 59 | 1161307146 | copy799_vs_798 | qn798 | 373122995 | qn_copy799_orig | 373122995 | 0 | 0.0000 |
| rgb_full59 | 59 | 1161307146 | merged_vs_798 | qn798 | 373122995 | qn_merged | 373122995 | 0 | 0.0000 |
| new4_rgba | 4 | 4724304 | copy799_vs_798 | qn798 | 1456066 | qn_copy799_orig | 1455071 | 995 | 0.0683 |
| new4_rgba | 4 | 4724304 | merged_vs_798 | qn798 | 1456066 | qn_merged | 1455071 | 995 | 0.0683 |
| new4_i420 | 4 | 1771814 | copy799_vs_798 | qn798 | 511741 | qn_copy799_orig | 511741 | 0 | 0.0000 |
| new4_i420 | 4 | 1771814 | merged_vs_798 | qn798 | 511741 | qn_merged | 511741 | 0 | 0.0000 |
| new4_i420 | 4 | 1771814 | gap8_vs_nogap | qn_nogap | 511741 | qn_base | 511741 | 0 | 0.0000 |
| new4_yuva | 4 | 2952890 | copy799_vs_798 | qn798 | 699393 | qn_copy799_orig | 699393 | 0 | 0.0000 |
| new4_yuva | 4 | 2952890 | merged_vs_798 | qn798 | 699393 | qn_merged | 699393 | 0 | 0.0000 |
| new4_yuva | 4 | 2952890 | gap8_vs_nogap | qn_nogap | 704659 | qn_base | 699393 | 5266 | 0.7473 |
| bear_rgba | 1 | 8388608 | copy799_vs_798 | qn798 | 245266 | qn_copy799_orig | 242357 | 2909 | 1.1861 |
| bear_rgba | 1 | 8388608 | merged_vs_798 | qn798 | 245266 | qn_merged | 242357 | 2909 | 1.1861 |
| bear_i420 | 1 | 3145728 | copy799_vs_798 | qn798 | 203325 | qn_copy799_orig | 203325 | 0 | 0.0000 |
| bear_i420 | 1 | 3145728 | merged_vs_798 | qn798 | 203325 | qn_merged | 203325 | 0 | 0.0000 |
| bear_i420 | 1 | 3145728 | gap8_vs_nogap | qn_nogap | 203325 | qn_base | 203325 | 0 | 0.0000 |
| bear_yuva | 1 | 5242880 | copy799_vs_798 | qn798 | 262061 | qn_copy799_orig | 262061 | 0 | 0.0000 |
| bear_yuva | 1 | 5242880 | merged_vs_798 | qn798 | 262061 | qn_merged | 262061 | 0 | 0.0000 |
| bear_yuva | 1 | 5242880 | gap8_vs_nogap | qn_nogap | 280619 | qn_base | 262061 | 18558 | 6.6132 |
| rgb_strat | 12 | 203866488 | copy799_vs_798 | qn798 | 56112513 | qn_copy799_orig | 56112513 | 0 | 0.0000 |
| rgb_strat | 12 | 203866488 | merged_vs_798 | qn798 | 56112513 | qn_merged | 56112513 | 0 | 0.0000 |
| rgba_strat | 32 | 51220004 | copy799_vs_798 | qn798 | 3558889 | qn_copy799_orig | 3541551 | 17338 | 0.4872 |
| rgba_strat | 32 | 51220004 | merged_vs_798 | qn798 | 3558889 | qn_merged | 3541551 | 17338 | 0.4872 |
| i420_strat | 25 | 95595682 | copy799_vs_798 | qn798 | 27244649 | qn_copy799_orig | 27244649 | 0 | 0.0000 |
| i420_strat | 25 | 95595682 | merged_vs_798 | qn798 | 27244649 | qn_merged | 27244649 | 0 | 0.0000 |
| yuva_strat | 32 | 52126010 | copy799_vs_798 | qn798 | 3951939 | qn_copy799_orig | 3951939 | 0 | 0.0000 |
| yuva_strat | 32 | 52126010 | merged_vs_798 | qn798 | 3951939 | qn_merged | 3951939 | 0 | 0.0000 |
| yuva_strat | 32 | 52126010 | gap8_vs_nogap | qn_nogap | 4040137 | qn_base | 3951939 | 88198 | 2.1830 |

## Gap8 lower-bound pruning counters (counting-only build, encode)

| set | blocks | checks | skips | skip% | left skip% | up skip% | gap8 emits | invalid |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| bear_yuva | 42630 | 85260 | 18886 | 22.15 | 12.36 | 31.94 | 22005 | False |
| new4_yuva | 107693 | 215294 | 192349 | 89.34 | 88.44 | 90.25 | 5621 | False |
| yuva_full119 | 4213029 | 8424773 | 6366363 | 75.57 | 73.94 | 77.20 | 454439 | False |
