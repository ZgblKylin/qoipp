## 留出集 W8/GW8 实测（130 流，全部实际码流字节）

| 口径 | 方案 | 流数 | 上游字节 | 候选字节 | 总字节 Δ | 严格更小 | 相等 | 严格更大 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 全部 130 流 | W8 | 130 | 604493681 | 648445322 | +7.27% | 51 | 0 | 79 |
| 全部 130 流 | GW8 | 130 | 604493681 | 581446668 | -3.81% | 74 | 0 | 56 |
| 去重 114 流（排除 16 条 NV12） | W8 | 114 | 559200609 | 605448418 | +8.27% | 42 | 0 | 72 |
| 去重 114 流（排除 16 条 NV12） | GW8 | 114 | 559200609 | 538449764 | -3.71% | 65 | 0 | 49 |

## 按类别 × 布局

| 类别 | 布局 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |
|---|---|---:|---:|---:|---:|---:|---:|
| game | i420 | 16 | 45293072 | 9 | -5.07% | 9 | -5.07% |
| game | nv12 | 16 | 45293072 | 9 | -5.07% | 9 | -5.07% |
| game | rgb24 | 16 | 98481650 | 9 | +0.33% | 12 | -1.44% |
| photo | i420 | 24 | 106926985 | 15 | -1.11% | 15 | -1.11% |
| photo | rgb24 | 24 | 233411840 | 5 | +8.48% | 22 | -14.43% |
| screen | i420 | 16 | 26568310 | 3 | +17.66% | 3 | +17.66% |
| screen | rgb24 | 16 | 46167344 | 1 | +53.15% | 3 | +28.69% |
| window | i420 | 1 | 779644 | 0 | +1.62% | 0 | +1.62% |
| window | rgb24 | 1 | 1571764 | 0 | +23.56% | 1 | -8.12% |

## 按类别合并（含所有布局）

| 类别 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |
|---|---:|---:|---:|---:|---:|---:|
| photo | 48 | 340338825 | 20 | +5.47% | 37 | -10.24% |
| game | 48 | 189067794 | 27 | -2.25% | 30 | -3.18% |
| window | 2 | 2351408 | 0 | +16.28% | 1 | -4.89% |
| screen | 32 | 72735654 | 4 | +40.19% | 6 | +24.66% |

## 分组明细（匿名 group）

| 类别 | 分组 | 流数 | 上游字节 | W8 严格胜 | W8 Δ | GW8 严格胜 | GW8 Δ |
|---|---|---:|---:|---:|---:|---:|---:|
| game | game0 | 12 | 37607630 | 5 | -1.89% | 6 | -2.17% |
| game | game1 | 12 | 35875538 | 4 | +9.10% | 6 | +2.63% |
| game | game2 | 12 | 36304046 | 6 | +4.21% | 6 | +0.50% |
| game | game3 | 12 | 79280580 | 12 | -10.53% | 12 | -7.97% |
| photo | photo_g2010 | 4 | 40367136 | 2 | +6.21% | 4 | -10.05% |
| photo | photo_g2011 | 2 | 18991469 | 1 | +4.82% | 2 | -7.21% |
| photo | photo_g2013 | 4 | 42696973 | 2 | +7.00% | 4 | -14.00% |
| photo | photo_g2014a | 2 | 1756648 | 1 | +8.70% | 2 | -8.61% |
| photo | photo_g2014b | 2 | 1809583 | 1 | -0.10% | 1 | -8.10% |
| photo | photo_g2016 | 4 | 31617307 | 2 | -2.16% | 3 | -11.68% |
| photo | photo_gamp | 2 | 23762342 | 1 | +4.61% | 2 | -12.70% |
| photo | photo_gcats | 2 | 7325576 | 0 | +4.78% | 1 | -5.97% |
| photo | photo_gclass | 2 | 20639460 | 0 | +4.77% | 1 | -11.34% |
| photo | photo_gtonghai | 2 | 3092838 | 2 | -7.33% | 2 | -9.32% |
| photo | photo_gxilongtan | 2 | 3994505 | 1 | +3.25% | 2 | -11.12% |
| photo | photo_newA | 4 | 48850896 | 2 | +1.68% | 3 | -11.28% |
| photo | photo_newB | 4 | 20734206 | 1 | +17.08% | 3 | -15.48% |
| photo | photo_newC | 2 | 6408139 | 0 | +31.80% | 0 | +39.23% |
| photo | photo_newD | 2 | 23379847 | 1 | +8.48% | 2 | -12.27% |
| photo | photo_newE | 2 | 21944665 | 1 | +6.41% | 2 | -10.95% |
| photo | photo_newF | 2 | 20630616 | 2 | -1.40% | 2 | -9.32% |
| photo | photo_root | 4 | 2336619 | 0 | +38.08% | 1 | +19.75% |
| screen | screen_desktop4k | 16 | 50797168 | 0 | +51.92% | 1 | +32.31% |
| screen | screen_snip | 16 | 21938486 | 4 | +13.02% | 5 | +6.95% |
| window | window_cua_r7 | 2 | 2351408 | 0 | +16.28% | 1 | -4.89% |

## 对账检查

- actual_rows = 130
- index_rows = 130
- est_rows = 130
- w8_actual_equals_est = 130
- gw8_actual_equals_est = 130
- w8_cmp_equals_est = 130
- gw8_cmp_equals_est = 130
- w8_roundtrip_exact = 130
- gw8_roundtrip_exact = 130
- w8_stats_match = 130
- gw8_stats_match = 130
- distinct_items = 57
- category_streams = {'photo': 48, 'game': 48, 'window': 2, 'screen': 32}
- bit_accounting_failures = 0
- bit_accounting_streams_checked = 260
- est_csv_matches_actual_est_columns = 130
- upstream_csv_matches_actual_upstream = 130
- upstream_codec_matches_layout = 130
- index_geometry_matches = 130
- raw_size_matches_index = 130
- raw_sha256_verified = 130
- est_summary_blocks_compared = 92
- est_summary_diffs = []
- est_summary_all_match = True
- stream_files_hashed = 260
- stream_files_missing = 0
- stream_files_size_mismatch = 0
- yuv_gw8_w8_same_sha256 = 73
- yuv_streams = 73
