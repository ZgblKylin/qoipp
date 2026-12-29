# qoi-next 第 5 轮（alpha）benchmark 实测报告

- 生成时间（UTC）：2026-12-28T18:40:10Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds05-06`
- 轮次：5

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

### 第 5 轮（g3）label 映射与配置

- **label 映射**：`r05_alpha` = 第 5 轮主实现（alpha，四布局）；`r05_geom` = 第 5 轮可选实现（geometry，RGB24/I420 任意几何 SIMD）；`r06_intalpha` / `r06_core` = 第 6 轮实现，仅作为同一 run 的组内对照保留在表中，不属于第 5 轮；`upstream_qoi`（RGB24/RGBA32）与 `upstream_qoy`（I420/YUVA420P，布局端到端）为固定上游基线。
- **第 5 轮改动/范围**：`alpha/qn_alpha_encode.hpp` + `qn_alpha_decode.hpp`（namespace `qnalpha`）在 lean-hot 基础上补齐 RGBA32、YUVA420P（全分辨率 A；另支持 NV12/NV12A，未纳入本固定数据集），alpha=0 的 RGB24/I420 作为对照一并保留。`geometry/qn_geom_encode.hpp` + `qn_geom_decode.hpp`（namespace `qngeom`）是任意宽高 4:2:0 SIMD 泛化实现（RGB24/I420/NV12，alpha=0）。
- **主配置（`r05_alpha`）**：`policy = POLICY_2_4_5`（值 2，流 tier mask `0x0D`，即 `{2,4,5}`；该轮主推/benchmark 热配置）；`unpack = UNPACK_SCALAR`（值 0）；无字典（lean 子集）、LEFT 预测、16 样本块、32 B 头；`decode_frame`/`encode_frame` 的 layout 参数为该实现的 0=RGB24/1=I420/3=RGBA32/4=YUVA420P（适配器把 ABI 0/1/2/3 映射为 0/3/1/4）。
- **可选配置（`r05_geom`）**：`policy = POLICY_2_4_5`（mask `0x0D`）；`unpack = UNPACK_SCALAR`；无字典、alpha=0。
- **支持布局与 mask**：`r05_alpha` 支持 RGB24/RGBA32/I420/YUVA420P，mask=`0xFF`（编解码对称）；`r05_geom` 支持 RGB24/I420，mask=`0x55`，RGBA32/YUVA420P 为 N/A（alpha=0 实现）。
- **编译（-O2，C++14，无 -march=native；适配器/构建脚本：`research/qoi-next/bench-rounds/adapters/round05/r05_alpha.cpp`、`r05_geom.cpp`、`build.sh`，产物在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g3/plugins/`）**：
  - `g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha -o .../r05_alpha.so research/qoi-next/bench-rounds/adapters/round05/r05_alpha.cpp`
  - `g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/geometry -o .../r05_geom.so research/qoi-next/bench-rounds/adapters/round05/r05_geom.cpp`
- **SIMD 口径**：两者都只加 `-O2`，未加 `-march=native`/`-mavx2`/`-msse3`；x86-64 基线自带 SSE2，alpha 头内的 `QNL_HAVE_SSE2=1` 分支（编码 emission 与 SIMD 解包内核）会编译进二进制；本测按任务要求解码用 `unpack=SCALAR`。`r05_geom` 本身就是任意几何 SSE2 SIMD 实现；因此 `r05_alpha`/`r05_geom` 不是纯标量构建，与纯标量版本不能混用口径。
- **API 口径**：public 整图 API；适配器在计时调用内用 `malloc` 分配输出（编码用该实现的 `encode_bound`，解码按头/尺寸算 raw 字节），`qnb_free = free`；不使用调用方预分配缓冲，不改 codec 源码。
- **验证**：本 run 的 `verify.csv` 共 **117 行全部 status=ok**（encode_ok=decode_ok=roundtrip_ok=1，每项 encode→decode→memcmp 回环，含 29 项固定数据集）：`r05_alpha` 29 行（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）、`r05_geom` 15 行（RGB24 7、I420 8）；同 run 的 `r06_intalpha` 29、`r06_core` 15、`upstream_qoi` 14、`upstream_qoy` 15 也全部通过。`stream_sizes.csv` 117 行；计时前 driver 对 29 个 raw 做存在性/字节数/SHA-256 校验。
- **实测日期/环境**：2026-12-29 02:38:04–02:38:27 +08:00（UTC 2026-12-28T18:38:04Z–18:38:27Z）；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname=Desktop-ZgblKylin，Intel Core i9-9900K @3.60GHz，nproc=16，计时 pin CPU6；gcc/g++ 16.2.1 20260810、glibc 2.44、Python 3.14.10；driver 构建时间 Dec 29 2026 02:27:56。run_before/run_after loadavg=1.68→1.85；`flock -x` 串行 + CPU6。
- **运行方式**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh <results/rounds05-06> "upstream_qoi=..." "upstream_qoy=..." "r05_alpha=..." "r05_geom=..." "r06_intalpha=..." "r06_core=..."`；driver 记录 32 jobs × 5 rounds = 160 samples，`hw_ok_samples=160`（硬件计数 requested=1/available=1，instr/B、cycles/B 全部可用）；固定 29 项/64,503,286 raw 字节（RGB24 7/25,176,552；RGBA32 7/10,335,248；I420 8/17,011,956；YUVA420P 7/11,979,530）。

### 第 5 轮结果摘要（同一 run，median MB/s；相对 upstream 为按 round 配对倍率中位数，95% CI 为 round 级 bootstrap）

| 布局 | 操作 | r05_alpha median | r05_alpha 相对 upstream | r05_geom median | r05_geom 相对 upstream | upstream median |
|---|---|---:|---|---:|---|---:|
| RGB24 | encode | 1166.55 | 2.804× [2.383, 3.203]，5/5 | 1013.01 | 2.324× [1.680, 2.975]，5/5 | 409.26 (upstream_qoi) |
| RGB24 | decode | 827.87 | 1.464× [1.112, 2.083]，5/5 | 796.71 | 1.413× [0.915, 1.813]，4/5 | 562.54 (upstream_qoi) |
| RGBA32 | encode | 3335.82 | 3.451× [2.642, 4.016]，5/5 | N/A | — | 923.45 (upstream_qoi) |
| RGBA32 | decode | 3278.48 | 1.835× [1.349, 2.023]，5/5 | N/A | — | 1908.03 (upstream_qoi) |
| I420 | encode | 1213.02 | 3.332× [2.112, 6.004]，5/5 | 1238.45 | 3.678× [2.703, 5.052]，5/5 | 425.89 (upstream_qoy) |
| I420 | decode | 888.35 | 1.740× [0.898, 2.125]，4/5 | 750.79 | 1.709× [1.302, 1.727]，5/5 | 505.00 (upstream_qoy) |
| YUVA420P | encode | 3081.51 | 4.621× [3.837, 5.012]，5/5 | N/A | — | 714.96 (upstream_qoy) |
| YUVA420P | decode | 2937.57 | 3.396× [3.077, 4.559]，5/5 | N/A | — | 812.24 (upstream_qoy) |

- **码流大小（本 run 实测 `stream_sizes.csv`）**：`r05_alpha` 与同 run 的 `r06_intalpha` 每布局总字节完全相同：RGB24 9,745,306 B（9.290 bpp）、RGBA32 2,284,304 B（7.073 bpp）、I420 6,653,804 B（4.694 bpp）、YUVA420P 1,636,476 B（2.732 bpp）；`r05_geom` 的 RGB24/I420 与之相同。上游：QOI RGB24 6,440,631 B（6.140 bpp）、RGBA32 515,474 B（1.596 bpp）；QOY I420 4,676,288 B（3.299 bpp）、YUVA420P 416,389 B（0.695 bpp）。**本固定数据集上第 5 轮候选四个布局的码流均大于上游**（分别为上游的约 1.51×/4.43×/1.42×/3.93×），属于码率限制，与本次速度测量分开看。
- **与同 run 第 6 轮主实现对照（r06_intalpha/r05_alpha，按 round 配对比值中位数，2000 次 bootstrap，seed 20261229）**：RGB24 encode 0.980× [0.672, 1.453]、decode 1.088× [0.843, 1.283]；RGBA32 encode 1.010× [0.723, 1.343]、decode 1.052× [0.927, 1.511]；I420 encode 1.081× [0.669, 1.396]、decode 0.813× [0.582, 1.656]；YUVA420P encode 0.903× [0.773, 1.072]、decode **0.884× [0.774, 0.957]**。即除 YUVA420P 解码外，两轮主实现差异多数落在噪声内；YUVA420P 解码第 6 轮在本 run 5/5 轮均低于第 5 轮（每轮 0.774–0.957 倍），且两插件该布局 instr/B 同为 2.80、cycles/B 1.41→1.50；这是本次同 run 观察到的系统性差异，具体归因（合并的通用几何 SIMD 路径、canonical 头解析、代码生成差异）未在本组做隔离消融，不能仅凭本测下因果结论。
- **可选实现对照（非纯标量横比）**：`r05_geom`（-O2，SSE2 baseline）vs `r06_core`（按 integrate-core 文档默认 -O2 **-mavx2** 构建，属 ISA/SIMD 变体）：RGB24 encode 2.055× [1.400, 2.354]、decode 0.962× [0.912, 1.311]；I420 encode 0.859× [0.780, 1.152]、decode 0.989× [0.722, 1.035]。`r06_core` 的 AVX2 只显著改善 RGB24 encode；因编译口径不同，不与纯标量构建直接横比。

### 第 5 轮限制与异常

- 本轮主实现 `r05_alpha` 四布局全部通过（29/29 verify），但速度优越性只在本次固定 29 项、5 rounds×100 ms、同 run 配对下成立；跨 host/负载不可外推。
- **噪声/CI**：`r05_alpha` I420 decode CV 28.01%，相对上游 CI [0.898, 2.125] 跨 1（4/5 轮更快），其绝对 median 888.35 应视为高噪声估计；`r05_geom` RGB24 decode CI [0.915, 1.813] 也跨 1（4/5 轮更快）；`upstream_qoy` I420 encode CV 27.36%。其余主表项 CI 不跨 1，但 5 rounds 的 bootstrap CI 仅反映本 run 内 round 抽样波动。
- **SIMD 口径**：`r05_alpha` 解码按要求 `unpack=SCALAR`，但编码器/解码头在 x86-64 基线 SSE2 下默认编译并执行 SSE2 分支（`QNL_HAVE_SSE2=1`）；`r05_geom` 是任意几何 SSE2 SIMD 实现。两者均未用 -march=native/-mavx2/-msse3，因此不能标称为“纯标量”；如需纯标量口径需另建 `-DQN_LEAN_NO_SIMD`/`-DQN_GEOM_FORCE_GENERAL` 等变体（本组未建）。
- **N/A 布局**：`r05_geom` 仅暴露 RGB24/I420（RGBA32/YUVA420P N/A）；`r05_alpha` 的 NV12/NV12A 虽已实现但不在固定 29 项数据集和本次 ABI mask 内，未测。
- **硬件计数**：可用（hw_requested=1/available=1，160/160 hw_ok=1），instr/B、cycles/B 非空；计数含计时循环内 free/计时开销，非严格 IPC 分析。
- **环境**：共享 WSL2 主机，另有其他 agent 构建/计时（同锁串行），loadavg 1.68→1.85 非严格安静独占；无锁频/隔离。
