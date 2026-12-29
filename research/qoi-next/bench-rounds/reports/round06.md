# qoi-next 第 6 轮（integrate-alpha）benchmark 实测报告

- 生成时间（UTC）：2026-12-28T18:40:11Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds05-06`
- 轮次：6

## 结论摘要

- **RGB24**：r05_alpha encode 2.804×（95% CI 2.383–3.203，5/5 轮更快）；r05_geom encode 2.324×（95% CI 1.680–2.975，5/5 轮更快）；r06_intalpha encode 2.747×（95% CI 1.645–3.462，5/5 轮更快）；r06_core encode 4.368×（95% CI 3.956–4.994，5/5 轮更快）；r05_alpha decode 1.464×（95% CI 1.112–2.083，5/5 轮更快）；r05_geom decode 1.413×（95% CI 0.915–1.813，4/5 轮更快）；r06_intalpha decode 1.686×（95% CI 1.210–1.895，5/5 轮更快）；r06_core decode 1.328×（95% CI 1.200–1.993，5/5 轮更快）。
- **RGBA32**：r05_alpha encode 3.451×（95% CI 2.642–4.016，5/5 轮更快）；r06_intalpha encode 3.547×（95% CI 2.905–3.700，5/5 轮更快）；r05_alpha decode 1.835×（95% CI 1.349–2.023，5/5 轮更快）；r06_intalpha decode 1.876×（95% CI 1.767–2.039，5/5 轮更快）。
- **I420**：r05_alpha encode 3.332×（95% CI 2.112–6.004，5/5 轮更快）；r05_geom encode 3.678×（95% CI 2.703–5.052，5/5 轮更快）；r06_intalpha encode 3.352×（95% CI 2.949–5.386，5/5 轮更快）；r06_core encode 3.113×（95% CI 2.659–5.254，5/5 轮更快）；r05_alpha decode 1.740×（95% CI 0.898–2.125，4/5 轮更快）；r05_geom decode 1.709×（95% CI 1.302–1.727，5/5 轮更快）；r06_intalpha decode 1.488×（95% CI 1.056–1.722，5/5 轮更快）；r06_core decode 1.397×（95% CI 1.247–1.782，5/5 轮更快）。
- **YUVA420P**：r05_alpha encode 4.621×（95% CI 3.837–5.012，5/5 轮更快）；r06_intalpha encode 4.355×（95% CI 3.498–4.953，5/5 轮更快）；r05_alpha decode 3.396×（95% CI 3.077–4.559，5/5 轮更快）；r06_intalpha decode 3.080×（95% CI 2.556–4.364，5/5 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:38:06Z。
- 运行前快照：time_utc=2026-12-28T18:38:04Z，loadavg=1.68 1.78 1.13 2/723 396791（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:38:27Z，loadavg=1.85 1.81 1.16 3/723 396904（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r05_alpha | qnalpha | 0xFF | research/qoi-next/alpha/qn_alpha_encode.hpp+qn_alpha_decode.hpp; RGB24/RGBA32/I420/YUVA420P; policy=POLICY_2_4_5(2, mask 0x0D), unpack=SCALAR; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags) |
| r05_geom | qngeom | 0x55 | research/qoi-next/geometry/qn_geom_encode.hpp+qn_geom_decode.hpp; RGB24/I420; policy=POLICY_2_4_5(2, mask 0x0D), unpack=SCALAR; arbitrary-geometry 4:2:0 SSE2 SIMD; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags) |
| r06_intalpha | qnint | 0xFF | research/qoi-next/integrate-alpha/qn_int_encode.hpp+qn_int_decode.hpp (canonical QNXC header from integrate-core/qn_canonical.hpp); RGB24/RGBA32/I420/YUVA420P; tier_mask=0x0D (canonical flags 0x8000000D), unpack=SCALAR; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags) |
| r06_core | qncore | 0x55 | research/qoi-next/integrate-core/qn_core_encode.hpp+qn_core_decode.hpp (canonical QNXC); RGB24/I420; policy=POLICY_2_4_5(2, flags 0x8000000D), unpack=SCALAR; ISA/SIMD variant built -O2 -mavx2 (documented default); whole-image API; output malloc+free |

## 验证结果

- `verify.csv`：117 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：117 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 409.26 | 基线 | — | — | 16.76 | 9.87 | 6.140 | 8.29 |
| r05_alpha | 1166.55 | 2.804× | [2.383, 3.203] | 5/5 | 7.64 | 3.40 | 9.290 | 14.68 |
| r05_geom | 1013.01 | 2.324× | [1.680, 2.975] | 5/5 | 7.64 | 3.49 | 9.290 | 24.07 |
| r06_intalpha | 1115.29 | 2.747× | [1.645, 3.462] | 5/5 | 7.61 | 3.39 | 9.290 | 20.58 |
| r06_core | 2043.71 | 4.368× | [3.956, 4.994] | 5/5 | 3.97 | 2.01 | 9.290 | 13.06 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 562.54 | 基线 | — | — | 10.70 | 7.19 | 6.140 | 10.90 |
| r05_alpha | 827.87 | 1.464× | [1.112, 2.083] | 5/5 | 11.49 | 4.91 | 9.290 | 12.16 |
| r05_geom | 796.71 | 1.413× | [0.915, 1.813] | 4/5 | 12.17 | 5.23 | 9.290 | 21.14 |
| r06_intalpha | 826.56 | 1.686× | [1.210, 1.895] | 5/5 | 11.48 | 4.80 | 9.290 | 16.50 |
| r06_core | 745.56 | 1.328× | [1.200, 1.993] | 5/5 | 12.23 | 5.27 | 9.290 | 12.91 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 923.45 | 基线 | — | — | 8.19 | 4.50 | 1.596 | 13.73 |
| r05_alpha | 3335.82 | 3.451× | [2.642, 4.016] | 5/5 | 2.32 | 1.22 | 7.073 | 21.47 |
| r06_intalpha | 3255.10 | 3.547× | [2.905, 3.700] | 5/5 | 2.32 | 1.27 | 7.073 | 15.15 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1908.03 | 基线 | — | — | 4.33 | 2.14 | 1.596 | 13.92 |
| r05_alpha | 3278.48 | 1.835× | [1.349, 2.023] | 5/5 | 2.57 | 1.26 | 7.073 | 20.06 |
| r06_intalpha | 3371.97 | 1.876× | [1.767, 2.039] | 5/5 | 2.56 | 1.20 | 7.073 | 19.08 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 425.89 | 基线 | — | — | 19.72 | 9.95 | 3.299 | 27.36 |
| r05_alpha | 1213.02 | 3.332× | [2.112, 6.004] | 5/5 | 5.44 | 3.22 | 4.694 | 20.58 |
| r05_geom | 1238.45 | 3.678× | [2.703, 5.052] | 5/5 | 5.50 | 3.30 | 4.694 | 15.35 |
| r06_intalpha | 1310.85 | 3.352× | [2.949, 5.386] | 5/5 | 5.32 | 3.03 | 4.694 | 14.91 |
| r06_core | 1221.77 | 3.113× | [2.659, 5.254] | 5/5 | 5.31 | 3.31 | 4.694 | 13.88 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 505.00 | 基线 | — | — | 15.75 | 8.35 | 3.299 | 12.54 |
| r05_alpha | 888.35 | 1.740× | [0.898, 2.125] | 4/5 | 10.27 | 4.56 | 4.694 | 28.01 |
| r05_geom | 750.79 | 1.709× | [1.302, 1.727] | 5/5 | 10.38 | 5.22 | 4.694 | 20.29 |
| r06_intalpha | 687.16 | 1.488× | [1.056, 1.722] | 5/5 | 10.38 | 5.69 | 4.694 | 25.31 |
| r06_core | 677.23 | 1.397× | [1.247, 1.782] | 5/5 | 10.28 | 5.73 | 4.694 | 20.23 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 714.96 | 基线 | — | — | 12.26 | 5.63 | 0.695 | 14.56 |
| r05_alpha | 3081.51 | 4.621× | [3.837, 5.012] | 5/5 | 2.08 | 1.30 | 2.732 | 17.69 |
| r06_intalpha | 2930.62 | 4.355× | [3.498, 4.953] | 5/5 | 2.09 | 1.35 | 2.732 | 14.70 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 812.24 | 基线 | — | — | 8.12 | 5.08 | 0.695 | 12.38 |
| r05_alpha | 2937.57 | 3.396× | [3.077, 4.559] | 5/5 | 2.80 | 1.41 | 2.732 | 16.86 |
| r06_intalpha | 2597.23 | 3.080× | [2.556, 4.364] | 5/5 | 2.80 | 1.50 | 2.732 | 24.43 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r05_alpha | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r05_geom | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r06_intalpha | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r06_core | 7 | 25176552 | 9745306 | 9.290 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r05_alpha | 7 | 10335248 | 2284304 | 7.073 |
| RGBA32 | r06_intalpha | 7 | 10335248 | 2284304 | 7.073 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r05_alpha | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r05_geom | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r06_intalpha | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r06_core | 8 | 17011956 | 6653804 | 4.694 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r05_alpha | 7 | 11979530 | 1636476 | 2.732 |
| YUVA420P | r06_intalpha | 7 | 11979530 | 1636476 | 2.732 |

## 与上游差距

- RGB24 encode：r05_alpha 相对 upstream_qoi 中位倍率 2.804×（95% CI 2.383–3.203；5/5 轮中插件更快，整体更快）；插件 median 1166.55 MB/s，upstream median 409.26 MB/s。
- RGB24 encode：r05_geom 相对 upstream_qoi 中位倍率 2.324×（95% CI 1.680–2.975；5/5 轮中插件更快，整体更快）；插件 median 1013.01 MB/s，upstream median 409.26 MB/s。
- RGB24 encode：r06_intalpha 相对 upstream_qoi 中位倍率 2.747×（95% CI 1.645–3.462；5/5 轮中插件更快，整体更快）；插件 median 1115.29 MB/s，upstream median 409.26 MB/s。
- RGB24 encode：r06_core 相对 upstream_qoi 中位倍率 4.368×（95% CI 3.956–4.994；5/5 轮中插件更快，整体更快）；插件 median 2043.71 MB/s，upstream median 409.26 MB/s。
- RGB24 decode：r05_alpha 相对 upstream_qoi 中位倍率 1.464×（95% CI 1.112–2.083；5/5 轮中插件更快，整体更快）；插件 median 827.87 MB/s，upstream median 562.54 MB/s。
- RGB24 decode：r05_geom 相对 upstream_qoi 中位倍率 1.413×（95% CI 0.915–1.813；4/5 轮中插件更快，整体更快）；插件 median 796.71 MB/s，upstream median 562.54 MB/s。
- RGB24 decode：r06_intalpha 相对 upstream_qoi 中位倍率 1.686×（95% CI 1.210–1.895；5/5 轮中插件更快，整体更快）；插件 median 826.56 MB/s，upstream median 562.54 MB/s。
- RGB24 decode：r06_core 相对 upstream_qoi 中位倍率 1.328×（95% CI 1.200–1.993；5/5 轮中插件更快，整体更快）；插件 median 745.56 MB/s，upstream median 562.54 MB/s。
- RGBA32 encode：r05_alpha 相对 upstream_qoi 中位倍率 3.451×（95% CI 2.642–4.016；5/5 轮中插件更快，整体更快）；插件 median 3335.82 MB/s，upstream median 923.45 MB/s。
- RGBA32 encode：r06_intalpha 相对 upstream_qoi 中位倍率 3.547×（95% CI 2.905–3.700；5/5 轮中插件更快，整体更快）；插件 median 3255.10 MB/s，upstream median 923.45 MB/s。
- RGBA32 decode：r05_alpha 相对 upstream_qoi 中位倍率 1.835×（95% CI 1.349–2.023；5/5 轮中插件更快，整体更快）；插件 median 3278.48 MB/s，upstream median 1908.03 MB/s。
- RGBA32 decode：r06_intalpha 相对 upstream_qoi 中位倍率 1.876×（95% CI 1.767–2.039；5/5 轮中插件更快，整体更快）；插件 median 3371.97 MB/s，upstream median 1908.03 MB/s。
- I420 encode：r05_alpha 相对 upstream_qoy 中位倍率 3.332×（95% CI 2.112–6.004；5/5 轮中插件更快，整体更快）；插件 median 1213.02 MB/s，upstream median 425.89 MB/s。
- I420 encode：r05_geom 相对 upstream_qoy 中位倍率 3.678×（95% CI 2.703–5.052；5/5 轮中插件更快，整体更快）；插件 median 1238.45 MB/s，upstream median 425.89 MB/s。
- I420 encode：r06_intalpha 相对 upstream_qoy 中位倍率 3.352×（95% CI 2.949–5.386；5/5 轮中插件更快，整体更快）；插件 median 1310.85 MB/s，upstream median 425.89 MB/s。
- I420 encode：r06_core 相对 upstream_qoy 中位倍率 3.113×（95% CI 2.659–5.254；5/5 轮中插件更快，整体更快）；插件 median 1221.77 MB/s，upstream median 425.89 MB/s。
- I420 decode：r05_alpha 相对 upstream_qoy 中位倍率 1.740×（95% CI 0.898–2.125；4/5 轮中插件更快，整体更快）；插件 median 888.35 MB/s，upstream median 505.00 MB/s。
- I420 decode：r05_geom 相对 upstream_qoy 中位倍率 1.709×（95% CI 1.302–1.727；5/5 轮中插件更快，整体更快）；插件 median 750.79 MB/s，upstream median 505.00 MB/s。
- I420 decode：r06_intalpha 相对 upstream_qoy 中位倍率 1.488×（95% CI 1.056–1.722；5/5 轮中插件更快，整体更快）；插件 median 687.16 MB/s，upstream median 505.00 MB/s。
- I420 decode：r06_core 相对 upstream_qoy 中位倍率 1.397×（95% CI 1.247–1.782；5/5 轮中插件更快，整体更快）；插件 median 677.23 MB/s，upstream median 505.00 MB/s。
- YUVA420P encode：r05_alpha 相对 upstream_qoy 中位倍率 4.621×（95% CI 3.837–5.012；5/5 轮中插件更快，整体更快）；插件 median 3081.51 MB/s，upstream median 714.96 MB/s。
- YUVA420P encode：r06_intalpha 相对 upstream_qoy 中位倍率 4.355×（95% CI 3.498–4.953；5/5 轮中插件更快，整体更快）；插件 median 2930.62 MB/s，upstream median 714.96 MB/s。
- YUVA420P decode：r05_alpha 相对 upstream_qoy 中位倍率 3.396×（95% CI 3.077–4.559；5/5 轮中插件更快，整体更快）；插件 median 2937.57 MB/s，upstream median 812.24 MB/s。
- YUVA420P decode：r06_intalpha 相对 upstream_qoy 中位倍率 3.080×（95% CI 2.556–4.364；5/5 轮中插件更快，整体更快）；插件 median 2597.23 MB/s，upstream median 812.24 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

### 第 6 轮（g3）label 映射与配置

- **label 映射**：`r06_intalpha` = 第 6 轮主实现（integrate-alpha，四布局 + canonical 头）；`r06_core` = 第 6 轮可选实现（integrate-core，RGB24/I420，-mavx2 ISA 变体）；`r05_alpha` / `r05_geom` = 第 5 轮实现，作为同一 run 的组内对照保留，不属于第 6 轮；`upstream_qoi`（RGB24/RGBA32）与 `upstream_qoy`（I420/YUVA420P，布局端到端）为固定上游基线。
- **第 6 轮改动/范围**：`integrate-alpha/qn_int_encode.hpp` + `qn_int_decode.hpp`（namespace `qnint`）把 alpha 与任意几何 4:2:0 SIMD 合并，并适配 `integrate-core/qn_canonical.hpp` 的 canonical v1 头（magic `QNXC`、32 B、flags=`0x80000000|tier_mask`）；支持 6 个便捷布局（含本次测的 RGB24/RGBA32/I420/YUVA420P，以及未测 NV12/NV12A）。`qn_int_decode.hpp` 相对 include `../integrate-core/qn_canonical.hpp`；本次编译使用的 HEAD 版本 `parse_header` 为 O(1)（按源码注释，不再每次重算 `expected_full_tags`），因此不同于该轮历史报告中提到的旧 canonical 头构建。`integrate-core/qn_core_encode.hpp` + `qn_core_decode.hpp`（namespace `qncore`）为 alpha=0 的 RGB24/I420 独立 canonical 实现。
- **主配置（`r06_intalpha`）**：`encode_frame(..., tier_mask=0x0D)`（即 `{2,4,5}`，canonical flags `0x8000000D`；该轮主推配置；等价 `encode_frame_policy(..., policy=2)`）；`decode_frame(layout6, ..., unpack=UNPACK_SCALAR)`（0=RGB24/1=I420/3=RGBA32/4=YUVA420P；适配器做 ABI→layout6 映射）；解码按流内 canonical 头校验 layout/alpha/宽高，tier_mask 由头唯一决定。
- **可选配置（`r06_core`）**：`policy = qncanon::POLICY_2_4_5`（2，flags `0x8000000D`）；`unpack = qncore::UNPACK_SCALAR`；`qncore::decode_frame` 头驱动（适配器额外 `qncanon::parse_header` 校验 layout/alpha/宽高）；**按其 `build.sh` 文档默认加 `-O2 -mavx2`**，属 SIMD/ISA 变体，不与纯标量直接横比。
- **支持布局与 mask**：`r06_intalpha` 支持 RGB24/RGBA32/I420/YUVA420P，mask=`0xFF`（对称）；`r06_core` 支持 RGB24/I420，mask=`0x55`，RGBA32/YUVA420P 为 N/A（alpha=0 实现）。
- **编译（C++14；适配器/构建脚本：`research/qoi-next/bench-rounds/adapters/round06/r06_intalpha.cpp`、`r06_core.cpp`、`build.sh`，产物在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g3/plugins/`）**：
  - `g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/integrate-alpha -o .../r06_intalpha.so research/qoi-next/bench-rounds/adapters/round06/r06_intalpha.cpp`
  - `g++ -O2 -mavx2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/integrate-core -o .../r06_core.so research/qoi-next/bench-rounds/adapters/round06/r06_core.cpp`
- **SIMD 口径**：`r06_intalpha` 仅 `-O2`、无额外 ISA 开关，但 x86-64 基线 SSE2（`QNL_HAVE_SSE2=1`）分支会编译进二进制，编码/解码几何 SIMD 路径与 `unpack=SCALAR` 并存（解码块解包走 scalar 分支）；`r06_core` 显式 `-mavx2`，是 ISA/SIMD 变体。两者都不是纯标量构建。
- **API 口径**：public 整图 API；适配器在计时调用内 `malloc` 输出（编码用 `qnint::encode_bound` / `qncanon::encode_bound`，解码按 `raw_bytes_for`），`qnb_free = free`；不使用调用方预分配缓冲，不改 codec 源码。
- **验证**：本 run 的 `verify.csv` 共 **117 行全部 status=ok**（encode_ok=decode_ok=roundtrip_ok=1）：`r06_intalpha` 29 行（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）、`r06_core` 15 行（RGB24 7、I420 8）；同 run 的 `r05_alpha` 29、`r05_geom` 15、`upstream_qoi` 14、`upstream_qoy` 15 全部通过。`stream_sizes.csv` 117 行；计时前 driver 校验 29 个 raw 的存在性/字节数/SHA-256。
- **实测日期/环境**：2026-12-29 02:38:04–02:38:27 +08:00（UTC 2026-12-28T18:38:04Z–18:38:27Z）；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname=Desktop-ZgblKylin，Intel Core i9-9900K @3.60GHz，nproc=16，pin CPU6；gcc/g++ 16.2.1 20260810、glibc 2.44、Python 3.14.10；driver 构建时间 Dec 29 2026 02:27:56；loadavg 1.68→1.85；`flock -x` 串行。
- **运行方式与数据集**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh <results/rounds05-06> ...`（同一次 run 含 4 个本组插件 + 2 个固定 upstream）；32 jobs × 5 rounds = 160 samples，`hw_ok_samples=160`（硬件计数 requested=1/available=1）；固定 29 项/64,503,286 raw 字节（RGB24 7/25,176,552；RGBA32 7/10,335,248；I420 8/17,011,956；YUVA420P 7/11,979,530）。

### 第 6 轮结果摘要（同一 run，median MB/s；相对 upstream 为按 round 配对倍率中位数，95% CI 为 round 级 bootstrap）

| 布局 | 操作 | r06_intalpha median | r06_intalpha 相对 upstream | r06_core median | r06_core 相对 upstream | upstream median |
|---|---|---:|---|---:|---|---:|
| RGB24 | encode | 1115.29 | 2.747× [1.645, 3.462]，5/5 | 2043.71 | 4.368× [3.956, 4.994]，5/5 | 409.26 (upstream_qoi) |
| RGB24 | decode | 826.56 | 1.686× [1.210, 1.895]，5/5 | 745.56 | 1.328× [1.200, 1.993]，5/5 | 562.54 (upstream_qoi) |
| RGBA32 | encode | 3255.10 | 3.547× [2.905, 3.700]，5/5 | N/A | — | 923.45 (upstream_qoi) |
| RGBA32 | decode | 3371.97 | 1.876× [1.767, 2.039]，5/5 | N/A | — | 1908.03 (upstream_qoi) |
| I420 | encode | 1310.85 | 3.352× [2.949, 5.386]，5/5 | 1221.77 | 3.113× [2.659, 5.254]，5/5 | 425.89 (upstream_qoy) |
| I420 | decode | 687.16 | 1.488× [1.056, 1.722]，5/5 | 677.23 | 1.397× [1.247, 1.782]，5/5 | 505.00 (upstream_qoy) |
| YUVA420P | encode | 2930.62 | 4.355× [3.498, 4.953]，5/5 | N/A | — | 714.96 (upstream_qoy) |
| YUVA420P | decode | 2597.23 | 3.080× [2.556, 4.364]，5/5 | N/A | — | 812.24 (upstream_qoy) |

- **码流大小（本 run 实测 `stream_sizes.csv`）**：`r06_intalpha` 与同 run 的 `r05_alpha` 每布局总字节完全相同：RGB24 9,745,306 B（9.290 bpp）、RGBA32 2,284,304 B（7.073 bpp）、I420 6,653,804 B（4.694 bpp）、YUVA420P 1,636,476 B（2.732 bpp）；`r06_core` 的 RGB24/I420 与之相同（canonical 头同为 32 B；流字节数相同≠整条流逐字节相同，头 magic/flags 字段不同）。上游：QOI RGB24 6,440,631 B（6.140 bpp）、RGBA32 515,474 B（1.596 bpp）；QOY I420 4,676,288 B（3.299 bpp）、YUVA420P 416,389 B（0.695 bpp）。本固定数据集上第 6 轮候选四布局码流均大于上游（约 1.51×/4.43×/1.42×/3.93×），属于码率限制。
- **与同 run 第 5 轮主实现对照（r06_intalpha/r05_alpha，按 round 配对比值中位数，2000 次 bootstrap，seed 20261229）**：RGB24 encode 0.980× [0.672, 1.453]、decode 1.088× [0.843, 1.283]；RGBA32 encode 1.010× [0.723, 1.343]、decode 1.052× [0.927, 1.511]；I420 encode 1.081× [0.669, 1.396]、decode 0.813× [0.582, 1.656]；YUVA420P encode 0.903× [0.773, 1.072]、decode **0.884× [0.774, 0.957]**。即两轮主实现速度在 RGB24/RGBA32 上差异在噪声内；I420 decode 第 6 轮中位偏低但 CI 很宽且轮间 0.58–1.66 波动，不能作稳定结论；YUVA420P decode 第 6 轮 5/5 轮低于第 5 轮（0.774–0.957×），两插件该布局 instr/B 同为 2.80、cycles/B 1.41→1.50；这是本次同 run 观察到的系统性差异，本组未做隔离消融，不能仅凭本测归因到合并几何 SIMD、canonical 头解析或代码生成。
- **可选实现 `r06_core`（-mavx2）与第 5 轮 `r05_geom`（-O2 SSE2 baseline）对照，仅作 ISA 变体参考，不与纯标量横比**：RGB24 encode 2.055× [1.400, 2.354]、decode 0.962× [0.912, 1.311]；I420 encode 0.859× [0.780, 1.152]、decode 0.989× [0.722, 1.035]（r06_core/r05_geom，同 run 配对 bootstrap）。`r06_core` 的 AVX2 显著改善 RGB24 encode，其余操作与 r05_geom 在噪声内或偏低。

### 第 6 轮限制与异常

- 本轮主实现 `r06_intalpha` 四布局全部通过（29/29 verify），但速度结论仅限本次固定 29 项、5 rounds×100 ms、同 run 配对；跨 host/负载不可外推。
- **噪声/CI**：`r06_intalpha` I420 decode CV 25.31%（相对上游 1.488× [1.056, 1.722]，5/5 轮但轮间 551.7–977.9 MB/s 波动大）、YUVA420P decode CV 24.43%；`upstream_qoy` I420 encode CV 27.36%。5 rounds 的 bootstrap CI 只反映本 run 内 round 抽样波动。
- **canonical 头版本**：`qn_int_decode.hpp` 通过相对路径 include `../integrate-core/qn_canonical.hpp`，本次编译取当前 HEAD 版本（sha256 `871ef0c8…a3102`，parse_header O(1)）；该轮历史报告中的旧 canonical 头（每次 parse 重算 expected_full_tags）开销不在本次结果中。
- **SIMD/ISA 口径**：`r06_intalpha` 仅 -O2（x86-64 基线 SSE2，无额外开关；解码 `unpack=SCALAR`）；`r06_core` 按文档默认 `-O2 -mavx2`，是 ISA/SIMD 变体，不与纯标量构建直接横比。
- **N/A 布局**：`r06_core` 仅 RGB24/I420（RGBA32/YUVA420P N/A）；`r06_intalpha` 的 NV12/NV12A 不在固定数据集和本次 ABI mask 内，未测；`decode_frame_auto` 未作为主路径使用（适配器用显式 layout 的 `decode_frame`，头字段一致性由实现校验）。
- **硬件计数**：可用（hw_requested=1/available=1，160/160 hw_ok=1），instr/B、cycles/B 非空；含计时循环内 free/计时开销。
- **环境**：共享 WSL2 主机，另有其他 agent 构建/计时（同锁串行），loadavg 1.68→1.85 非严格安静独占；无锁频/隔离。
