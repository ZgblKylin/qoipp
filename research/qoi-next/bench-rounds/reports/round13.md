# qoi-next 第 13 轮（copy799）benchmark 实测报告

- 生成时间（UTC）：2026-12-28T18:38:29Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds13-14`
- 轮次：13

## 结论摘要

- **RGB24**：r12_baseline encode 0.217×（95% CI 0.194–0.253，0/5 轮更快）；r13_copy799 encode 0.207×（95% CI 0.196–0.233，0/5 轮更快）；r13_geom13 encode 0.215×（95% CI 0.195–0.243，0/5 轮更快）；r14_c99ref14 encode 0.202×（95% CI 0.190–0.226，0/5 轮更快）；r12_baseline decode 0.200×（95% CI 0.184–0.236，0/5 轮更快）；r13_copy799 decode 0.219×（95% CI 0.182–0.240，0/5 轮更快）；r13_geom13 decode 0.196×（95% CI 0.184–0.217，0/5 轮更快）；r14_c99ref14 decode 0.230×（95% CI 0.212–0.267，0/5 轮更快）。
- **RGBA32**：r12_baseline encode 0.320×（95% CI 0.283–0.357，0/5 轮更快）；r13_copy799 encode 0.326×（95% CI 0.262–0.370，0/5 轮更快）；r13_geom13 encode 0.338×（95% CI 0.278–0.353，0/5 轮更快）；r14_c99ref14 encode 0.330×（95% CI 0.281–0.358，0/5 轮更快）；r12_baseline decode 0.261×（95% CI 0.215–0.312，0/5 轮更快）；r13_copy799 decode 0.291×（95% CI 0.233–0.306，0/5 轮更快）；r13_geom13 decode 0.262×（95% CI 0.229–0.304，0/5 轮更快）；r14_c99ref14 decode 0.273×（95% CI 0.234–0.300，0/5 轮更快）。
- **I420**：r12_baseline encode 0.139×（95% CI 0.114–0.157，0/5 轮更快）；r13_copy799 encode 0.134×（95% CI 0.121–0.147，0/5 轮更快）；r13_geom13 encode 0.137×（95% CI 0.118–0.154，0/5 轮更快）；r14_c99ref14 encode 0.130×（95% CI 0.109–0.148，0/5 轮更快）；r12_baseline decode 0.139×（95% CI 0.129–0.166，0/5 轮更快）；r13_copy799 decode 0.122×（95% CI 0.098–0.149，0/5 轮更快）；r13_geom13 decode 0.140×（95% CI 0.120–0.155，0/5 轮更快）；r14_c99ref14 decode 0.194×（95% CI 0.169–0.227，0/5 轮更快）。
- **YUVA420P**：r12_baseline encode 0.298×（95% CI 0.222–0.398，0/5 轮更快）；r13_copy799 encode 0.340×（95% CI 0.266–0.543，0/5 轮更快）；r13_geom13 encode 0.312×（95% CI 0.245–0.526，0/5 轮更快）；r14_c99ref14 encode 0.314×（95% CI 0.264–0.549，0/5 轮更快）；r12_baseline decode 0.689×（95% CI 0.445–0.742，0/5 轮更快）；r13_copy799 decode 0.683×（95% CI 0.592–0.770，0/5 轮更快）；r13_geom13 decode 0.741×（95% CI 0.418–0.816，0/5 轮更快）；r14_c99ref14 decode 0.938×（95% CI 0.829–1.006，2/5 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:33:22Z。
- 运行前快照：time_utc=2026-12-28T18:32:38Z，loadavg=2.10 0.99 0.65 2/745 394844（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:34:06Z，loadavg=2.29 1.32 0.80 3/746 395306（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r12_baseline | c99ref12 | 0xFF | r12_baseline: c99ref12/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| r13_copy799 | copy799 | 0xFF | r13_copy799: copy799/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| r13_geom13 | geom13 | 0xFF | r13_geom13 (optional): geom13/proto/qoi_next.h eight-layout prototype (non-formal), C99 scalar gcc -O2 -std=c99, no ISA flags; ABI exposes old four layouts RGB24/RGBA32/I420/YUVA420P only; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| r14_c99ref14 | c99ref14 | 0xFF | r14_c99ref14: c99ref14/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |

## 验证结果

- `verify.csv`：145 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：145 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
- driver 在计时前校验每个 raw 文件存在、大小匹配与 SHA-256。任何校验失败 driver 以非 0 退出；analyze 也会拒绝 verify.csv 中存在失败行的结果。

| 布局 | items | raw bytes |
|---|---:|---:|
| RGB24 | 7 | 25176552 |
| RGBA32 | 7 | 10335248 |
| I420 | 8 | 17011956 |
| YUVA420P | 7 | 11979530 |
| **合计** | **29** | **64503286** |

## 结果主表

每个布局/操作列出全部插件。bpp 为该插件×布局的码流总字节×8 / 总像素数（bits per pixel）；相对 upstream 为同一 run 内按 round 配对的 MB/s 比值中位数，95% CI 为按 round 的 percentile bootstrap。

### RGB24 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 374.49 | 基线 | — | — | 16.76 | 10.65 | 6.140 | 8.08 |
| r12_baseline | 89.03 | 0.217× | [0.194, 0.253] | 0/5 | 88.16 | 46.41 | 5.373 | 6.53 |
| r13_copy799 | 82.74 | 0.207× | [0.196, 0.233] | 0/5 | 88.31 | 48.44 | 5.373 | 5.47 |
| r13_geom13 | 83.72 | 0.215× | [0.195, 0.243] | 0/5 | 88.16 | 48.99 | 5.373 | 5.72 |
| r14_c99ref14 | 80.64 | 0.202× | [0.190, 0.226] | 0/5 | 88.31 | 49.06 | 5.373 | 7.90 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 571.51 | 基线 | — | — | 10.70 | 7.18 | 6.140 | 11.39 |
| r12_baseline | 114.40 | 0.200× | [0.184, 0.236] | 0/5 | 84.11 | 36.10 | 5.373 | 10.17 |
| r13_copy799 | 123.57 | 0.219× | [0.182, 0.240] | 0/5 | 83.88 | 33.19 | 5.373 | 4.27 |
| r13_geom13 | 116.17 | 0.196× | [0.184, 0.217] | 0/5 | 83.88 | 34.78 | 5.373 | 11.44 |
| r14_c99ref14 | 135.27 | 0.230× | [0.212, 0.267] | 0/5 | 66.93 | 29.98 | 5.373 | 3.73 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 829.56 | 基线 | — | — | 8.19 | 4.74 | 1.596 | 12.14 |
| r12_baseline | 287.83 | 0.320× | [0.283, 0.357] | 0/5 | 23.19 | 14.07 | 1.019 | 7.25 |
| r13_copy799 | 284.81 | 0.326× | [0.262, 0.370] | 0/5 | 24.44 | 14.24 | 1.007 | 4.07 |
| r13_geom13 | 276.50 | 0.338× | [0.278, 0.353] | 0/5 | 23.19 | 14.45 | 1.019 | 3.88 |
| r14_c99ref14 | 285.28 | 0.330× | [0.281, 0.358] | 0/5 | 24.44 | 14.16 | 1.007 | 5.52 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1778.52 | 基线 | — | — | 4.33 | 2.30 | 1.596 | 6.56 |
| r12_baseline | 464.91 | 0.261× | [0.215, 0.312] | 0/5 | 19.17 | 8.74 | 1.019 | 16.18 |
| r13_copy799 | 480.76 | 0.291× | [0.233, 0.306] | 0/5 | 19.05 | 8.14 | 1.007 | 8.50 |
| r13_geom13 | 466.72 | 0.262× | [0.229, 0.304] | 0/5 | 19.14 | 8.60 | 1.019 | 12.33 |
| r14_c99ref14 | 446.70 | 0.273× | [0.234, 0.300] | 0/5 | 17.28 | 8.57 | 1.007 | 9.25 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 363.66 | 基线 | — | — | 19.72 | 11.04 | 3.299 | 9.79 |
| r12_baseline | 54.70 | 0.139× | [0.114, 0.157] | 0/5 | 154.35 | 74.53 | 2.683 | 15.45 |
| r13_copy799 | 49.22 | 0.134× | [0.121, 0.147] | 0/5 | 154.42 | 80.61 | 2.683 | 5.42 |
| r13_geom13 | 52.58 | 0.137× | [0.118, 0.154] | 0/5 | 154.46 | 77.79 | 2.683 | 12.75 |
| r14_c99ref14 | 44.82 | 0.130× | [0.109, 0.148] | 0/5 | 154.46 | 82.79 | 2.683 | 9.73 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 420.97 | 基线 | — | — | 15.75 | 9.13 | 3.299 | 11.27 |
| r12_baseline | 68.34 | 0.139× | [0.129, 0.166] | 0/5 | 124.62 | 60.84 | 2.683 | 12.43 |
| r13_copy799 | 60.60 | 0.122× | [0.098, 0.149] | 0/5 | 124.39 | 68.39 | 2.683 | 16.19 |
| r13_geom13 | 59.34 | 0.140× | [0.120, 0.155] | 0/5 | 124.39 | 66.22 | 2.683 | 3.85 |
| r14_c99ref14 | 86.69 | 0.194× | [0.169, 0.227] | 0/5 | 67.06 | 46.12 | 2.683 | 7.99 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 712.78 | 基线 | — | — | 12.26 | 5.57 | 0.695 | 20.31 |
| r12_baseline | 211.30 | 0.298× | [0.222, 0.398] | 0/5 | 37.23 | 18.88 | 0.613 | 16.15 |
| r13_copy799 | 236.12 | 0.340× | [0.266, 0.543] | 0/5 | 37.24 | 17.48 | 0.613 | 6.80 |
| r13_geom13 | 228.43 | 0.312× | [0.245, 0.526] | 0/5 | 37.25 | 17.71 | 0.613 | 10.84 |
| r14_c99ref14 | 239.38 | 0.314× | [0.264, 0.549] | 0/5 | 37.25 | 17.06 | 0.613 | 15.85 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 777.14 | 基线 | — | — | 8.12 | 5.07 | 0.695 | 6.42 |
| r12_baseline | 510.85 | 0.689× | [0.445, 0.742] | 0/5 | 15.79 | 7.77 | 0.613 | 18.96 |
| r13_copy799 | 533.99 | 0.683× | [0.592, 0.770] | 0/5 | 15.76 | 7.80 | 0.613 | 6.75 |
| r13_geom13 | 547.70 | 0.741× | [0.418, 0.816] | 0/5 | 15.76 | 7.59 | 0.613 | 25.14 |
| r14_c99ref14 | 741.89 | 0.938× | [0.829, 1.006] | 2/5 | 9.38 | 5.50 | 0.613 | 5.94 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r12_baseline | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r13_copy799 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r13_geom13 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r14_c99ref14 | 7 | 25176552 | 5636732 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r12_baseline | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r13_copy799 | 7 | 10335248 | 325177 | 1.007 |
| RGBA32 | r13_geom13 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r14_c99ref14 | 7 | 10335248 | 325177 | 1.007 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r12_baseline | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r13_copy799 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r13_geom13 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r14_c99ref14 | 8 | 17011956 | 3803167 | 2.683 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r12_baseline | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r13_copy799 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r13_geom13 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r14_c99ref14 | 7 | 11979530 | 367118 | 0.613 |

## 与上游差距

- RGB24 encode：r12_baseline 相对 upstream_qoi 中位倍率 0.217×（95% CI 0.194–0.253；0/5 轮中插件更快，整体更慢）；插件 median 89.03 MB/s，upstream median 374.49 MB/s。
- RGB24 encode：r13_copy799 相对 upstream_qoi 中位倍率 0.207×（95% CI 0.196–0.233；0/5 轮中插件更快，整体更慢）；插件 median 82.74 MB/s，upstream median 374.49 MB/s。
- RGB24 encode：r13_geom13 相对 upstream_qoi 中位倍率 0.215×（95% CI 0.195–0.243；0/5 轮中插件更快，整体更慢）；插件 median 83.72 MB/s，upstream median 374.49 MB/s。
- RGB24 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.202×（95% CI 0.190–0.226；0/5 轮中插件更快，整体更慢）；插件 median 80.64 MB/s，upstream median 374.49 MB/s。
- RGB24 decode：r12_baseline 相对 upstream_qoi 中位倍率 0.200×（95% CI 0.184–0.236；0/5 轮中插件更快，整体更慢）；插件 median 114.40 MB/s，upstream median 571.51 MB/s。
- RGB24 decode：r13_copy799 相对 upstream_qoi 中位倍率 0.219×（95% CI 0.182–0.240；0/5 轮中插件更快，整体更慢）；插件 median 123.57 MB/s，upstream median 571.51 MB/s。
- RGB24 decode：r13_geom13 相对 upstream_qoi 中位倍率 0.196×（95% CI 0.184–0.217；0/5 轮中插件更快，整体更慢）；插件 median 116.17 MB/s，upstream median 571.51 MB/s。
- RGB24 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.230×（95% CI 0.212–0.267；0/5 轮中插件更快，整体更慢）；插件 median 135.27 MB/s，upstream median 571.51 MB/s。
- RGBA32 encode：r12_baseline 相对 upstream_qoi 中位倍率 0.320×（95% CI 0.283–0.357；0/5 轮中插件更快，整体更慢）；插件 median 287.83 MB/s，upstream median 829.56 MB/s。
- RGBA32 encode：r13_copy799 相对 upstream_qoi 中位倍率 0.326×（95% CI 0.262–0.370；0/5 轮中插件更快，整体更慢）；插件 median 284.81 MB/s，upstream median 829.56 MB/s。
- RGBA32 encode：r13_geom13 相对 upstream_qoi 中位倍率 0.338×（95% CI 0.278–0.353；0/5 轮中插件更快，整体更慢）；插件 median 276.50 MB/s，upstream median 829.56 MB/s。
- RGBA32 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.330×（95% CI 0.281–0.358；0/5 轮中插件更快，整体更慢）；插件 median 285.28 MB/s，upstream median 829.56 MB/s。
- RGBA32 decode：r12_baseline 相对 upstream_qoi 中位倍率 0.261×（95% CI 0.215–0.312；0/5 轮中插件更快，整体更慢）；插件 median 464.91 MB/s，upstream median 1778.52 MB/s。
- RGBA32 decode：r13_copy799 相对 upstream_qoi 中位倍率 0.291×（95% CI 0.233–0.306；0/5 轮中插件更快，整体更慢）；插件 median 480.76 MB/s，upstream median 1778.52 MB/s。
- RGBA32 decode：r13_geom13 相对 upstream_qoi 中位倍率 0.262×（95% CI 0.229–0.304；0/5 轮中插件更快，整体更慢）；插件 median 466.72 MB/s，upstream median 1778.52 MB/s。
- RGBA32 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.273×（95% CI 0.234–0.300；0/5 轮中插件更快，整体更慢）；插件 median 446.70 MB/s，upstream median 1778.52 MB/s。
- I420 encode：r12_baseline 相对 upstream_qoy 中位倍率 0.139×（95% CI 0.114–0.157；0/5 轮中插件更快，整体更慢）；插件 median 54.70 MB/s，upstream median 363.66 MB/s。
- I420 encode：r13_copy799 相对 upstream_qoy 中位倍率 0.134×（95% CI 0.121–0.147；0/5 轮中插件更快，整体更慢）；插件 median 49.22 MB/s，upstream median 363.66 MB/s。
- I420 encode：r13_geom13 相对 upstream_qoy 中位倍率 0.137×（95% CI 0.118–0.154；0/5 轮中插件更快，整体更慢）；插件 median 52.58 MB/s，upstream median 363.66 MB/s。
- I420 encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.130×（95% CI 0.109–0.148；0/5 轮中插件更快，整体更慢）；插件 median 44.82 MB/s，upstream median 363.66 MB/s。
- I420 decode：r12_baseline 相对 upstream_qoy 中位倍率 0.139×（95% CI 0.129–0.166；0/5 轮中插件更快，整体更慢）；插件 median 68.34 MB/s，upstream median 420.97 MB/s。
- I420 decode：r13_copy799 相对 upstream_qoy 中位倍率 0.122×（95% CI 0.098–0.149；0/5 轮中插件更快，整体更慢）；插件 median 60.60 MB/s，upstream median 420.97 MB/s。
- I420 decode：r13_geom13 相对 upstream_qoy 中位倍率 0.140×（95% CI 0.120–0.155；0/5 轮中插件更快，整体更慢）；插件 median 59.34 MB/s，upstream median 420.97 MB/s。
- I420 decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.194×（95% CI 0.169–0.227；0/5 轮中插件更快，整体更慢）；插件 median 86.69 MB/s，upstream median 420.97 MB/s。
- YUVA420P encode：r12_baseline 相对 upstream_qoy 中位倍率 0.298×（95% CI 0.222–0.398；0/5 轮中插件更快，整体更慢）；插件 median 211.30 MB/s，upstream median 712.78 MB/s。
- YUVA420P encode：r13_copy799 相对 upstream_qoy 中位倍率 0.340×（95% CI 0.266–0.543；0/5 轮中插件更快，整体更慢）；插件 median 236.12 MB/s，upstream median 712.78 MB/s。
- YUVA420P encode：r13_geom13 相对 upstream_qoy 中位倍率 0.312×（95% CI 0.245–0.526；0/5 轮中插件更快，整体更慢）；插件 median 228.43 MB/s，upstream median 712.78 MB/s。
- YUVA420P encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.314×（95% CI 0.264–0.549；0/5 轮中插件更快，整体更慢）；插件 median 239.38 MB/s，upstream median 712.78 MB/s。
- YUVA420P decode：r12_baseline 相对 upstream_qoy 中位倍率 0.689×（95% CI 0.445–0.742；0/5 轮中插件更快，整体更慢）；插件 median 510.85 MB/s，upstream median 777.14 MB/s。
- YUVA420P decode：r13_copy799 相对 upstream_qoy 中位倍率 0.683×（95% CI 0.592–0.770；0/5 轮中插件更快，整体更慢）；插件 median 533.99 MB/s，upstream median 777.14 MB/s。
- YUVA420P decode：r13_geom13 相对 upstream_qoy 中位倍率 0.741×（95% CI 0.418–0.816；0/5 轮中插件更快，整体更慢）；插件 median 547.70 MB/s，upstream median 777.14 MB/s。
- YUVA420P decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.938×（95% CI 0.829–1.006；2/5 轮中插件更快，整体更慢）；插件 median 741.89 MB/s，upstream median 777.14 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

# 第 13 轮（copy799）实测备注

## 1. 插件归属与配置

正式结果目录 `research/qoi-next/bench-rounds/results/rounds13-14/` 是第 13 轮、第 14 轮与第 12 轮基线的**同一次 run**（同一 driver 进程、随机交错、按 round 配对）。`r13_*` 属于第 13 轮，`r14_*` 属于第 14 轮，`r12_baseline` 是第 12 轮基线对照，`upstream_*` 是模板固定上游基线。

| label | 轮次/角色 | 实现源文件 | 适配器源文件 | 支持布局 | 配置（encode/decode） |
|---|---|---|---|---|---|
| r13_copy799 | 第 13 轮主实现 | `research/qoi-next/copy799/qoi_next.h` | `adapters/round13/r13_copy799.c` | 四布局全支持：RGB24/RGBA32/I420/YUVA420P（mask=0xFF） | colorspace=0；desc.flags：RGB24=0、RGBA32=0、I420=0、YUVA420P=QOI_NEXT_ROW_RUN(1)；decode out_format=QOI_NEXT_KEEP，并校验流头 w/h/format；整图 malloc 输出，`qnb_free`=free |
| r13_geom13 | 第 13 轮可选原型（本次已测，非正式） | `research/qoi-next/geom13/proto/qoi_next.h` | `adapters/round13/r13_geom13.c` | 头文件 8 格式；ABI 仅暴露旧四布局（mask=0xFF） | 同上；新四布局 N/A |
| r12_baseline | 第 12 轮基线对照 | `research/qoi-next/c99ref12/qoi_next.h` | `adapters/round13/r12_baseline_c99ref12.c` | 四布局（mask=0xFF） | 同上 |
| r14_c99ref14 | 第 14 轮（对端轮次，同 run 对照） | `research/qoi-next/c99ref14/qoi_next.h` | `adapters/round14/r14_c99ref14.c` | 头文件 8 格式；ABI 仅旧四布局（mask=0xFF） | 同上 |
| upstream_qoi | 固定上游 | `third_party/qoi.h`（`template/plugins/upstream_qoi.c`） | 模板固定插件 | RGB24/RGBA32（mask=0x33） | public `qoi_encode`/`qoi_decode`，channels=3/4，colorspace=QOI_SRGB(0)，每次调用 malloc |
| upstream_qoy | 固定上游 | `third_party/qoy.h`（`template/plugins/upstream_qoy.c`） | 模板固定插件 | I420/YUVA420P（mask=0xCC） | QOY_FORMAT_YCBCR420A，colorspace=QOY_COLORSPACE_SRGB(0)；planar↔原生 2×2 块布局转换与临时缓冲在计时调用内（布局端到端口径） |

支持布局说明：`r13_copy799` 对固定 29 项数据集的四种布局全部支持，无 N/A。`r13_geom13`/`r14_c99ref14` 头文件中新增的 I422/YUVA422P/I444/YUVA444P 不在 bench ABI（只有 0..3）与固定 29 项数据集中，未测（N/A）。

## 2. 环境、工具链与运行

- 实测日期：2026-12-29 02:32:38–02:34:06 +08:00（UTC 2026-12-28 18:32:38–18:34:06；driver env timestamp_utc=2026-12-28T18:33:22Z）。
- 环境：WSL2，kernel 6.18.58.1-microsoft-standard-WSL2 x86_64，hostname Desktop-ZgblKylin，CPU Intel(R) Core(TM) i9-9900K @ 3.60GHz，nproc=16；计时 pin CPU6（`taskset -c 6` + driver `sched_setaffinity`），`run_bench.sh` 用 `flock -x bench.lock` 串行。
- 工具链：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10；driver 构建时间 Dec 29 2026 02:27:56（`g++ -O2 -std=c++14 -Wall -Wextra driver.cpp -ldl`）；upstream 插件为模板 `build_upstream.sh` 产物（`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra`）。
- 负载快照：运行前 loadavg=2.10 0.99 0.65，运行后=2.29 1.32 0.80（其他 agent 在并行构建/分析；计时锁内只有本 run 在 CPU6 计时，但主机/内存带宽噪声仍在）。
- 校验与参数：`check_manifest.py` 通过（items=29，raw_bytes=64,503,286，7/7/8/7）；ROUNDS=5，TARGET_MS=100，WARMUP_MS=100，SEED=20261229；硬件计数可用（`perf_event_open` PERF_TYPE_HARDWARE instructions+cycles，exclude_kernel=1，exclude_hv=1；hw_ok_samples=200/200）。

编译命令（全部 C99 标量，`-O2 -std=c99`；**未加 `-march=native`，未加 `-mavx2`/`-mssse3` 等任何 ISA 开关**；实现源码无 SIMD intrinsics）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
CFLAGS="-O2 -std=c99 -fPIC -shared -Wall -Wextra"
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref12 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r12_baseline_c99ref12.so \
  research/qoi-next/bench-rounds/adapters/round13/r12_baseline_c99ref12.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/copy799 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_copy799.so \
  research/qoi-next/bench-rounds/adapters/round13/r13_copy799.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/geom13/proto \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_geom13.so \
  research/qoi-next/bench-rounds/adapters/round13/r13_geom13.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref14 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r14_c99ref14.so \
  research/qoi-next/bench-rounds/adapters/round14/r14_c99ref14.c
```

（构建脚本：ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/build_plugins.sh`。）

运行命令：

```bash
ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh \
  research/qoi-next/bench-rounds/results/rounds13-14 \
  upstream_qoi=$PWD/bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoi.so \
  upstream_qoy=$PWD/bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoy.so \
  r12_baseline=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r12_baseline_c99ref12.so \
  r13_copy799=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_copy799.so \
  r13_geom13=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_geom13.so \
  r14_c99ref14=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r14_c99ref14.so
```

## 3. 第 13 轮改动与码流

- `copy799/qoi_next.h` 相对 `c99ref12/qoi_next.h` 的源码 diff 集中在 RGB/RGBA 编码器：`qn_run_put` 增加 copy 参数（RGBA 短 run ≤3 时改发 3×run 位的 COPY_UP 模式 0x1FF），`qn_rgb_put` 的 8 像素组成本统计与 `up` 判断重构（RGBA 且上像素相同才启用短 run copy）；容器辅助函数（layoutflags 表、format 检查）行为不变。**解码器源码（qn_get/qn_rgb_get/qn_yuv_get）与 c99ref12 相同**，wire format 不变。
- 码流实测（29 项汇总）：RGB24 5,636,732 B（bpp 5.3733）、I420 3,803,167 B（2.6827）、YUVA420P 367,118 B（0.6129）与 `r12_baseline` 逐项完全一致；**RGBA32 由 329,255 B 降到 325,177 B（−4,078 B，−1.24%；bpp 1.0194→1.0068），7 项全部变小**。
- `r13_geom13` 四布局码流与 r12 完全一致（RGBA 329,255 B，不含 copy799 E）；`r14_c99ref14` 四布局码流与 r13_copy799 完全一致（含 RGBA 325,177 B）。
- 上游码流对照：upstream_qoi RGB24 6,440,631 B（bpp 6.1396）、RGBA32 515,474 B（1.5960）；upstream_qoy I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。

## 4. 验证结果

- `verify.csv` 共 **145 行，全部通过**（status=ok、encode_ok=1、decode_ok=1、roundtrip_ok=1）；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- 分行数：r13_copy799 29、r13_geom13 29、r12_baseline 29、r14_c99ref14 29、upstream_qoi 14、upstream_qoy 15。
- `raw_samples.csv` 200 行（40 job × 5 round），全部 cpu=6、seed=20261229、target_ms=100、hw_ok=1；`stream_sizes.csv` 145 行。

## 5. 第 13 轮 vs 上游（同 run，按 round 配对 MB/s 比值中位数）

| 布局 | 操作 | upstream median MB/s | r13_copy799 median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 |
|---|---|---:|---:|---:|---|---:|
| RGB24 | encode | 374.49 | 82.74 | 0.207× | 0.196–0.233 | 0/5 |
| RGB24 | decode | 571.51 | 123.57 | 0.219× | 0.182–0.240 | 0/5 |
| RGBA32 | encode | 829.56 | 284.81 | 0.326× | 0.262–0.370 | 0/5 |
| RGBA32 | decode | 1778.52 | 480.76 | 0.291× | 0.233–0.306 | 0/5 |
| I420 | encode | 363.66 | 49.22 | 0.134× | 0.121–0.147 | 0/5 |
| I420 | decode | 420.97 | 60.60 | 0.122× | 0.098–0.149 | 0/5 |
| YUVA420P | encode | 712.78 | 236.12 | 0.340× | 0.266–0.543 | 0/5 |
| YUVA420P | decode | 777.14 | 533.99 | 0.683× | 0.592–0.770 | 0/5 |

可选 `r13_geom13` 的相对 upstream 倍率（enc/dec）：RGB24 0.215/0.196，RGBA32 0.338/0.262，I420 0.137/0.140，YUVA420P 0.312/0.741；与 r12/copy799 同量级。

## 6. 组内对比（同 run，按 round 配对）

| 布局 | 操作 | r12_baseline median | r13_copy799 median | r13_copy799 / r12 配对中位 | r14_c99ref14 median | r14 / r13_copy799 配对中位 |
|---|---|---:|---:|---:|---:|---:|
| RGB24 | encode | 89.03 | 82.74 | 0.960× | 80.64 | 0.978× |
| RGB24 | decode | 114.40 | 123.57 | 1.061× | 135.27 | 1.111× |
| RGBA32 | encode | 287.83 | 284.81 | 0.926× | 285.28 | 1.070× |
| RGBA32 | decode | 464.91 | 480.76 | 1.087× | 446.70 | 1.001× |
| I420 | encode | 54.70 | 49.22 | 0.998× | 44.82 | 0.942× |
| I420 | decode | 68.34 | 60.60 | 0.882× | 86.69 | 1.524× |
| YUVA420P | encode | 211.30 | 236.12 | 1.141× | 239.38 | 0.987× |
| YUVA420P | decode | 510.85 | 533.99 | 1.038× | 741.89 | 1.399× |

- **第 13 轮 vs 第 12 轮（copy799 的编码策略改动）**：唯一确定的码流收益是 RGBA32 −4,078 B（−1.24%）；**编码吞吐未观察到收益**：RGBA32 encode 配对中位 0.926×（5 轮中 0 轮更快，单轮 0.917–1.108；原始中位数 284.81 vs 287.83 MB/s，−1.0%），其余三布局码流逐字节一致、吞吐差在噪声量级（RGB24 enc 0.960×/dec 1.061×；I420 enc 0.998×/dec 0.882×；YUVA420P enc 1.141×/dec 1.038×）。
- **需注明的异常**：copy799 与 c99ref12 的 I420 解码源码相同，但 r13_copy799/r12_baseline 的 I420 decode 配对中位 0.882×（5 轮均 <1，0.705–0.962），复测亦为 0.890×，方向一致而源码无差异；推断为编译后代码布局/对齐或测量系统差异，不能确认是算法回退，也不能忽略。YUVA420P encode 1.141× 未在复测中出现（复测 1.033×），不作为增益结论。
- **与第 14 轮（对端轮次）差异**：`r14_c99ref14` 在同 run 中编码吞吐与 r13 接近，解码明显更快（r14/r13_copy799：I420 decode 1.524×、YUVA420P decode 1.399×、RGB24 decode 1.111×、RGBA32 decode 1.001×）；相对 r12 的配对中位：RGB24 dec 1.135×、RGBA32 dec 1.090×、I420 dec 1.366×、YUVA420P dec 1.352×。该差异与 c99ref14 的 minimal `qn_get`（按需读字节）及 YUV 几何参数化一致，但本报告只陈述同 run 实测差异，不据此做因果归因之外的性能承诺。

## 7. 复测核对（不计入正式汇总，仅用于判断方向性）

- 同配置再跑一次，输出到 ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/repro13-14/`（2026-12-29 02:35:04–02:36:38 +08:00，loadavg 2.65→2.56；verify 145 行全部 ok，200 样本，hw_ok 200/200）。
- 复测的 r13_copy799/r12 配对中位：RGB24 enc 1.074×/dec 0.965×；RGBA32 enc 0.960×/dec 0.952×；I420 enc 0.963×/dec 0.890×；YUVA420P enc 1.033×/dec 0.893×。
- 复测的 r14/r12 配对中位：RGB24 enc 0.986×/dec 1.044×；RGBA32 enc 0.976×/dec 1.187×；I420 enc 0.880×/dec 1.332×；YUVA420P enc 0.977×/dec 1.431×。
- 跨 run 同一 plugin×layout×op 的中位吞吐可漂移（例如 r14 RGBA32 decode 446.70 vs 519.4 MB/s、r13 YUVA420P decode 533.99 vs 449.4、upstream_qoi RGBA32 decode 1778.52 vs 1562.0），**单次 run 小于约 20% 的差异不应过度解读**。两轮复测方向一致的点：r14 的 I420/YUVA420P（以及较弱地 RGB24）解码更快；r13 的 I420 decode 略慢；r13 RGBA32 编码没有更快。

## 8. 限制与异常

- 单线程、纯标量 C99（gcc -O2 -std=c99）；无 SIMD、无 `-march=native`。upstream_qoi/upstream_qoy 为模板固定插件；upstream_qoy 计时内含 planar↔2×2 块布局转换与临时缓冲（模板约定的布局端到端口径），与直接接收平面 raw 的 C99 插件口径不同，倍率按模板定义解读。
- 仅测 public 整图 API：encode/decode 输出在计时调用内由插件 malloc/realloc 分配，调用方 `qnb_free`（free）释放；不测预分配/workspace/流式模式。decode 统一 `out_format=QOI_NEXT_KEEP` 并校验流头 w/h/format 与输出字节数。
- 硬件计数可用（hw_ok 200/200），但 instr/B、cycles/B 取 `hw_ok=1` 样本中位，包含计时窗口内 free/时钟/harness 开销，且未按 time_enabled/time_running 缩放，仅作近似参考。
- 噪声：本次 run loadavg 2.1→2.3（其他 agent 并行构建/分析）；40 个 job 的 CV% 范围 3.85–25.14（r13_copy799 4.07–16.19，r13_geom13 3.85–25.14，r12_baseline 6.53–18.96，r14_c99ref14 3.73–15.85，upstream_qoi 6.56–12.14，upstream_qoy 6.42–20.31）。仅 5 轮，95% bootstrap CI 只反映本次 run 内按 round 重采样波动，不含跨 run 方差。
- 全部数字来自本次实测（`results/rounds13-14/` 与补充复测 `groups/g7/repro13-14/`），未引用任何历史报告中的性能数字。
- 未测项：`stream13/stream13_codec.hpp`（C++14 流式工程层，需按行 push/feed 与显式 workspace 包装，不是整图公共 API；任务说明为可选）；geom13 与 c99ref14 的新四布局（I422/YUVA422P/I444/YUVA444P）ABI/数据集未覆盖（N/A）；perf14 构建期工程变体未纳入。
