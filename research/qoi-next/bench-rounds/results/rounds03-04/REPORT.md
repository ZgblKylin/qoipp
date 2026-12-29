# qoi-next 第 3–4 轮 benchmark 实测报告（整组）

- 生成时间（UTC）：2026-12-28T18:42:41Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds03-04`
- 轮次：03-04

## 结论摘要

- **RGB24**：r03_lean encode 3.076×（95% CI 2.912–3.357，5/5 轮更快）；r03_lean_simd encode 3.189×（95% CI 2.874–3.456，5/5 轮更快）；r04_leanhot encode 3.096×（95% CI 2.934–3.335，5/5 轮更快）；r04_leanhot_simd encode 3.116×（95% CI 2.915–3.345，5/5 轮更快）；r03_lean decode 1.544×（95% CI 1.418–1.581，5/5 轮更快）；r03_lean_simd decode 1.929×（95% CI 1.855–2.076，5/5 轮更快）；r04_leanhot decode 1.459×（95% CI 1.355–1.614，5/5 轮更快）；r04_leanhot_simd decode 2.729×（95% CI 2.694–2.838，5/5 轮更快）。
- **RGBA32**：无可用 upstream 配对结果。
- **I420**：r03_lean encode 3.473×（95% CI 3.269–3.687，5/5 轮更快）；r03_lean_simd encode 3.260×（95% CI 3.076–3.926，5/5 轮更快）；r03_shared encode 1.497×（95% CI 1.409–1.573，5/5 轮更快）；r03_shared_simd encode 1.555×（95% CI 1.436–1.644，5/5 轮更快）；r04_leanhot encode 3.522×（95% CI 2.963–3.775，5/5 轮更快）；r04_leanhot_simd encode 3.455×（95% CI 3.129–3.649，5/5 轮更快）；r04_hybrid encode 1.147×（95% CI 1.111–1.278，5/5 轮更快）；r04_hybrid_simd encode 1.152×（95% CI 1.125–1.231，5/5 轮更快）；r04_dict encode 4.692×（95% CI 3.738–5.137，5/5 轮更快）；r04_dict_none encode 7.140×（95% CI 6.855–7.358，5/5 轮更快）；r03_lean decode 1.595×（95% CI 1.574–1.782，5/5 轮更快）；r03_lean_simd decode 2.850×（95% CI 2.545–3.373，5/5 轮更快）；r03_shared decode 2.360×（95% CI 2.295–2.634，5/5 轮更快）；r03_shared_simd decode 4.981×（95% CI 4.778–5.106，5/5 轮更快）；r04_leanhot decode 1.849×（95% CI 1.631–2.134，5/5 轮更快）；r04_leanhot_simd decode 4.212×（95% CI 3.731–4.363，5/5 轮更快）；r04_hybrid decode 1.645×（95% CI 1.477–1.721，5/5 轮更快）；r04_hybrid_simd decode 3.008×（95% CI 2.541–3.185，5/5 轮更快）；r04_dict decode 2.579×（95% CI 2.220–2.859，5/5 轮更快）；r04_dict_none decode 3.090×（95% CI 2.817–3.374，5/5 轮更快）。
- **YUVA420P**：无可用 upstream 配对结果。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:39:21Z。
- 运行前快照：time_utc=2026-12-28T18:39:19Z，loadavg=1.31 1.68 1.15 1/719 397258（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:39:44Z，loadavg=1.26 1.64 1.15 1/715 397314（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r03_lean | lean-tiers | 0x55 | research/qoi-next/lean-tiers/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SCALAR; RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r03_lean_simd | lean-tiers-simd | 0x55 | research/qoi-next/lean-tiers/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SIMD (supplemental); RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r03_shared | shared-tag | 0x44 | research/qoi-next/shared-tag/qn_shared_{encode,decode}.hpp; mode=MODE_SHARED (shared6, slice_rows=0); decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |
| r03_shared_simd | shared-tag-simd | 0x44 | research/qoi-next/shared-tag/qn_shared_{encode,decode}.hpp; mode=MODE_SHARED (shared6, slice_rows=0); decode unpack=SIMD (supplemental); I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |
| r04_leanhot | lean-hot | 0x55 | research/qoi-next/lean-hot/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SCALAR; RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r04_leanhot_simd | lean-hot-simd | 0x55 | research/qoi-next/lean-hot/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SIMD (supplemental; hot loop inline); RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r04_hybrid | shared-hybrid | 0x44 | research/qoi-next/shared-hybrid/qn_hybrid_{encode,decode}.hpp; mode=MODE_SHARED245 (mask 0x0D, grouped N=6, no groupraw, slice_rows=0); decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |
| r04_hybrid_simd | shared-hybrid-simd | 0x44 | research/qoi-next/shared-hybrid/qn_hybrid_{encode,decode}.hpp; mode=MODE_SHARED245 (mask 0x0D, grouped N=6, no groupraw, slice_rows=0); decode unpack=SIMD (supplemental); I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |
| r04_dict | dict-opt | 0x44 | research/qoi-next/dict-opt/qn_do_{encode,decode,hash}.hpp; dict=DICT_DIRECT_FAST (flags 0x805), fifo_lookup=FIFO_LINEAR, stats=nullptr, simd=true; decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |
| r04_dict_none | dict-opt-none | 0x44 | research/qoi-next/dict-opt/qn_do_{encode,decode,hash}.hpp; dict=DICT_NONE (flags 4), stats=nullptr, simd=true; decode unpack=SCALAR; I420; RGB24/RGBA32/YUVA420P N/A; encode_i420/decode_i420 |

## 验证结果

- `verify.csv`：137 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：137 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 425.90 | 基线 | — | — | 16.76 | 9.64 | 6.140 | 3.59 |
| r03_lean | 1331.25 | 3.076× | [2.912, 3.357] | 5/5 | 7.64 | 3.12 | 9.290 | 4.85 |
| r03_lean_simd | 1394.97 | 3.189× | [2.874, 3.456] | 5/5 | 7.64 | 2.96 | 9.290 | 5.50 |
| r04_leanhot | 1318.69 | 3.096× | [2.934, 3.335] | 5/5 | 7.64 | 3.11 | 9.290 | 8.65 |
| r04_leanhot_simd | 1343.56 | 3.116× | [2.915, 3.345] | 5/5 | 7.64 | 3.10 | 9.290 | 4.46 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 629.96 | 基线 | — | — | 10.70 | 6.62 | 6.140 | 4.57 |
| r03_lean | 921.67 | 1.544× | [1.418, 1.581] | 5/5 | 12.17 | 4.53 | 9.290 | 3.33 |
| r03_lean_simd | 1210.65 | 1.929× | [1.855, 2.076] | 5/5 | 9.01 | 3.44 | 9.290 | 6.49 |
| r04_leanhot | 924.99 | 1.459× | [1.355, 1.614] | 5/5 | 12.17 | 4.50 | 9.290 | 3.81 |
| r04_leanhot_simd | 1716.30 | 2.729× | [2.694, 2.838] | 5/5 | 6.67 | 2.45 | 9.290 | 4.69 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 985.23 | 基线 | — | — | 8.19 | 4.18 | 1.596 | 2.30 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1841.51 | 基线 | — | — | 4.33 | 2.20 | 1.596 | 7.21 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 407.96 | 基线 | — | — | 19.72 | 10.13 | 3.299 | 3.41 |
| r03_lean | 1421.96 | 3.473× | [3.269, 3.687] | 5/5 | 5.50 | 2.88 | 4.694 | 4.01 |
| r03_lean_simd | 1342.31 | 3.260× | [3.076, 3.926] | 5/5 | 5.50 | 2.99 | 4.694 | 8.79 |
| r03_shared | 610.52 | 1.497× | [1.409, 1.573] | 5/5 | 10.48 | 6.79 | 5.137 | 2.17 |
| r03_shared_simd | 638.95 | 1.555× | [1.436, 1.644] | 5/5 | 10.48 | 6.47 | 5.137 | 6.86 |
| r04_leanhot | 1451.68 | 3.522× | [2.963, 3.775] | 5/5 | 5.50 | 2.85 | 4.694 | 8.02 |
| r04_leanhot_simd | 1429.86 | 3.455× | [3.129, 3.649] | 5/5 | 5.50 | 2.86 | 4.694 | 5.22 |
| r04_hybrid | 467.89 | 1.147× | [1.111, 1.278] | 5/5 | 12.32 | 8.85 | 4.807 | 3.42 |
| r04_hybrid_simd | 467.30 | 1.152× | [1.125, 1.231] | 5/5 | 12.32 | 8.84 | 4.807 | 3.15 |
| r04_dict | 1884.18 | 4.692× | [3.738, 5.137] | 5/5 | 3.80 | 2.14 | 4.828 | 10.91 |
| r04_dict_none | 2967.14 | 7.140× | [6.855, 7.358] | 5/5 | 2.07 | 1.40 | 5.023 | 4.72 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 495.77 | 基线 | — | — | 15.75 | 8.35 | 3.299 | 4.10 |
| r03_lean | 819.56 | 1.595× | [1.574, 1.782] | 5/5 | 11.49 | 5.05 | 4.694 | 3.18 |
| r03_lean_simd | 1431.04 | 2.850× | [2.545, 3.373] | 5/5 | 6.09 | 2.84 | 4.694 | 8.00 |
| r03_shared | 1185.11 | 2.360× | [2.295, 2.634] | 5/5 | 8.57 | 3.54 | 5.137 | 5.90 |
| r03_shared_simd | 2469.18 | 4.981× | [4.778, 5.106] | 5/5 | 3.32 | 1.68 | 5.137 | 5.08 |
| r04_leanhot | 907.46 | 1.849× | [1.631, 2.134] | 5/5 | 10.27 | 4.56 | 4.694 | 7.06 |
| r04_leanhot_simd | 1969.76 | 4.212× | [3.731, 4.363] | 5/5 | 4.01 | 2.06 | 4.694 | 7.42 |
| r04_hybrid | 800.96 | 1.645× | [1.477, 1.721] | 5/5 | 11.67 | 5.19 | 4.807 | 3.94 |
| r04_hybrid_simd | 1482.30 | 3.008× | [2.541, 3.185] | 5/5 | 5.92 | 2.81 | 4.807 | 5.93 |
| r04_dict | 1230.17 | 2.579× | [2.220, 2.859] | 5/5 | 7.09 | 3.37 | 4.828 | 6.82 |
| r04_dict_none | 1505.26 | 3.090× | [2.817, 3.374] | 5/5 | 6.60 | 2.68 | 5.023 | 8.68 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 762.93 | 基线 | — | — | 12.26 | 5.31 | 0.695 | 9.45 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 804.25 | 基线 | — | — | 8.12 | 5.08 | 0.695 | 8.84 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r03_lean | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r03_lean_simd | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r04_leanhot | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r04_leanhot_simd | 7 | 25176552 | 9745306 | 9.290 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r03_lean | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r03_lean_simd | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r03_shared | 8 | 17011956 | 7282146 | 5.137 |
| I420 | r03_shared_simd | 8 | 17011956 | 7282146 | 5.137 |
| I420 | r04_leanhot | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r04_leanhot_simd | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r04_hybrid | 8 | 17011956 | 6815340 | 4.807 |
| I420 | r04_hybrid_simd | 8 | 17011956 | 6815340 | 4.807 |
| I420 | r04_dict | 8 | 17011956 | 6843822 | 4.828 |
| I420 | r04_dict_none | 8 | 17011956 | 7120610 | 5.023 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |

## 与上游差距

- RGB24 encode：r03_lean 相对 upstream_qoi 中位倍率 3.076×（95% CI 2.912–3.357；5/5 轮中插件更快，整体更快）；插件 median 1331.25 MB/s，upstream median 425.90 MB/s。
- RGB24 encode：r03_lean_simd 相对 upstream_qoi 中位倍率 3.189×（95% CI 2.874–3.456；5/5 轮中插件更快，整体更快）；插件 median 1394.97 MB/s，upstream median 425.90 MB/s。
- RGB24 encode：r04_leanhot 相对 upstream_qoi 中位倍率 3.096×（95% CI 2.934–3.335；5/5 轮中插件更快，整体更快）；插件 median 1318.69 MB/s，upstream median 425.90 MB/s。
- RGB24 encode：r04_leanhot_simd 相对 upstream_qoi 中位倍率 3.116×（95% CI 2.915–3.345；5/5 轮中插件更快，整体更快）；插件 median 1343.56 MB/s，upstream median 425.90 MB/s。
- RGB24 decode：r03_lean 相对 upstream_qoi 中位倍率 1.544×（95% CI 1.418–1.581；5/5 轮中插件更快，整体更快）；插件 median 921.67 MB/s，upstream median 629.96 MB/s。
- RGB24 decode：r03_lean_simd 相对 upstream_qoi 中位倍率 1.929×（95% CI 1.855–2.076；5/5 轮中插件更快，整体更快）；插件 median 1210.65 MB/s，upstream median 629.96 MB/s。
- RGB24 decode：r04_leanhot 相对 upstream_qoi 中位倍率 1.459×（95% CI 1.355–1.614；5/5 轮中插件更快，整体更快）；插件 median 924.99 MB/s，upstream median 629.96 MB/s。
- RGB24 decode：r04_leanhot_simd 相对 upstream_qoi 中位倍率 2.729×（95% CI 2.694–2.838；5/5 轮中插件更快，整体更快）；插件 median 1716.30 MB/s，upstream median 629.96 MB/s。
- I420 encode：r03_lean 相对 upstream_qoy 中位倍率 3.473×（95% CI 3.269–3.687；5/5 轮中插件更快，整体更快）；插件 median 1421.96 MB/s，upstream median 407.96 MB/s。
- I420 encode：r03_lean_simd 相对 upstream_qoy 中位倍率 3.260×（95% CI 3.076–3.926；5/5 轮中插件更快，整体更快）；插件 median 1342.31 MB/s，upstream median 407.96 MB/s。
- I420 encode：r03_shared 相对 upstream_qoy 中位倍率 1.497×（95% CI 1.409–1.573；5/5 轮中插件更快，整体更快）；插件 median 610.52 MB/s，upstream median 407.96 MB/s。
- I420 encode：r03_shared_simd 相对 upstream_qoy 中位倍率 1.555×（95% CI 1.436–1.644；5/5 轮中插件更快，整体更快）；插件 median 638.95 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_leanhot 相对 upstream_qoy 中位倍率 3.522×（95% CI 2.963–3.775；5/5 轮中插件更快，整体更快）；插件 median 1451.68 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_leanhot_simd 相对 upstream_qoy 中位倍率 3.455×（95% CI 3.129–3.649；5/5 轮中插件更快，整体更快）；插件 median 1429.86 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_hybrid 相对 upstream_qoy 中位倍率 1.147×（95% CI 1.111–1.278；5/5 轮中插件更快，整体更快）；插件 median 467.89 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_hybrid_simd 相对 upstream_qoy 中位倍率 1.152×（95% CI 1.125–1.231；5/5 轮中插件更快，整体更快）；插件 median 467.30 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_dict 相对 upstream_qoy 中位倍率 4.692×（95% CI 3.738–5.137；5/5 轮中插件更快，整体更快）；插件 median 1884.18 MB/s，upstream median 407.96 MB/s。
- I420 encode：r04_dict_none 相对 upstream_qoy 中位倍率 7.140×（95% CI 6.855–7.358；5/5 轮中插件更快，整体更快）；插件 median 2967.14 MB/s，upstream median 407.96 MB/s。
- I420 decode：r03_lean 相对 upstream_qoy 中位倍率 1.595×（95% CI 1.574–1.782；5/5 轮中插件更快，整体更快）；插件 median 819.56 MB/s，upstream median 495.77 MB/s。
- I420 decode：r03_lean_simd 相对 upstream_qoy 中位倍率 2.850×（95% CI 2.545–3.373；5/5 轮中插件更快，整体更快）；插件 median 1431.04 MB/s，upstream median 495.77 MB/s。
- I420 decode：r03_shared 相对 upstream_qoy 中位倍率 2.360×（95% CI 2.295–2.634；5/5 轮中插件更快，整体更快）；插件 median 1185.11 MB/s，upstream median 495.77 MB/s。
- I420 decode：r03_shared_simd 相对 upstream_qoy 中位倍率 4.981×（95% CI 4.778–5.106；5/5 轮中插件更快，整体更快）；插件 median 2469.18 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_leanhot 相对 upstream_qoy 中位倍率 1.849×（95% CI 1.631–2.134；5/5 轮中插件更快，整体更快）；插件 median 907.46 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_leanhot_simd 相对 upstream_qoy 中位倍率 4.212×（95% CI 3.731–4.363；5/5 轮中插件更快，整体更快）；插件 median 1969.76 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_hybrid 相对 upstream_qoy 中位倍率 1.645×（95% CI 1.477–1.721；5/5 轮中插件更快，整体更快）；插件 median 800.96 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_hybrid_simd 相对 upstream_qoy 中位倍率 3.008×（95% CI 2.541–3.185；5/5 轮中插件更快，整体更快）；插件 median 1482.30 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_dict 相对 upstream_qoy 中位倍率 2.579×（95% CI 2.220–2.859；5/5 轮中插件更快，整体更快）；插件 median 1230.17 MB/s，upstream median 495.77 MB/s。
- I420 decode：r04_dict_none 相对 upstream_qoy 中位倍率 3.090×（95% CI 2.817–3.374；5/5 轮中插件更快，整体更快）；插件 median 1505.26 MB/s，upstream median 495.77 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

# 第 3–4 轮整组实测备注（tree=tree-90b8507697b30dc6 / task g2）

- 结果目录：`research/qoi-next/bench-rounds/results/rounds03-04/`（第 3、4 轮同一次 run）
- 实测时间：2026-12-29 02:39 CST（UTC 2026-12-28T18:39:19Z → 18:39:44Z）
- 本报告由 `template/analyze.py --result-dir research/qoi-next/bench-rounds/results/rounds03-04 --round 03-04` 生成（整组表格）；逐轮报告见 `reports/round03.md`、`reports/round04.md`，逐轮备注见 `reports/round03-notes.md`、`reports/round04-notes.md`。

## label / 轮次 / 实现 / 配置

| label | 轮次 | 实现（源目录） | 角色 | 配置 | 支持布局 |
|---|---|---|---|---|---|
| upstream_qoi | 上游 | third_party/qoi.h | 基线 | RGB24/RGBA32，sRGB(0)，per-call malloc | RGB24/RGBA32 |
| upstream_qoy | 上游 | third_party/qoy.h | 基线 | I420/YUVA420P，QOY_FORMAT_YCBCR420A，layout e2e | I420/YUVA420P |
| r03_lean | 3 | lean-tiers | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR | RGB24/I420（RGBA32/YUVA N/A） |
| r03_lean_simd | 3 | lean-tiers | 补充变体 | 同源，decode unpack=SIMD | RGB24/I420 |
| r03_shared | 3 | shared-tag | 主实现（可选优先） | mode=MODE_SHARED，slice_rows=0，decode unpack=SCALAR | I420（其余 N/A） |
| r03_shared_simd | 3 | shared-tag | 补充变体 | 同源，decode unpack=SIMD | I420 |
| r04_leanhot | 4 | lean-hot | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR | RGB24/I420（RGBA32/YUVA N/A） |
| r04_leanhot_simd | 4 | lean-hot | 补充变体 | 同源，decode unpack=SIMD | RGB24/I420 |
| r04_hybrid | 4 | shared-hybrid | 主实现（可选） | mode=MODE_SHARED245，slice_rows=0，decode unpack=SCALAR | I420（其余 N/A） |
| r04_hybrid_simd | 4 | shared-hybrid | 补充变体 | 同源，decode unpack=SIMD | I420 |
| r04_dict | 4 | dict-opt | 主实现（可选） | dict=DICT_DIRECT_FAST，fifo_lookup=FIFO_LINEAR，simd=true，decode unpack=SCALAR | I420（其余 N/A） |
| r04_dict_none | 4 | dict-opt | 补充配置 | dict=DICT_NONE，其余同上 | I420 |

- 适配器：`research/qoi-next/bench-rounds/adapters/round03/{adapter_lean_tiers,adapter_shared_tag}.cpp`、`adapters/round04/{adapter_lean_hot,adapter_shared_hybrid,adapter_dict_opt}.cpp`；每个实现独立 TU、独立 .so；构建脚本 `adapters/round03/build.sh`、`adapters/round04/build.sh`，产物在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g2/plugins/`。
- 编译：`g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -I research/qoi-next/bench-rounds/template -I <实现目录>`；补充变体仅加 `-DQNB_LEAN_UNPACK=1` / `-DQNB_SHARED_UNPACK=1` / `-DQNB_HYBRID_UNPACK=1` / `-DQNB_DICT_NONE=1`。未加 `-march=native`、未加 `-mavx2/-mssse3`、未加 `-DNDEBUG`。C++14 为头文件要求。
- **SIMD 口径**：x86-64 基线 `__SSE2__` 被 gcc 预定义，编码器与 `unpack=SIMD` 解码会编译 SSE2 路径；本 run 不是纯标量构建（无额外 ISA 开关）。主 label 的 decode 按任务要求用 `UNPACK_SCALAR`；`*_simd` 补充 label 用 `UNPACK_SIMD`，用于呈现各轮自身基准的 SIMD 解码路径（尤其 lean-hot 的改动只在 SIMD 路径）。

## 环境、验证与数据

- 主机：Desktop-ZgblKylin，WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，CPU Intel Core i9-9900K @ 3.60GHz，nproc=16；g++/gcc（GCC）16.2.1 20260810；Python 3.14.10；driver 构建于 2026-12-29 02:27:56（compiler 16.2.1）。
- 计时：标准配置 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，`run_bench.sh` 的 `flock` 串行 + CPU6（`taskset -c 6` 与 driver `sched_setaffinity`）；`run_before` loadavg `1.31 1.68 1.15`，`run_after` `1.26 1.64 1.15`（共享宿主，其他 agent 同时作业）。
- 数据集：固定 29 项全覆盖（RGB24 7、RGBA32 7、I420 8、YUVA420P 7；raw 共 64,503,286 B），`check_manifest.py` 通过。
- 验证：`verify.csv` 137 行数据全部 `status=ok`（0 失败，encode/decode/memcmp 回环通过）；`stream_sizes.csv` 137 行；`raw_samples.csv` 180 行（36 jobs × 5 rounds）；`hw_requested=1`、`hw_available=1`、180/180 `hw_ok=1`。
- 结果目录还包含 `env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json`、`summary.csv`、`REPORT.md`。

## 整组结果速览（median MB/s、相对同 run upstream 配对倍率、bpp）

| label | 轮次 | 布局 | enc MB/s | enc×upstream | dec MB/s | dec×upstream | bpp |
|---|---|---|---:|---:|---:|---:|---:|
| r03_lean | 3 | RGB24 | 1331.25 | 3.076× | 921.67 | 1.544× | 9.2898 |
| r03_lean_simd | 3 | RGB24 | 1394.97 | 3.189× | 1210.65 | 1.929× | 9.2898 |
| r04_leanhot | 4 | RGB24 | 1318.69 | 3.096× | 924.99 | 1.459× | 9.2898 |
| r04_leanhot_simd | 4 | RGB24 | 1343.56 | 3.116× | 1716.30 | 2.729× | 9.2898 |
| r03_lean | 3 | I420 | 1421.96 | 3.473× | 819.56 | 1.595× | 4.6935 |
| r03_lean_simd | 3 | I420 | 1342.31 | 3.260× | 1431.04 | 2.850× | 4.6935 |
| r03_shared | 3 | I420 | 610.52 | 1.497× | 1185.11 | 2.360× | 5.1367 |
| r03_shared_simd | 3 | I420 | 638.95 | 1.555× | 2469.18 | 4.981× | 5.1367 |
| r04_leanhot | 4 | I420 | 1451.68 | 3.522× | 907.46 | 1.849× | 4.6935 |
| r04_leanhot_simd | 4 | I420 | 1429.86 | 3.455× | 1969.76 | 4.212× | 4.6935 |
| r04_hybrid | 4 | I420 | 467.89 | 1.147× | 800.96 | 1.645× | 4.8074 |
| r04_hybrid_simd | 4 | I420 | 467.30 | 1.152× | 1482.30 | 3.008× | 4.8074 |
| r04_dict | 4 | I420 | 1884.18 | 4.692× | 1230.17 | 2.579× | 4.8275 |
| r04_dict_none | 4 | I420 | 2967.14 | 7.140× | 1505.26 | 3.090× | 5.0227 |

基线：upstream_qoi RGB24 enc/dec 425.90/629.96 MB/s（bpp 6.1396），RGBA32 985.23/1841.51 MB/s；upstream_qoy I420 enc/dec 407.96/495.77 MB/s（bpp 3.2986），YUVA420P 762.93/804.25 MB/s。所有本组 label 在其支持布局的 enc/dec 均 5/5 轮快于对应 upstream（详见报告主表 CI）；但码流 bpp 均大于 upstream（lean RGB +3.15 bpp、I420 +1.39 bpp；shared I420 +1.84 bpp；hybrid I420 +1.51 bpp；dict DIRECT_FAST +1.53 bpp、NONE +1.72 bpp）。

## 组内轮次对比点（同 run 按 round 配对，5 轮 MB/s 倍率中位/范围）

| 对比 | 布局/操作 | 配对倍率 | 结论 |
|---|---|---|---|
| r04_leanhot / r03_lean（SCALAR 主口径） | RGB24 enc / dec | 1.034×（0.874–1.080）/ 1.006×（0.878–1.024） | 编码器逐字节相同；SCALAR 解码源码相同；噪声范围，无回退 |
| r04_leanhot / r03_lean（SCALAR 主口径） | I420 enc / dec | 1.014×（0.889–1.024）/ 1.068×（1.027–1.211） | 编码器相同；SCALAR 解码 5/5 略快、幅度小（源码路径未变，instr/B 11.49→10.27），归因于代码布局/噪声层面，不当作 hot-loop 收益 |
| r04_leanhot_simd / r03_lean_simd | RGB24 dec / I420 dec | 1.397×（1.315–1.510）/ 1.390×（1.223–1.655） | 第 4 轮 lean-hot 的 SIMD 热循环内联/RUN/RAW 内联真实收益，5/5 轮更快；编码器相同（0.987×/1.060×，噪声） |
| r04_hybrid / r03_shared | I420 enc / dec（SCALAR） | 0.786×（0.746–0.821）/ 0.658×（0.625–0.746） | hybrid 更慢；instr/B enc 10.48→12.32、dec 8.57→11.67；码流 5.1367→4.8074 bpp（−6.41%） |
| r04_hybrid_simd / r03_shared_simd | I420 enc / dec（SIMD） | 0.731×（0.719–0.814）/ 0.618×（0.515–0.632） | SIMD 对照同样更慢；dec instr/B 3.32→5.92；码流 −6.41% |
| r04_dict / r04_dict_none | I420 enc / dec | 0.659×（0.523–0.702）/ 0.796×（0.761–1.015） | DIRECT_FAST 比 NONE 慢；码流 5.0227→4.8275 bpp（−3.89%） |
| r04_dict / r03_shared | I420 enc / dec | 3.088×（2.653–3.433）/ 0.997×（0.968–1.240） | dict-opt DIRECT_FAST 编码明显更快；decode 与 shared-tag SCALAR 相当 |
| r04_dict_none / r03_shared | I420 enc / dec | 4.917×（4.402–5.067）/ 1.271×（1.184–1.361） | dict-opt NONE 编码/解码都更快；码流 5.0227 vs 5.1367 bpp |
| r04_hybrid / r03_lean | I420 enc / dec | 0.333×（0.318–0.352）/ 0.976×（0.923–1.058） | hybrid 编码约为 lean 的 1/3（instr/B 5.50→12.32），解码相当；码流 hybrid 比 lean 大 161,536 B（+2.43%） |
| r04_dict / r03_lean | I420 enc / dec | 1.325×（1.122–1.572）/ 1.475×（1.398–1.706） | dict-opt DIRECT_FAST 相对 lean 编码/解码更快，码流 4.8275 vs 4.6935 bpp（+2.86%） |
| r04_dict_none / r03_lean | I420 enc / dec | 2.049×（1.889–2.251）/ 1.837×（1.598–2.144） | dict-opt NONE 相对 lean 编码/解码更快，码流 5.0227 vs 4.6935 bpp（+7.02%） |
| r04_hybrid_simd / r03_lean_simd | I420 enc / dec | 0.353×（0.314–0.368）/ 0.971×（0.944–1.208） | SIMD 对照；hybrid 编码慢约 2.8×、解码持平 |

（组内结论以同 run 配对数据与 `results/rounds03-04/raw_samples.csv` 为准。）

## 关键结论

1. **第 3→4 轮 lean 实现无回退**：lean-hot 编码器与 lean-tiers 字节相同（码流字节完全一致）；编码配对数在噪声内（0.99–1.06×）；SCALAR decode 配对 1.006×/1.068×。hot-loop 收益只在 `unpack=SIMD` 路径可见：对 r03 SIMD 解码 1.397×（RGB24）/1.390×（I420），5/5 轮更快。
2. **shared-hybrid（第 4 轮）相对 shared-tag（第 3 轮）是码率/速度权衡**：本 29 项混合数据集上 bpp −6.41%（5.1367→4.8074），但编码约 0.73–0.79×、解码约 0.62–0.66×（对应 SCALAR/SIMD 对照均如此）；同时 hybrid 比 lean 的逐块 {2,4,5} 码流还大 2.43%（说明分组在非 DIFF4 密集内容上会增加开销，与源码报告的内容相关说明一致）。不能把它当成纯提速轮。
3. **dict-opt（第 4 轮）**：DIRECT_FAST 相对 NONE 码流 −3.89% 但编码 0.659×、解码 0.796×（配对中位）；NONE 是混合数据集上最快的编码配置（encoding 2967 MB/s，7.14× upstream）与最快的 dict 解码（1505 MB/s，3.09× upstream）；DIRECT_FAST 编码 1884 MB/s（4.69×）、解码 1230 MB/s（2.58×）。
4. **所有主实现编码/解码相对 upstream 均 5/5 轮更快（支持布局内），但码流更大**：这是 16 样本块、无字典/无 alpha/无 RGB 变换等设计取舍；不同 bpp 对应不同的码流格式，不应拿当前 bpp 下的 MB/s 直接当作同码率质量对比。
5. 本组未发现适配器/验证失败；137/137 verify 行通过，36 jobs × 5 rounds 完成，硬件计数全部可用。

## 异常与限制

- 共享宿主（loadavg ~1.3，其他 agent 同时作业）：CV% 最高 10.9%（r04_dict encode），r04_leanhot 编码 8.0–8.7%；跨轮/跨实现比较用同 run 按 round 配对倍率与 bootstrap CI（2000 次，seed 20261229）。
- 主 label 用 `unpack=SCALAR`；`*_simd` 为补充变体（round 自身基准的 SIMD 解码路径），不是主口径。不能把 `*_simd` 行与主 label 混为一谈。
- 本 run 没有纯标量构建（x86-64 SSE2 基线始终启用编码器/部分解码路径）；与历史数字不可直接比较，只做同 run 对比。
- 仅支持各实现声明的布局子集（lean/lean-hot：RGB24+I420；shared-tag/shared-hybrid/dict-opt：I420）；RGBA32/YUVA420P 为 N/A。
- 第 3 轮未纳入 tag-sep（不在 lead 指定主/可选清单中）；shared-hybrid 的口径为 MODE_SHARED245（主实验配置），dict-opt 同时给出 DIRECT_FAST 与 NONE 两个正式配置；如需其它模式（如 shared-tag MODE_SHARED_RAW、shared-hybrid BASE245、dict FIFO+h256x2）需另行构建测量，本报告未覆盖。
- 未修改 template/manifests/其他轮文件/已有源码；未执行 git add/commit。
