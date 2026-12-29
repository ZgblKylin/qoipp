# qoi-next 第 9–14 轮不必要性能回退：CRC 查表与 gap8 消融同 run 配对实测

- 生成时间（UTC）：2026-12-28T19:04:04Z
- 数据源：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/ablation/raw_samples.csv`（同一次 run，单 driver 调用）；主报告：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/ablation.md`；备注：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/ablation-notes.md`
- 运行配置：ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229；cpu_pinned=6；hw_available=1；hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz
- 负载快照：运行前 loadavg=0.41 0.23 0.47 1/714 400869；运行后 loadavg=0.89 0.45 0.53 1/711 401064

## 口径

- **同 run 配对**：A/B 为同一 `round` 内 A 的 mbps 除以 B 的 mbps；7 个 round 的逐轮比值取中位数（ratio_median）。**A/B > 1 表示 A 更快**，< 1 表示 B 更快。
- **95% CI**：对 7 个配对比值做 2000 次有放回重采样（固定 seed 20261229），对重采样中位数取 2.5%/97.5% percentile（线性插值，与 template/analyze.py 相同口径）。CI 只反映本次 run 内按 round 的抽样波动，不含跨 run 方差。
- **更快轮数**：A_faster_rounds / B_faster_rounds 为同一 round 内 A/B 的 MB/s 严格大于对端的轮数，相等计 ties。
- **median MB/s**：A、B 在共同 7 轮样本中的 median MB/s（`summary.csv` 同源）。
- **bpp**：`stream_sizes.csv` 按插件×布局汇总的 stream_bytes×8/像素总数；**instr/B、cycles/B** 取 `summary.csv` 中 `hw_ok=1` 样本中位（本次 run hw_ok=448/448，PERF_TYPE_HARDWARE instructions+cycles，exclude_kernel=1、exclude_hv=1，无 time scaling，仅近似参考）。
- **验证**：`verify.csv` 共 232 行，全部 status=ok、encode_ok=decode_ok=roundtrip_ok=1；`raw_samples.csv` 共 448 行，全部 hw_ok=1、cpu=6，64 个 job × 7 round；固定 29 项（7/7/8/7）。
- **码流等价性**：r10_crc_table/r14_crc_table 与对应原版码流逐字节相同；r12_nogap 仅 YUVA420P 码流不同（其余三布局逐字节相同），详见 ignored `groups/ablation/streams_check.txt`。

## 结论摘要（由脚本按本次实测自动生成）

- **R10 恢复查表 CRC（r10_crc_table / r10_c99ref10）**：8 个布局×操作单元格中 8 个显著提速（95% CI 下界 > 1.000），0 个显著变慢；配对中位倍率范围 1.057×（YUVA420P encode）至 1.281×（RGB24 decode），8 项几何平均 1.140×。按 1−1/ratio 估计，bitwise CRC 占 R10 原版运行时间约 5.4%–21.9%（中位 10.0%）。码流逐字节不变。
- **R10 相对 R9 的回退有多少可由 CRC 查表丢失解释**：r10_c99ref10/r09_c99ref 在 8 个单元格中有 5 个 ratio_median < 1（R10 原版更慢：RGB24 encode、RGB24 decode、RGBA32 decode、I420 encode、I420 decode）；同一 run 中恢复查表 CRC 后，这些单元格的缺口闭合比例（(fixed-base)/(1-base)，按配对中位倍率）中位 144.7%、范围 103.5%–197.6%；修复后仍 < 1 的单元格 0 个（其中 95% CI 上界 < 1.000 的显著偏慢 0 个），修复后全部 8 个单元格的 ratio_median 均 >= 1.000。修复后 R10 相对 R9 的倍率见下表。
- **R14 恢复查表 CRC（r14_crc_table / r14_c99ref14）**：8 个单元格中 8 个显著提速，0 个显著变慢；配对中位倍率范围 1.077×（YUVA420P encode）至 1.262×（RGB24 decode），几何平均 1.154×。按 1−1/ratio 估计，bitwise CRC 占 R14 当前运行时间约 7.2%–20.8%（中位 13.0%）；这是最终参考（R14）保留 bitwise CRC 相对于查表 CRC 的剩余开销。码流逐字节不变。
- **gap8 编码的压缩/速度性价比（r12_nogap / r12_c99ref12，仅 YUVA420P 码流不同）**：关闭 gap8 后 YUVA420P 编码吞吐为原版的 1.258×（95% CI [1.149, 1.318]；7/7 轮更快），即启用 gap8 的编码单位数据时间约为 nogap 的 1.258×（+25.8%）；YUVA420P 解码吞吐比 0.925×（95% CI [0.905, 0.988]；1/7 轮 nogap 更快），即 gap8 码流的解码吞吐约为 nogap 的 1.081×。压缩侧：gap8 使 YUVA420P 码流从 nogap 的 385,226 B 降到 367,118 B（节省 18,108 B = nogap 的 4.70%；bpp 0.6431→0.6129，−0.0302）。折合每节省 1% 码流字节，gap8 编码时间约增加 5.48%。
- **控制项**：RGB24/RGBA32/I420 在 r12_nogap 与 r12_c99ref12 间码流逐字节相同（I420 本身不启用 gap8），其倍率可作为噪声/代码布局对照；数值见下表。

## 1. R10 恢复查表 CRC（r10_crc_table / r10_c99ref10）

A = r10_crc_table，B = r10_c99ref10；两者仅 `qn_crc32` 实现不同，码流逐字节相同。

| 布局 | 操作 | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮 | B 更快轮 | 平局 | A instr/B | B instr/B | A cycles/B | B cycles/B |
|---|---|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 126.55 | 103.17 | 1.214× | [1.167, 1.267] | 7/7 | 0/7 | 0 | 81.49 | 94.44 | 33.24 | 40.42 |
| RGB24 | decode | 177.10 | 135.51 | 1.281× | [1.235, 1.322] | 7/7 | 0/7 | 0 | 70.44 | 84.54 | 23.43 | 30.72 |
| RGBA32 | encode | 335.64 | 307.99 | 1.094× | [1.044, 1.114] | 7/7 | 0/7 | 0 | 22.06 | 24.49 | 12.30 | 13.40 |
| RGBA32 | decode | 638.29 | 535.08 | 1.173× | [1.162, 1.270] | 7/7 | 0/7 | 0 | 17.43 | 19.89 | 6.41 | 7.88 |
| I420 | encode | 69.36 | 62.55 | 1.097× | [1.069, 1.114] | 7/7 | 0/7 | 0 | 146.24 | 160.39 | 60.73 | 65.61 |
| I420 | decode | 72.88 | 64.01 | 1.124× | [1.105, 1.161] | 7/7 | 0/7 | 0 | 110.22 | 124.30 | 57.12 | 63.69 |
| YUVA420P | encode | 349.95 | 332.85 | 1.057× | [1.044, 1.153] | 6/7 | 1/7 | 0 | 32.94 | 34.90 | 11.83 | 12.45 |
| YUVA420P | decode | 576.29 | 524.70 | 1.098× | [1.096, 1.139] | 7/7 | 0/7 | 0 | 15.86 | 17.88 | 7.27 | 7.80 |

## 2. 修复 CRC 后的 R10 与 R9 对比

该节同时列出辅助配对 r10_c99ref10/r09_c99ref（修复前）与 r10_crc_table/r09_c99ref（修复后）；R9 与 R10 容器/格式/配置不同，仅回答“修复 CRC 后 R10 是否还比 R9 慢”，纯 CRC 归因以第 1 节为准。

| 布局 | 操作 | R9 r09_c99ref median MB/s | R10 原版 r10_c99ref10 median MB/s | R10 原版/R9 倍率 | 95% CI | R10 修复 r10_crc_table median MB/s | R10 修复/R9 倍率 | 95% CI | 修复/原版 倍率 | 修复轮中 R10 更快 | 原版回退的 CRC 查表解释比例 |
|---|---|---:|---:|---:|---|---:|---:|---|---:|---:|---:|
| RGB24 | encode | 126.97 | 103.17 | 0.807× | [0.787, 0.838] | 126.55 | 1.007× | [0.893, 1.060] | 1.214× | 4/7 | 103.5% |
| RGB24 | decode | 156.56 | 135.51 | 0.866× | [0.852, 0.950] | 177.10 | 1.131× | [1.060, 1.247] | 1.281× | 6/7 | 197.6% |
| RGBA32 | encode | 285.57 | 307.99 | 1.080× | [1.060, 1.093] | 335.64 | 1.181× | [1.141, 1.188] | 1.094× | 7/7 | —（原版不慢） |
| RGBA32 | decode | 613.69 | 535.08 | 0.857× | [0.842, 0.934] | 638.29 | 1.064× | [1.007, 1.085] | 1.173× | 7/7 | 144.7% |
| I420 | encode | 66.67 | 62.55 | 0.959× | [0.908, 0.978] | 69.36 | 1.026× | [1.026, 1.083] | 1.097× | 6/7 | 164.2% |
| I420 | decode | 70.23 | 64.01 | 0.912× | [0.883, 0.943] | 72.88 | 1.024× | [0.987, 1.070] | 1.124× | 5/7 | 127.4% |
| YUVA420P | encode | 296.89 | 332.85 | 1.125× | [1.076, 1.130] | 349.95 | 1.195× | [1.176, 1.253] | 1.057× | 7/7 | —（原版不慢） |
| YUVA420P | decode | 471.91 | 524.70 | 1.104× | [1.083, 1.131] | 576.29 | 1.234× | [1.209, 1.254] | 1.098× | 7/7 | —（原版不慢） |

说明：解释比例 = (fixed/base 缺口闭合)，以配对中位倍率代入 `(fixed_ratio - base_ratio)/(1 - base_ratio)`；>100% 表示修复后相对 R9 已由慢转快。仅按本次同 run 结对结果描述，不是严格的方差分解。

## 3. R14 恢复查表 CRC（r14_crc_table / r14_c99ref14）

A = r14_crc_table，B = r14_c99ref14；两者仅 `qn_crc32` 实现不同，码流逐字节相同。按 1−1/ratio 估计，R14 当前 bitwise CRC 占运行时间约 7.2%–20.8%（各单元格中位约 13.0%）。

| 布局 | 操作 | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮 | B 更快轮 | 平局 | A instr/B | B instr/B | A cycles/B | B cycles/B |
|---|---|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 115.38 | 98.89 | 1.181× | [1.134, 1.216] | 7/7 | 0/7 | 0 | 74.21 | 88.31 | 35.24 | 41.76 |
| RGB24 | decode | 203.03 | 159.00 | 1.262× | [1.217, 1.335] | 7/7 | 0/7 | 0 | 52.82 | 66.93 | 20.61 | 26.38 |
| RGBA32 | encode | 340.00 | 311.89 | 1.107× | [1.069, 1.122] | 7/7 | 0/7 | 0 | 22.46 | 24.44 | 12.27 | 13.37 |
| RGBA32 | decode | 681.42 | 619.91 | 1.130× | [1.051, 1.156] | 6/7 | 1/7 | 0 | 15.30 | 17.28 | 5.90 | 6.76 |
| I420 | encode | 67.40 | 60.18 | 1.133× | [1.063, 1.167] | 7/7 | 0/7 | 0 | 140.51 | 154.46 | 61.96 | 69.35 |
| I420 | decode | 117.24 | 99.19 | 1.167× | [1.122, 1.207] | 7/7 | 0/7 | 0 | 52.98 | 67.06 | 35.70 | 41.84 |
| YUVA420P | encode | 298.24 | 274.06 | 1.077× | [1.033, 1.141] | 7/7 | 0/7 | 0 | 35.39 | 37.25 | 13.86 | 15.16 |
| YUVA420P | decode | 977.87 | 832.95 | 1.187× | [1.138, 1.262] | 7/7 | 0/7 | 0 | 7.45 | 9.38 | 4.21 | 4.97 |

## 4. R12 关闭 gap8 编码（r12_nogap / r12_c99ref12）

A = r12_nogap，B = r12_c99ref12；仅 YUVA420P 编码码流不同，其余三布局及解码器源码不变。

| 布局 | 操作 | A median MB/s | B median MB/s | A/B ratio_median | 95% CI | A 更快轮 | B 更快轮 | 平局 | A instr/B | B instr/B | A cycles/B | B cycles/B |
|---|---|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 99.17 | 99.14 | 0.996× | [0.968, 0.998] | 1/7 | 6/7 | 0 | 88.16 | 88.16 | 42.03 | 41.32 |
| RGB24 | decode | 140.87 | 139.63 | 0.998× | [0.982, 1.039] | 3/7 | 4/7 | 0 | 84.11 | 84.11 | 29.03 | 29.81 |
| RGBA32 | encode | 314.34 | 316.65 | 0.981× | [0.957, 1.035] | 3/7 | 4/7 | 0 | 23.19 | 23.19 | 13.01 | 13.12 |
| RGBA32 | decode | 579.71 | 586.35 | 0.991× | [0.949, 1.032] | 3/7 | 4/7 | 0 | 19.17 | 19.17 | 7.09 | 7.04 |
| I420 | encode | 60.55 | 61.46 | 0.978× | [0.960, 1.066] | 3/7 | 4/7 | 0 | 154.67 | 154.19 | 67.53 | 68.10 |
| I420 | decode | 73.31 | 73.53 | 0.990× | [0.971, 1.022] | 2/7 | 5/7 | 0 | 124.61 | 124.61 | 56.36 | 56.71 |
| YUVA420P | encode | 341.94 | 273.42 | 1.258× | [1.149, 1.318] | 7/7 | 0/7 | 0 | 34.29 | 37.13 | 12.14 | 15.16 |
| YUVA420P | decode | 569.73 | 615.84 | 0.925× | [0.905, 0.988] | 1/7 | 6/7 | 0 | 17.93 | 15.79 | 7.31 | 6.66 |

## 5. 码流字节 / bpp 差（stream_sizes.csv）

| 配对 | 布局 | items | A 字节 | B 字节 | Δ字节 (A−B) | Δ% (A−B)/B | A bpp | B bpp | Δbpp |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| r10_crc_table / r10_c99ref10 | RGB24 | 7 | 5,636,732 | 5,636,732 | +0 | +0.000% | 5.3733 | 5.3733 | +0.0000 |
| r10_crc_table / r10_c99ref10 | RGBA32 | 7 | 402,285 | 402,285 | +0 | +0.000% | 1.2456 | 1.2456 | +0.0000 |
| r10_crc_table / r10_c99ref10 | I420 | 8 | 3,803,167 | 3,803,167 | +0 | +0.000% | 2.6827 | 2.6827 | +0.0000 |
| r10_crc_table / r10_c99ref10 | YUVA420P | 7 | 385,226 | 385,226 | +0 | +0.000% | 0.6431 | 0.6431 | +0.0000 |
| r14_crc_table / r14_c99ref14 | RGB24 | 7 | 5,636,732 | 5,636,732 | +0 | +0.000% | 5.3733 | 5.3733 | +0.0000 |
| r14_crc_table / r14_c99ref14 | RGBA32 | 7 | 325,177 | 325,177 | +0 | +0.000% | 1.0068 | 1.0068 | +0.0000 |
| r14_crc_table / r14_c99ref14 | I420 | 8 | 3,803,167 | 3,803,167 | +0 | +0.000% | 2.6827 | 2.6827 | +0.0000 |
| r14_crc_table / r14_c99ref14 | YUVA420P | 7 | 367,118 | 367,118 | +0 | +0.000% | 0.6129 | 0.6129 | +0.0000 |
| r12_nogap / r12_c99ref12 | RGB24 | 7 | 5,636,732 | 5,636,732 | +0 | +0.000% | 5.3733 | 5.3733 | +0.0000 |
| r12_nogap / r12_c99ref12 | RGBA32 | 7 | 329,255 | 329,255 | +0 | +0.000% | 1.0194 | 1.0194 | +0.0000 |
| r12_nogap / r12_c99ref12 | I420 | 8 | 3,803,167 | 3,803,167 | +0 | +0.000% | 2.6827 | 2.6827 | +0.0000 |
| r12_nogap / r12_c99ref12 | YUVA420P | 7 | 385,226 | 367,118 | +18,108 | +4.932% | 0.6431 | 0.6129 | +0.0302 |

r12_nogap 仅 YUVA420P 码流变化，逐项：

| item | 宽×高 | r12 bytes | nogap bytes | Δ | Δ% |
|---|---|---:|---:|---:|---:|
| r10a00 | 608×920 | 246,637 | 259,458 | +12,821 | +5.198% |
| r10a29 | 120×120 | 11,476 | 11,796 | +320 | +2.788% |
| r10u00 | 1080×1080 | 39,391 | 42,473 | +3,082 | +7.824% |
| r10u05 | 2480×1200 | 56,047 | 56,534 | +487 | +0.869% |
| r9a04 | 30×30 | 736 | 834 | +98 | +13.315% |
| r9a13 | 256×256 | 8,439 | 9,263 | +824 | +9.764% |
| real_icon_answer | 96×96 | 4,392 | 4,868 | +476 | +10.838% |

## 6. 输出文件

- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/ablation/pairwise.csv`
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/ablation-deltas.md`
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/ablation.md`（template/analyze.py 生成，含相对 upstream 完整表与备注）
- `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/reports/ablation-notes.md`
- ignored 消融证据：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-bench-rounds/groups/ablation/streams_check.txt`、`streams_check.csv`、`diffs/`、`sha256.txt`、`smoke/`

## 7. 限制

- 7 个 round 的 bootstrap CI 只反映本次 run 内按 round 重采样波动，不包含跨 run 方差；小差异不宜过度解读。
- R10 vs R9 的两个插件容器/语法/flags 不同（R9 legacy 容器、I420 flags=7；R10 QNC2、I420 flags=0），该对比是整插件口径，不是纯 CRC 单变量对照；纯 CRC 归因以第 1、3 节为准。
- r12_nogap 的 YUVA420P 解码输入码流与 r12 不同，decode 倍率反映的是解码不同码流的成本，不是解码器实现变化；RGB24/RGBA32/I420 为同码流对照（I420 不启用 gap8）。
- bpp 含头部与 CRC 尾，按布局全部 item 汇总；仅公开整图 API，encode/decode 输出 malloc/free 计入计时；单线程、C99 标量、无 ISA 开关。
- 全部数字来自本次同 run 实测；未引用任何历史报告性能数字。
