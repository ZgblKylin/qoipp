# qoi-next 第 11–12 轮 benchmark 整组实测报告（同 run）

- 生成时间（UTC）：2026-12-28T18:37:36Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds11-12`
- 轮次：11-12

## 结论摘要

- **RGB24**：r11_c99ref11 encode 0.204×（95% CI 0.202–0.355，0/5 轮更快）；r12_c99ref12 encode 0.204×（95% CI 0.165–0.316，0/5 轮更快）；r11_c99ref11 decode 0.205×（95% CI 0.177–0.238，0/5 轮更快）；r12_c99ref12 decode 0.212×（95% CI 0.171–0.222，0/5 轮更快）。
- **RGBA32**：r11_c99ref11 encode 0.292×（95% CI 0.249–0.401，0/5 轮更快）；r11_rgba11 encode 0.381×（95% CI 0.309–0.511，0/5 轮更快）；r12_c99ref12 encode 0.336×（95% CI 0.278–0.465，0/5 轮更快）；r11_c99ref11 decode 0.316×（95% CI 0.222–0.359，0/5 轮更快）；r11_rgba11 decode 0.436×（95% CI 0.328–0.568，0/5 轮更快）；r12_c99ref12 decode 0.264×（95% CI 0.203–0.297，0/5 轮更快）。
- **I420**：r11_c99ref11 encode 0.107×（95% CI 0.099–0.161，0/5 轮更快）；r12_c99ref12 encode 0.133×（95% CI 0.095–0.198，0/5 轮更快）；r12_stream12 encode 0.120×（95% CI 0.099–0.156，0/5 轮更快）；r11_c99ref11 decode 0.118×（95% CI 0.095–0.136，0/5 轮更快）；r12_c99ref12 decode 0.137×（95% CI 0.130–0.150，0/5 轮更快）；r12_stream12 decode 0.189×（95% CI 0.161–0.229，0/5 轮更快）。
- **YUVA420P**：r11_c99ref11 encode 0.301×（95% CI 0.237–0.388，0/5 轮更快）；r11_yuva11 encode 0.348×（95% CI 0.193–0.374，0/5 轮更快）；r12_c99ref12 encode 0.255×（95% CI 0.212–0.383，0/5 轮更快）；r12_stream12 encode 0.196×（95% CI 0.147–0.262，0/5 轮更快）；r11_c99ref11 decode 0.516×（95% CI 0.494–0.696，0/5 轮更快）；r11_yuva11 decode 0.879×（95% CI 0.721–1.005，1/5 轮更快）；r12_c99ref12 decode 0.549×（95% CI 0.516–0.696，0/5 轮更快）；r12_stream12 decode 0.826×（95% CI 0.754–0.926，0/5 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:34:11Z。
- 运行前快照：time_utc=2026-12-28T18:33:03Z，loadavg=2.07 1.07 0.68 3/744 395016（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:34:45Z，loadavg=2.55 1.50 0.88 3/740 395595（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r11_c99ref11 | c99ref11 | 0xFF | research/qoi-next/c99ref11/qoi_next.h; QNC2; RGB24/RGBA32/I420 desc.flags=0; YUVA420P desc.flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode QOI_NEXT_KEEP; whole-image malloc API; scalar C99 |
| r11_rgba11 | rgba11 | 0x22 | research/qoi-next/rgba11/qn_rgba11.hpp; QNC2 RGBA32 only; Profile B8=0x24 (256-slot second direct table, allow_ref17=true); C++17 scalar; encode vector->malloc copy; decode direct into malloc |
| r11_yuva11 | yuva11 | 0x88 | research/qoi-next/yuva11/qn_yuva11.hpp; QNC2 YUVA420P only; syntax=2 (layoutflags 0x15, ROW RUN+gap8); qnc2::MemoryRowSource whole-image; encode vector->malloc copy; decode direct into malloc; C++17 scalar |
| r12_c99ref12 | c99ref12 | 0xFF | research/qoi-next/c99ref12/qoi_next.h; QNC2; RGB24/RGBA32/I420 desc.flags=0; YUVA420P desc.flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode QOI_NEXT_KEEP; whole-image malloc API; scalar C99 |
| r12_stream12 | stream12 | 0xCC | research/qoi-next/stream12/stream12_codec.hpp; C++14; I420 profile 0x01, YUVA420P profile 0x15; RowEncoder staged=true outputStage=0 push_row whole image; StreamDecoder DecodeWholeRaw single feed+finish; caller workspace malloc/free per call |

## 验证结果

- `verify.csv`：116 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：116 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 410.76 | 基线 | — | — | 16.76 | 10.09 | 6.140 | 22.60 |
| r11_c99ref11 | 86.16 | 0.204× | [0.202, 0.355] | 0/5 | 87.85 | 46.97 | 5.373 | 5.99 |
| r12_c99ref12 | 72.91 | 0.204× | [0.165, 0.316] | 0/5 | 88.16 | 51.47 | 5.373 | 9.70 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 570.83 | 基线 | — | — | 10.70 | 7.06 | 6.140 | 9.74 |
| r11_c99ref11 | 108.18 | 0.205× | [0.177, 0.238] | 0/5 | 84.74 | 36.28 | 5.373 | 5.74 |
| r12_c99ref12 | 106.70 | 0.212× | [0.171, 0.222] | 0/5 | 84.11 | 36.43 | 5.373 | 9.28 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 848.20 | 基线 | — | — | 8.19 | 4.77 | 1.596 | 24.50 |
| r11_c99ref11 | 264.40 | 0.292× | [0.249, 0.401] | 0/5 | 23.11 | 14.86 | 1.019 | 12.49 |
| r11_rgba11 | 290.78 | 0.381× | [0.309, 0.511] | 0/5 | 26.56 | 13.92 | 1.019 | 9.25 |
| r12_c99ref12 | 277.62 | 0.336× | [0.278, 0.465] | 0/5 | 23.19 | 14.33 | 1.019 | 4.41 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1706.57 | 基线 | — | — | 4.33 | 2.41 | 1.596 | 11.83 |
| r11_c99ref11 | 491.89 | 0.316× | [0.222, 0.359] | 0/5 | 19.14 | 8.02 | 1.019 | 10.52 |
| r11_rgba11 | 736.42 | 0.436× | [0.328, 0.568] | 0/5 | 9.89 | 5.27 | 1.019 | 18.71 |
| r12_c99ref12 | 419.86 | 0.264× | [0.203, 0.297] | 0/5 | 19.17 | 9.03 | 1.019 | 12.50 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 374.00 | 基线 | — | — | 19.72 | 11.04 | 3.299 | 16.89 |
| r11_c99ref11 | 40.12 | 0.107× | [0.099, 0.161] | 0/5 | 185.37 | 99.94 | 2.683 | 6.91 |
| r12_c99ref12 | 49.23 | 0.133× | [0.095, 0.198] | 0/5 | 154.19 | 81.94 | 2.683 | 17.10 |
| r12_stream12 | 38.72 | 0.120× | [0.099, 0.156] | 0/5 | 179.74 | 93.03 | 2.683 | 13.22 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 416.09 | 基线 | — | — | 15.75 | 9.21 | 3.299 | 8.60 |
| r11_c99ref11 | 55.34 | 0.118× | [0.095, 0.136] | 0/5 | 124.62 | 72.26 | 2.683 | 14.54 |
| r12_c99ref12 | 61.05 | 0.137× | [0.130, 0.150] | 0/5 | 124.62 | 65.67 | 2.683 | 5.99 |
| r12_stream12 | 87.74 | 0.189× | [0.161, 0.229] | 0/5 | 67.34 | 46.00 | 2.683 | 11.71 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 680.35 | 基线 | — | — | 12.26 | 5.94 | 0.695 | 10.17 |
| r11_c99ref11 | 206.10 | 0.301× | [0.237, 0.388] | 0/5 | 37.79 | 18.83 | 0.613 | 8.85 |
| r11_yuva11 | 227.05 | 0.348× | [0.193, 0.374] | 0/5 | 33.29 | 17.94 | 0.613 | 16.59 |
| r12_c99ref12 | 174.95 | 0.255× | [0.212, 0.383] | 0/5 | 37.13 | 20.78 | 0.613 | 21.86 |
| r12_stream12 | 134.19 | 0.196× | [0.147, 0.262] | 0/5 | 61.90 | 29.64 | 0.613 | 16.37 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 792.79 | 基线 | — | — | 8.12 | 5.16 | 0.695 | 4.58 |
| r11_c99ref11 | 425.26 | 0.516× | [0.494, 0.696] | 0/5 | 15.79 | 8.70 | 0.613 | 10.58 |
| r11_yuva11 | 692.74 | 0.879× | [0.721, 1.005] | 1/5 | 8.84 | 5.83 | 0.613 | 9.91 |
| r12_c99ref12 | 451.07 | 0.549× | [0.516, 0.696] | 0/5 | 15.79 | 8.16 | 0.613 | 13.85 |
| r12_stream12 | 658.22 | 0.826× | [0.754, 0.926] | 0/5 | 9.36 | 6.12 | 0.613 | 11.33 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r11_c99ref11 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r12_c99ref12 | 7 | 25176552 | 5636732 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r11_c99ref11 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r11_rgba11 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r12_c99ref12 | 7 | 10335248 | 329255 | 1.019 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r11_c99ref11 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r12_c99ref12 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r12_stream12 | 8 | 17011956 | 3803167 | 2.683 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r11_c99ref11 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r11_yuva11 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r12_c99ref12 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r12_stream12 | 7 | 11979530 | 367118 | 0.613 |

## 与上游差距

- RGB24 encode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.204×（95% CI 0.202–0.355；0/5 轮中插件更快，整体更慢）；插件 median 86.16 MB/s，upstream median 410.76 MB/s。
- RGB24 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.204×（95% CI 0.165–0.316；0/5 轮中插件更快，整体更慢）；插件 median 72.91 MB/s，upstream median 410.76 MB/s。
- RGB24 decode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.205×（95% CI 0.177–0.238；0/5 轮中插件更快，整体更慢）；插件 median 108.18 MB/s，upstream median 570.83 MB/s。
- RGB24 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.212×（95% CI 0.171–0.222；0/5 轮中插件更快，整体更慢）；插件 median 106.70 MB/s，upstream median 570.83 MB/s。
- RGBA32 encode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.292×（95% CI 0.249–0.401；0/5 轮中插件更快，整体更慢）；插件 median 264.40 MB/s，upstream median 848.20 MB/s。
- RGBA32 encode：r11_rgba11 相对 upstream_qoi 中位倍率 0.381×（95% CI 0.309–0.511；0/5 轮中插件更快，整体更慢）；插件 median 290.78 MB/s，upstream median 848.20 MB/s。
- RGBA32 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.336×（95% CI 0.278–0.465；0/5 轮中插件更快，整体更慢）；插件 median 277.62 MB/s，upstream median 848.20 MB/s。
- RGBA32 decode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.316×（95% CI 0.222–0.359；0/5 轮中插件更快，整体更慢）；插件 median 491.89 MB/s，upstream median 1706.57 MB/s。
- RGBA32 decode：r11_rgba11 相对 upstream_qoi 中位倍率 0.436×（95% CI 0.328–0.568；0/5 轮中插件更快，整体更慢）；插件 median 736.42 MB/s，upstream median 1706.57 MB/s。
- RGBA32 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.264×（95% CI 0.203–0.297；0/5 轮中插件更快，整体更慢）；插件 median 419.86 MB/s，upstream median 1706.57 MB/s。
- I420 encode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.107×（95% CI 0.099–0.161；0/5 轮中插件更快，整体更慢）；插件 median 40.12 MB/s，upstream median 374.00 MB/s。
- I420 encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.133×（95% CI 0.095–0.198；0/5 轮中插件更快，整体更慢）；插件 median 49.23 MB/s，upstream median 374.00 MB/s。
- I420 encode：r12_stream12 相对 upstream_qoy 中位倍率 0.120×（95% CI 0.099–0.156；0/5 轮中插件更快，整体更慢）；插件 median 38.72 MB/s，upstream median 374.00 MB/s。
- I420 decode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.118×（95% CI 0.095–0.136；0/5 轮中插件更快，整体更慢）；插件 median 55.34 MB/s，upstream median 416.09 MB/s。
- I420 decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.137×（95% CI 0.130–0.150；0/5 轮中插件更快，整体更慢）；插件 median 61.05 MB/s，upstream median 416.09 MB/s。
- I420 decode：r12_stream12 相对 upstream_qoy 中位倍率 0.189×（95% CI 0.161–0.229；0/5 轮中插件更快，整体更慢）；插件 median 87.74 MB/s，upstream median 416.09 MB/s。
- YUVA420P encode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.301×（95% CI 0.237–0.388；0/5 轮中插件更快，整体更慢）；插件 median 206.10 MB/s，upstream median 680.35 MB/s。
- YUVA420P encode：r11_yuva11 相对 upstream_qoy 中位倍率 0.348×（95% CI 0.193–0.374；0/5 轮中插件更快，整体更慢）；插件 median 227.05 MB/s，upstream median 680.35 MB/s。
- YUVA420P encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.255×（95% CI 0.212–0.383；0/5 轮中插件更快，整体更慢）；插件 median 174.95 MB/s，upstream median 680.35 MB/s。
- YUVA420P encode：r12_stream12 相对 upstream_qoy 中位倍率 0.196×（95% CI 0.147–0.262；0/5 轮中插件更快，整体更慢）；插件 median 134.19 MB/s，upstream median 680.35 MB/s。
- YUVA420P decode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.516×（95% CI 0.494–0.696；0/5 轮中插件更快，整体更慢）；插件 median 425.26 MB/s，upstream median 792.79 MB/s。
- YUVA420P decode：r11_yuva11 相对 upstream_qoy 中位倍率 0.879×（95% CI 0.721–1.005；1/5 轮中插件更快，整体更慢）；插件 median 692.74 MB/s，upstream median 792.79 MB/s。
- YUVA420P decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.549×（95% CI 0.516–0.696；0/5 轮中插件更快，整体更慢）；插件 median 451.07 MB/s，upstream median 792.79 MB/s。
- YUVA420P decode：r12_stream12 相对 upstream_qoy 中位倍率 0.826×（95% CI 0.754–0.926；0/5 轮中插件更快，整体更慢）；插件 median 658.22 MB/s，upstream median 792.79 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

# 第 11–12 轮整组 notes（qoi-next bench-rounds；tree-90b8507697b30dc6 / g6）

## 标签归属
- 同一 run 的 7 个 label：upstream_qoi、upstream_qoy；第 11 轮 r11_c99ref11（主，四布局）、r11_rgba11（RGBA32 C++ 对照）、r11_yuva11（YUVA420P C++ 对照）；第 12 轮 r12_c99ref12（主，四布局）、r12_stream12（I420/YUVA420P C++14 流式对照）。
- 结果目录 research/qoi-next/bench-rounds/results/rounds11-12/；本整组报告与 round11.md、round12.md 共用同一份原始数据与同 run 配对口径（每轮报告保留全部 7 个 label 对照表）。

## 环境与口径
- 实测时间：2026-12-29 02:33:03–02:34:45 +08:00（UTC 2026-12-28T18:33:03Z–18:34:45Z）。
- 环境：WSL2，Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，Desktop-ZgblKylin，Intel Core i9-9900K @ 3.60GHz，nproc=16，固定 CPU6。
- 工具链：gcc/g++ 16.2.1 20260810（driver 以 g++ -O2 -std=c++14 构建，driver_build_date=Dec 29 2026 02:27:56）；Python 3.14.10。
- 运行：ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229；template/run_bench.sh（flock bench.lock 排他 + taskset -c 6 + driver sched_setaffinity CPU6）；固定 29 项、raw 64,503,286 字节（7/7/8/7，SHA-256 校验通过）。
- 硬件计数：hw_requested=1，hw_available=1；160/160 samples hw_ok=1。loadavg before 2.07 1.07 0.68 / after 2.55 1.50 0.88。
- 编译：全部 -O2，无 -march=native、无 SIMD 开关；C99（c99ref11/c99ref12）、C++17（rgba11/yuva11）、C++14（stream12）；均为标量。

## 插件、源码、配置
| label | 轮次 | 实现源码 | 适配器 | mask/支持布局 | 配置 |
|---|---|---|---|---|---|
| r11_c99ref11 | 11 | research/qoi-next/c99ref11/qoi_next.h | adapters/round11/plugin_c99ref11.c | 0xFF；四布局编+解 | flags RGB/RGBA/I420=0、YUVA420P=QOI_NEXT_ROW_RUN(1)、colorspace=0、decode KEEP；整图 malloc；无 SIMD |
| r11_rgba11 | 11 | research/qoi-next/rgba11/qn_rgba11.hpp | adapters/round11/plugin_rgba11.cpp | 0x22；仅 RGBA32；其余 N/A | Profile B8=0x24，allow_ref17=true，decode expect=PROFILE_B8；std::vector→malloc 拷贝；无 SIMD |
| r11_yuva11 | 11 | research/qoi-next/yuva11/qn_yuva11.hpp | adapters/round11/plugin_yuva11.cpp | 0x88；仅 YUVA420P；其余 N/A | syntax=2→flags 0x15（ROW RUN+gap8）；MemoryRowSource 整图喂行；vector→malloc 拷贝；无 SIMD |
| r12_c99ref12 | 12 | research/qoi-next/c99ref12/qoi_next.h | adapters/round12/plugin_c99ref12.c | 0xFF；四布局编+解 | flags 同上；colorspace=0；decode KEEP；整图 malloc；无 SIMD |
| r12_stream12 | 12 | research/qoi-next/stream12/stream12_codec.hpp | adapters/round12/plugin_stream12.cpp | 0xCC；I420/YUVA420P；RGB/RGBA N/A | profile I420=0x01/YUVA=0x15；staged=true、outputStage=0；逐行 push_row、整图 feed+finish、DecodeWholeRaw；每次调用 malloc/free workspace；无 SIMD |

编译命令见两份分轮 notes 及 adapters/round11/build.sh、adapters/round12/build.sh；输出插件位于 bin/qoi-next-research/build-bench-rounds/groups/g6/plugins/（r11_c99ref11.so、r11_rgba11.so、r11_yuva11.so、r12_c99ref12.so、r12_stream12.so）。

## 校验
- verify.csv：116 行数据全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1），逐项 encode→decode→memcmp。分轮标签行数：第 11 轮 43（29+7+7）、第 12 轮 44（29+15）、upstream 29。
- 码流对拍（非计时，groups/g6/check_streams.py）：r11_c99ref11 与 r11_rgba11 RGBA32 7/7、与 r11_yuva11 YUVA420P 7/7 编码逐字节相同；r11_c99ref11 与 r12_c99ref12 四布局 29/29 逐字节相同；r12_c99ref12 与 r12_stream12 I420/YUVA420P 15/15 逐字节相同。

## 汇总实测（median MB/s 与相对 upstream 倍率，同 run 按 round 配对）
| 布局 | 插件 | encode MB/s（倍率） | decode MB/s（倍率） |
|---|---|---|---|
| RGB24 | upstream_qoi | 410.76（基线） | 570.83（基线） |
| RGB24 | r11_c99ref11 | 86.16（0.204×） | 108.18（0.205×） |
| RGB24 | r12_c99ref12 | 72.91（0.204×） | 106.70（0.212×） |
| RGBA32 | upstream_qoi | 848.20（基线） | 1706.57（基线） |
| RGBA32 | r11_c99ref11 | 264.40（0.292×） | 491.89（0.316×） |
| RGBA32 | r11_rgba11 | 290.78（0.381×） | 736.42（0.436×） |
| RGBA32 | r12_c99ref12 | 277.62（0.336×） | 419.86（0.264×） |
| I420 | upstream_qoy | 374.00（基线） | 416.09（基线） |
| I420 | r11_c99ref11 | 40.12（0.107×） | 55.34（0.118×） |
| I420 | r12_c99ref12 | 49.23（0.133×） | 61.05（0.137×） |
| I420 | r12_stream12 | 38.72（0.120×） | 87.74（0.189×） |
| YUVA420P | upstream_qoy | 680.35（基线） | 792.79（基线） |
| YUVA420P | r11_c99ref11 | 206.10（0.301×） | 425.26（0.516×） |
| YUVA420P | r11_yuva11 | 227.05（0.348×） | 692.74（0.879×） |
| YUVA420P | r12_c99ref12 | 174.95（0.255×） | 451.07（0.549×） |
| YUVA420P | r12_stream12 | 134.19（0.196×） | 658.22（0.826×） |

## 组内结论与差异
- 同 run 配对（r12_c99ref12 / r11_c99ref11，5 轮中位比）：RGB24 encode 0.890× / decode 1.033×；RGBA32 encode 1.117× / decode 0.877×；I420 encode 1.159× / decode 1.107×；YUVA420P encode 0.849× / decode 1.061×。互有快慢、对 upstream 的 CI 重叠，且两轮四布局码流逐字节相同，不支持“第 12 轮出现明确性能回退”的结论。
- 第 11 轮 C++ 对照相对 C99 参考（同 run 配对中位比）：rgba11 RGBA32 encode 1.258× / decode 1.497×；yuva11 YUVA420P encode 1.012× / decode 1.577×；C++ 实现（含 vector→malloc 拷贝）在 RGBA32 与 YUVA 解码上明显更快。
- 第 12 轮 stream12 相对 c99ref12（同 run 配对中位比）：I420 encode 0.868× / decode 1.381×；YUVA420P encode 0.767× / decode 1.372×；码流逐字节相同，但 stream12 是显式 workspace 的流式层（本适配器每次调用 malloc/free workspace、逐行 push_row、整图 feed），与整图 API 口径不同，仅供对照。
- 全组均慢于 upstream（I420 0.11–0.14×、RGB24 0.20–0.21×、RGBA32 0.26–0.44×、YUVA420P 0.20–0.88×，最接近的是 r11_yuva11 decode 0.879× 与 r12_stream12 decode 0.826×）；均属标量参考/原型实现与上游 QOI/QOY 的差距，verify 全通过、码流对拍一致，非适配器失败。

## 异常与限制
- 硬件计数可用（160/160 hw_ok=1），instr/B、cycles/B 为近似（含 free、时钟读取与 harness 循环，无 time_enabled/time_running 缩放）。
- 环境噪声：upstream_qoi RGB24/RGBA32 encode CV=22.60%/24.50%；r12_c99ref12 YUVA420P encode CV=21.86%；部分配对 bootstrap CI 很宽（如 r12_c99ref12 RGB24 encode [0.165, 0.316]），5 rounds 单次 run，小差异不宜过度解读。
- 只测 public 整图 ABI（输出 malloc/free 计入）；r11_rgba11 仅 RGBA32、r11_yuva11 仅 YUVA420P、r12_stream12 仅 I420/YUVA420P，其余布局 N/A；适配器 C++ 包装的 vector→malloc 拷贝、stream12 workspace 分配与逐行/整图包装均计入计时。
- 原始数据与生成报告：research/qoi-next/bench-rounds/results/rounds11-12/；分轮报告 reports/round11.md、reports/round12.md；本整组报告 reports/rounds11-12.md；notes 为 reports/round11-notes.md、reports/round12-notes.md、reports/rounds11-12-notes.md。
