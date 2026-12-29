# qoi-next 第 3 轮 benchmark 实测报告（lean-tiers / shared-tag）

- 生成时间（UTC）：2026-12-28T18:42:41Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds03-04`
- 轮次：03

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

# 第 3 轮实测备注（lean-tiers / shared-tag；同 run 含第 4 轮对照）

- 结果目录：`research/qoi-next/bench-rounds/results/rounds03-04/`（第 3–4 轮共用同一次 run）
- 实测时间：2026-12-29 02:39 CST（UTC 2026-12-28T18:39:19Z → 18:39:44Z）
- 本报告由 `research/qoi-next/bench-rounds/template/analyze.py --result-dir research/qoi-next/bench-rounds/results/rounds03-04 --round 03` 生成；表格包含同 run 全部 12 个 label，其中 r04_* 是第 4 轮实现作为同 run 对照，保留在表中。

## label / 轮次 / 实现映射

| label | 轮次 | 实现 | 角色 | 配置 |
|---|---|---|---|---|
| upstream_qoi | 上游 | third_party/qoi.h | 基线 | RGB24/RGBA32，sRGB(0)，per-call malloc |
| upstream_qoy | 上游 | third_party/qoy.h | 基线 | I420/YUVA420P，QOY_FORMAT_YCBCR420A，layout e2e |
| r03_lean | 3 | lean-tiers | 主实现（必需） | policy=POLICY_2_4_5，decode unpack=SCALAR，RGB24/I420 |
| r03_lean_simd | 3 | lean-tiers | 补充变体 | 同源，仅 decode unpack=SIMD |
| r03_shared | 3 | shared-tag | 主实现（可选优先） | mode=MODE_SHARED，slice_rows=0，decode unpack=SCALAR，I420 |
| r03_shared_simd | 3 | shared-tag | 补充变体 | 同源，仅 decode unpack=SIMD |
| r04_leanhot | 4 | lean-hot | 同 run 对照 | policy=POLICY_2_4_5，decode unpack=SCALAR |
| r04_leanhot_simd | 4 | lean-hot | 同 run 对照 | 同源，decode unpack=SIMD |
| r04_hybrid | 4 | shared-hybrid | 同 run 对照 | mode=MODE_SHARED245，decode unpack=SCALAR |
| r04_hybrid_simd | 4 | shared-hybrid | 同 run 对照 | 同源，decode unpack=SIMD |
| r04_dict | 4 | dict-opt | 同 run 对照 | dict=DICT_DIRECT_FAST，decode unpack=SCALAR |
| r04_dict_none | 4 | dict-opt | 同 run 对照 | dict=DICT_NONE，decode unpack=SCALAR |

## 实测环境与工具链

- 主机：hostname=Desktop-ZgblKylin；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`；nproc=16。
- 工具链：g++/gcc（GCC）**16.2.1 20260810**；Python 3.14.10；共享 driver `bin/qoi-next-research/build-bench-rounds/qnb_driver` 构建于 2026-12-29 02:27:56（compiler 16.2.1）。
- 计时：`rounds=5`、`target_ms=100`、`warmup_ms=100`、`seed=20261229`、`cpu_pinned=6`、`CLOCK_MONOTONIC_RAW`；每轮 Fisher–Yates 重排 36 个 job；`run_bench.sh` 用 `flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行化计时，`taskset -c 6` + driver `sched_setaffinity` 固定 CPU6。
- 负载：`run_before.txt` loadavg `1.31 1.68 1.15`；`run_after.txt` loadavg `1.26 1.64 1.15`；共享宿主上其他 agent 的作业同时存在（不是独占机器）。
- 数据集：固定 29 项全覆盖（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；合计 64,503,286 B）；运行前 `check_manifest.py` 输出 `manifest check OK: items=29 raw_bytes=64503286`。
- 硬件计数：`hw_requested=1`、`hw_available=1`，180/180 个 sample `hw_ok=1`；instr/B、cycles/B 可用（分母为 raw_bytes×passes，含 free 与计时循环开销，只作参考）。

## 适配器、源文件与编译命令

- `research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp`：包含 `lean-tiers/qn_lean_encode.hpp` + `qn_lean_decode.hpp`，调用 `qnlean::encode_frame(layout, src, W, H, dst, cap, &n, policy)` 与 `qnlean::decode_frame(layout, src, src_size, dst, dst_size, W, H, unpack, policy)`；encode 按 `qnlean::encode_bound(layout,W,H)` 分配 malloc 输出，decode 按 raw 字节数分配，`qnb_free=std::free`。
- `research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp`：包含 `shared-tag/qn_shared_encode.hpp` + `qn_shared_decode.hpp`，调用 `qnshared::encode_i420(src,W,H,dst,cap,&n,mode,slice_rows)`（`cap=qnshared::encode_bound_420(W,H,mode)`）与 `qnshared::decode_i420(src,src_size,dst,dst_size,W,H,unpack)`。
- 只包含本实现的头；lean-tiers 与 lean-hot 虽同名头但分别在不同轮目录、独立 TU、独立 .so 中编译，不混用。
- 构建脚本：`research/qoi-next/bench-rounds/adapters/round03/build.sh`；输出目录（ignored）：`bin/qoi-next-research/build-bench-rounds/groups/g2/plugins/`。

实际编译命令（`-I` 为仓库绝对路径）：

```bash
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template \
  -I <repo>/research/qoi-next/lean-tiers \
  -o <out>/r03_lean.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_LEAN_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/lean-tiers \
  -o <out>/r03_lean_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_lean_tiers.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-tag \
  -o <out>/r03_shared.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -DQNB_SHARED_UNPACK=1 \
  -I <repo>/research/qoi-next/bench-rounds/template -I <repo>/research/qoi-next/shared-tag \
  -o <out>/r03_shared_simd.so <repo>/research/qoi-next/bench-rounds/adapters/round03/adapter_shared_tag.cpp
```

- 未加 `-march=native`，未加 `-mavx2/-mssse3/-msse2`，未加 `-DNDEBUG`（这些头文件不使用 assert 或 NDEBUG 条件）。C++14 是头文件自身要求（`-std=c++14`）。
- **SIMD 口径**：x86-64 上 gcc 预定义 `__SSE2__`，lean/shared/hybrid 编码器会编译 SSE2 分类路径，dict 编码器 `simd=true` 也启用 SSE2 路径；所以本 run 不是纯标量构建，而是各实现自身 `-O2` SSE2 基线主构建（无额外 ISA 开关）。
- **decode unpack**：主 label 按要求统一 `UNPACK_SCALAR`（lean=0、shared=0、hybrid=0、dict=0）。lean/shared/hybrid 在 `unpack==UNPACK_SIMD` 时才走 SSE2 解码热路径，因此主 label 的 decode 是标量块解码；补充 label（r03_lean_simd、r03_shared_simd、r04_leanhot_simd、r04_hybrid_simd）用 `UNPACK_SIMD`（lean=1、shared=2、hybrid=1），对应各轮基准自身的 SIMD 解码路径。

## 配置 / 码流（源码正式或主配置）

- **r03_lean（lean-tiers）**：`policy=POLICY_2_4_5`（枚举值 2，档位掩码 0x0D = DIFF2+DIFF4+DIFF5）；32 B 头 flags=`(1<<2)|(1<<10)|(1<<11)|(0x0D<<12)`=`0xDC04`（56324）；LEFT 预测、无字典、alpha=0、单 slice、16 样本块；支持 RGB24/I420（头文件还支持 NV12，但 NV12 不是 ABI 布局）；RGBA32/YUVA420P **N/A**。选 {2,4,5} 依据该轮源码报告的建议（6–7 bpp 精简组合候选；不引用历史性能数字）。
- **r03_shared（shared-tag）**：`mode=MODE_SHARED`（枚举值 1，shared6 分组语法；未用 MODE_SHARED_RAW），`slice_rows=0`；32 B 头 flags=`kFlagDiff2|kFlagShared|kFlagGrouped`=`0x1804`（6148），`group_n=6`、无 groupraw；仅 I420（头文件支持 NV12；RGB24/RGBA32/YUVA420P **N/A**）。该轮报告将 shared6 与 shared6+groupraw 都列为达标，这里取主配置 shared6。
- **r04_leanhot**：`policy=POLICY_2_4_5`（mask 0x0D，flags 0xDC04），decode unpack=SCALAR；RGB24/I420；RGBA32/YUVA420P N/A。编码器与 lean-tiers 逐字节相同（`diff -q` 无差异），解码器把 RUN/RAW/DIFF2–6 合并进 SIMD 块循环（只影响 unpack=SIMD 路径）。
- **r04_hybrid**：`mode=MODE_SHARED245`（枚举值 3，mask 0x0D + grouped N=6，无 groupraw），`slice_rows=0`；flags=`(1<<2)|(1<<17)|(0x0D<<12)|(1<<18)`=`0x6D004`（446468），`group_n=6`；仅 I420（NV12 头文件支持；其余 N/A）。
- **r04_dict**：`dict=DICT_DIRECT_FAST`（=3，flags=`0x805`=2053）；**r04_dict_none**：`dict=DICT_NONE`（=0，flags 4）；两者均 `fifo_lookup=FIFO_LINEAR`（direct/none 不使用）、`stats=nullptr`、`simd=true`、decode unpack=SCALAR；仅 I420（编码仅 I420/NV12，解码另有 RGB24，但 ABI mask 必须对称，故只暴露 I420；RGBA32/YUVA420P N/A）。

## 验证

- `verify.csv`：137 行数据（另有 1 行表头），全部 `status=ok`（`encode_ok=decode_ok=roundtrip_ok=1`），0 失败；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- 行数拆分：upstream_qoi 14（RGB24 7 + RGBA32 7）、upstream_qoy 15（I420 8 + YUVA420P 7）、每个 lean label 15（RGB24 7 + I420 8；4 个 label 共 60）、每个 shared/hybrid/dict label 8（I420 8；6 个 label 共 48）→ 14+15+60+48=137。
- `stream_sizes.csv` 137 行；`raw_samples.csv` 180 行（36 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json/csv`、`REPORT.md` 均在结果目录。
- 无 encode/decode/回环失败；raw/stream 字节正且在合理范围；硬件计数 180/180 可用。

## 第 3 轮主实现实测结果（median MB/s；5 rounds；相对 upstream 为同 run 按 round 配对倍率中位与 95% bootstrap CI）

| 布局 | 操作 | label | median MB/s | 相对 upstream（95% CI） | 更快轮数 | bpp | CV% |
|---|---|---|---:|---|---:|---:|---:|
| RGB24 | encode | r03_lean | 1331.25 | 3.076×（2.912–3.357） | 5/5 | 9.2898 | 4.85 |
| RGB24 | decode | r03_lean | 921.67 | 1.544×（1.418–1.581） | 5/5 | 9.2898 | 3.33 |
| I420 | encode | r03_lean | 1421.96 | 3.473×（3.269–3.687） | 5/5 | 4.6935 | 4.01 |
| I420 | decode | r03_lean | 819.56 | 1.595×（1.574–1.782） | 5/5 | 4.6935 | 3.18 |
| I420 | encode | r03_shared | 610.52 | 1.497×（1.409–1.573） | 5/5 | 5.1367 | 2.17 |
| I420 | decode | r03_shared | 1185.11 | 2.360×（2.295–2.634） | 5/5 | 5.1367 | 5.90 |

- 同 run 上游基线：RGB24 encode/decode upstream_qoi 425.90/629.96 MB/s（bpp 6.1396）；I420 encode/decode upstream_qoy 407.96/495.77 MB/s（bpp 3.2986）；RGBA32 upstream_qoi 985.23/1841.51 MB/s；YUVA420P upstream_qoy 762.93/804.25 MB/s（这些布局本组实现 N/A，只保留基线行）。
- 补充 SIMD unpack 变体（同源同 run，仅解码路径不同）：r03_lean_simd RGB24 encode/decode 1394.97/1210.65 MB/s（3.189×/1.929×），I420 encode/decode 1342.31/1431.04 MB/s（3.260×/2.850×）；r03_shared_simd I420 encode/decode 638.95/2469.18 MB/s（1.555×/4.981×）。相对同轮主 label（SCALAR）的按 round 配对中位倍率：lean SIMD/SCALAR 解码 RGB24 1.330×、I420 1.738×；shared-tag SIMD/SCALAR 解码 2.149×；encode 同源（配对 0.94–1.05×，属噪声）。

## 第 3 轮码流大小 / 码率

- r03_lean：RGB24 9,745,306 B（9.2899 bpp）；I420 6,653,804 B（4.6935 bpp）。
- r03_shared：I420 7,282,146 B（5.1367 bpp）。
- 基线：upstream_qoi RGB24 6,440,631 B（6.1396 bpp）；upstream_qoy I420 4,676,288 B（3.2986 bpp）。
- 因此本数据集上第 3 轮实现的码流大于上游（lean RGB24 +3.15 bpp、I420 +1.39 bpp；shared I420 +1.84 bpp）。这是固定 16 样本块、无字典、无 RGB 变换等格式选择的结果；性能结论应与码率一起看，不要把 bpp 差异当成速度回退。

## 异常、限制与说明

- 支持布局：r03_lean=RGB24/I420；r03_shared=I420；RGBA32 与 YUVA420P 未实现（N/A），不能外推到四布局。
- 主 label decode=SCALAR（任务口径）；lean/shared 的 SIMD 解码收益只在补充 label 中体现。
- 共享宿主噪声：loadavg 约 1.3、其他 agent 同时作业；CV% 大多 2–6%（本报告第 3 轮 label），跨轮/跨插件比较以同 run 按 round 配对倍率与 CI 为准。
- 第 3 轮未纳入 tag-sep（lead 清单未要求；优先保证 lean-tiers 与 shared-tag 主实现）。
- 本组只写 `adapters/round03`、`adapters/round04`、`reports/` 下的报告/notes、`results/rounds03-04` 与 ignored `groups/g2`；未修改 template/manifests/其他轮文件/已有源码；未执行 git add/commit。
