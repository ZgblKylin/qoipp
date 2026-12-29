# qoi-next 第 1–2 轮（g1）benchmark 实测报告

- 生成时间（UTC）：2026-12-28T18:37:08Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds01-02`
- 轮次：01-02

## 结论摘要

- **RGB24**：r01_proto encode 0.298×（95% CI 0.193–0.432，0/5 轮更快）；r02_tiers encode 1.926×（95% CI 1.686–2.573，5/5 轮更快）；r02_tiers_2_4 encode 2.253×（95% CI 1.509–3.762，5/5 轮更快）；r01_proto decode 0.254×（95% CI 0.220–0.292，0/5 轮更快）；r02_tiers decode 1.027×（95% CI 0.947–1.119，3/5 轮更快）；r02_tiers_2_4 decode 1.171×（95% CI 1.045–1.288，5/5 轮更快）。
- **RGBA32**：r01_proto encode 0.112×（95% CI 0.082–0.220，0/5 轮更快）；r01_proto decode 0.108×（95% CI 0.078–0.121，0/5 轮更快）。
- **I420**：r01_proto encode 0.282×（95% CI 0.160–0.466，0/5 轮更快）；r02_tiers encode 1.862×（95% CI 1.234–3.055，5/5 轮更快）；r02_tiers_2_4 encode 2.721×（95% CI 2.447–4.222，5/5 轮更快）；r01_proto decode 0.316×（95% CI 0.249–0.415，0/5 轮更快）；r02_tiers decode 1.122×（95% CI 0.660–1.351，3/5 轮更快）；r02_tiers_2_4 decode 1.189×（95% CI 0.926–1.649，4/5 轮更快）。
- **YUVA420P**：r01_proto encode 0.280×（95% CI 0.188–0.488，0/5 轮更快）；r01_proto decode 0.259×（95% CI 0.215–0.431，0/5 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:35:27Z。
- 运行前快照：time_utc=2026-12-28T18:33:35Z，loadavg=2.12 1.19 0.74 3/744 395181（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:35:46Z，loadavg=3.21 1.86 1.04 5/743 395987（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r01_proto | prototype | 0xFF | research/qoi-next/prototype/qoi_next_proto.h+.c; qn_options_default() = {dict=direct(1), diff2=1, rgb_transform=0, pred420=0, raw_skip=0, long_match=0, tag_group=0, swar=0, slice_rows=0}; RGB24/RGBA32/I420/YUVA420P; whole-image qn_encode/qn_decode; output malloc+free; C99 scalar |
| r02_tiers | tiers_fast | 0x55 | research/qoi-next/tiers-fast/qn_tier_encode.hpp+qn_tier_decode.hpp; RGB24/I420; dict=DIRECT(1), unpack=SCALAR, policy=TIERS_FULL (main); experimental stream flags=0x400\|dict\|DIFF2; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline) |
| r02_tiers_2_4 | tiers_fast_2_4 | 0x55 | research/qoi-next/tiers-fast/qn_tier_encode.hpp+qn_tier_decode.hpp; RGB24/I420; dict=DIRECT(1), unpack=SCALAR, policy=TIERS_2_4 (ablation policy); experimental stream flags=0x400\|dict\|DIFF2; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline) |

## 验证结果

- `verify.csv`：88 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：88 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 387.35 | 基线 | — | — | 16.76 | 10.41 | 6.140 | 24.10 |
| r01_proto | 104.84 | 0.298× | [0.193, 0.432] | 0/5 | 74.47 | 36.79 | 9.678 | 24.13 |
| r02_tiers | 665.93 | 1.926× | [1.686, 2.573] | 5/5 | 13.36 | 5.84 | 8.288 | 15.60 |
| r02_tiers_2_4 | 780.77 | 2.253× | [1.509, 3.762] | 5/5 | 10.29 | 4.48 | 9.678 | 22.40 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 548.75 | 基线 | — | — | 10.70 | 7.17 | 6.140 | 15.63 |
| r01_proto | 160.43 | 0.254× | [0.220, 0.292] | 0/5 | 60.59 | 25.21 | 9.678 | 21.42 |
| r02_tiers | 614.00 | 1.027× | [0.947, 1.119] | 3/5 | 17.37 | 6.59 | 8.288 | 19.66 |
| r02_tiers_2_4 | 661.15 | 1.171× | [1.045, 1.288] | 5/5 | 14.65 | 6.01 | 9.678 | 22.81 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 893.11 | 基线 | — | — | 8.19 | 4.55 | 1.596 | 17.86 |
| r01_proto | 110.74 | 0.112× | [0.082, 0.220] | 0/5 | 65.67 | 34.94 | 5.805 | 24.14 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1587.48 | 基线 | — | — | 4.33 | 2.44 | 1.596 | 12.25 |
| r01_proto | 166.14 | 0.108× | [0.078, 0.121] | 0/5 | 52.85 | 23.94 | 5.805 | 15.73 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 327.09 | 基线 | — | — | 19.72 | 11.56 | 3.299 | 26.58 |
| r01_proto | 92.91 | 0.282× | [0.160, 0.466] | 0/5 | 74.21 | 39.77 | 4.831 | 30.24 |
| r02_tiers | 598.38 | 1.862× | [1.234, 3.055] | 5/5 | 10.60 | 5.96 | 4.201 | 15.19 |
| r02_tiers_2_4 | 981.32 | 2.721× | [2.447, 4.222] | 5/5 | 8.01 | 4.12 | 4.831 | 19.49 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 490.25 | 基线 | — | — | 15.75 | 8.47 | 3.299 | 15.20 |
| r01_proto | 163.09 | 0.316× | [0.249, 0.415] | 0/5 | 54.74 | 25.15 | 4.831 | 21.15 |
| r02_tiers | 455.72 | 1.122× | [0.660, 1.351] | 3/5 | 15.70 | 8.52 | 4.201 | 22.22 |
| r02_tiers_2_4 | 612.93 | 1.189× | [0.926, 1.649] | 4/5 | 13.25 | 6.53 | 4.831 | 24.76 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 535.45 | 基线 | — | — | 12.26 | 6.45 | 0.695 | 19.79 |
| r01_proto | 131.22 | 0.280× | [0.188, 0.488] | 0/5 | 54.48 | 30.07 | 2.458 | 23.37 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 641.83 | 基线 | — | — | 8.12 | 5.53 | 0.695 | 20.97 |
| r01_proto | 171.69 | 0.259× | [0.215, 0.431] | 0/5 | 39.78 | 22.06 | 2.458 | 16.92 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r01_proto | 7 | 25176552 | 10152806 | 9.678 |
| RGB24 | r02_tiers | 7 | 25176552 | 8693892 | 8.288 |
| RGB24 | r02_tiers_2_4 | 7 | 25176552 | 10152806 | 9.678 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r01_proto | 7 | 10335248 | 1874964 | 5.805 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r01_proto | 8 | 17011956 | 6848206 | 4.831 |
| I420 | r02_tiers | 8 | 17011956 | 5955694 | 4.201 |
| I420 | r02_tiers_2_4 | 8 | 17011956 | 6848206 | 4.831 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r01_proto | 7 | 11979530 | 1471998 | 2.458 |

## 与上游差距

- RGB24 encode：r01_proto 相对 upstream_qoi 中位倍率 0.298×（95% CI 0.193–0.432；0/5 轮中插件更快，整体更慢）；插件 median 104.84 MB/s，upstream median 387.35 MB/s。
- RGB24 encode：r02_tiers 相对 upstream_qoi 中位倍率 1.926×（95% CI 1.686–2.573；5/5 轮中插件更快，整体更快）；插件 median 665.93 MB/s，upstream median 387.35 MB/s。
- RGB24 encode：r02_tiers_2_4 相对 upstream_qoi 中位倍率 2.253×（95% CI 1.509–3.762；5/5 轮中插件更快，整体更快）；插件 median 780.77 MB/s，upstream median 387.35 MB/s。
- RGB24 decode：r01_proto 相对 upstream_qoi 中位倍率 0.254×（95% CI 0.220–0.292；0/5 轮中插件更快，整体更慢）；插件 median 160.43 MB/s，upstream median 548.75 MB/s。
- RGB24 decode：r02_tiers 相对 upstream_qoi 中位倍率 1.027×（95% CI 0.947–1.119；3/5 轮中插件更快，整体更快）；插件 median 614.00 MB/s，upstream median 548.75 MB/s。
- RGB24 decode：r02_tiers_2_4 相对 upstream_qoi 中位倍率 1.171×（95% CI 1.045–1.288；5/5 轮中插件更快，整体更快）；插件 median 661.15 MB/s，upstream median 548.75 MB/s。
- RGBA32 encode：r01_proto 相对 upstream_qoi 中位倍率 0.112×（95% CI 0.082–0.220；0/5 轮中插件更快，整体更慢）；插件 median 110.74 MB/s，upstream median 893.11 MB/s。
- RGBA32 decode：r01_proto 相对 upstream_qoi 中位倍率 0.108×（95% CI 0.078–0.121；0/5 轮中插件更快，整体更慢）；插件 median 166.14 MB/s，upstream median 1587.48 MB/s。
- I420 encode：r01_proto 相对 upstream_qoy 中位倍率 0.282×（95% CI 0.160–0.466；0/5 轮中插件更快，整体更慢）；插件 median 92.91 MB/s，upstream median 327.09 MB/s。
- I420 encode：r02_tiers 相对 upstream_qoy 中位倍率 1.862×（95% CI 1.234–3.055；5/5 轮中插件更快，整体更快）；插件 median 598.38 MB/s，upstream median 327.09 MB/s。
- I420 encode：r02_tiers_2_4 相对 upstream_qoy 中位倍率 2.721×（95% CI 2.447–4.222；5/5 轮中插件更快，整体更快）；插件 median 981.32 MB/s，upstream median 327.09 MB/s。
- I420 decode：r01_proto 相对 upstream_qoy 中位倍率 0.316×（95% CI 0.249–0.415；0/5 轮中插件更快，整体更慢）；插件 median 163.09 MB/s，upstream median 490.25 MB/s。
- I420 decode：r02_tiers 相对 upstream_qoy 中位倍率 1.122×（95% CI 0.660–1.351；3/5 轮中插件更快，整体更快）；插件 median 455.72 MB/s，upstream median 490.25 MB/s。
- I420 decode：r02_tiers_2_4 相对 upstream_qoy 中位倍率 1.189×（95% CI 0.926–1.649；4/5 轮中插件更快，整体更快）；插件 median 612.93 MB/s，upstream median 490.25 MB/s。
- YUVA420P encode：r01_proto 相对 upstream_qoy 中位倍率 0.280×（95% CI 0.188–0.488；0/5 轮中插件更快，整体更慢）；插件 median 131.22 MB/s，upstream median 535.45 MB/s。
- YUVA420P decode：r01_proto 相对 upstream_qoy 中位倍率 0.259×（95% CI 0.215–0.431；0/5 轮中插件更快，整体更慢）；插件 median 171.69 MB/s，upstream median 641.83 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

### 本组（g1）label 与轮次映射

- 第 1 轮主实现：`r01_proto` ← `research/qoi-next/prototype/qoi_next_proto.h` + `qoi_next_proto.c`（适配器 `research/qoi-next/bench-rounds/adapters/round01/r01_proto.c`）。
- 第 2 轮主实现：`r02_tiers` ← `research/qoi-next/tiers-fast/qn_tier_encode.hpp` + `qn_tier_decode.hpp`（适配器 `research/qoi-next/bench-rounds/adapters/round02/r02_tiers.cpp`）；可选 policy 变体 `r02_tiers_2_4`（同源，`-DR02_POLICY_2_4=1`）。
- 上游固定基线：`upstream_qoi`（RGB24/RGBA32）、`upstream_qoy`（I420/YUVA420P，布局端到端，模板预构建共享插件）。
- 映射/范围：第 1 轮四布局 RGB24/RGBA32/I420/YUVA420P；第 2 轮仅 RGB24/I420（RGBA32/YUVA420P N/A）；第 2 轮 hotpath 仅解码、cuda 非通用整图，均不纳入主表。

### 主配置、编译与验证

- 第 1 轮 `r01_proto`：`qn_options_default()`（dict=direct=1、diff2=1、其余 0；解码 swar=0）；整图 `qn_encode`/`qn_decode`，适配器 malloc 输出、`qnb_free=free`；支持 RGB24/RGBA32/I420/YUVA420P，mask=0xFF；I420/YUVA420P 需偶宽高（manifest 满足）。编译：`gcc -O2 -std=c99 -DNDEBUG -fPIC -shared -Wall -Wextra -I...template -I...prototype -o .../r01_proto.so adapters/round01/r01_proto.c prototype/qoi_next_proto.c`；纯标量 C99，无 SIMD/ISA 开关。
- 第 2 轮 `r02_tiers`（主）/`r02_tiers_2_4`（变体）：encode `dict=DICT_DIRECT`、`policy=TIERS_FULL`/`TIERS_2_4`，decode `unpack=UNPACK_SCALAR`、`dict=DICT_DIRECT`；实验码流 flags=0x400|dict|DIFF2；仅 RGB24/I420，mask=0x55；RGBA32/YUVA420P N/A。编译：`g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -I...template -I...tiers-fast -o .../r02_tiers.so adapters/round02/r02_tiers.cpp`（变体加 `-DR02_POLICY_2_4=1`）；无 `-march=native`、无 `-mavx2/-msse3`；x86-64 SSE2 基线编译了头内 SSE2 分支，但 SCALAR 路径不调用 SIMD 解包内核（默认 QNT_SIMD_DISPATCH=1 仅影响 SIMD 变体）。
- 验证：最终 run 的 verify.csv 88 行全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1）：r01_proto 29、r02_tiers 15、r02_tiers_2_4 15、upstream_qoi 14、upstream_qoy 15；stream_sizes.csv 88 行。driver 在计时前完成 29 项 raw 的存在性/字节数/SHA-256 校验。

### 关键实测（median MB/s、配对倍率与码流大小）

| 布局 | 操作 | r01_proto | r02_tiers | r02_tiers_2_4 | 上游 baseline | r02/r01 | r02 相对上游 | r02_2_4 相对上游 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 104.84 | 665.93 | 780.77 | 387.35 (upstream_qoi) | 6.352× | 1.926× | 2.253× |
| RGB24 | decode | 160.43 | 614.00 | 661.15 | 548.75 (upstream_qoi) | 3.827× | 1.027× | 1.171× |
| I420 | encode | 92.91 | 598.38 | 981.32 | 327.09 (upstream_qoy) | 6.441× | 1.862× | 2.721× |
| I420 | decode | 163.09 | 455.72 | 612.93 | 490.25 (upstream_qoy) | 2.794× | 1.122× | 1.189× |
| RGBA32 | encode | 110.74 | N/A | N/A | 893.11 (upstream_qoi) | — | — | — |
| RGBA32 | decode | 166.14 | N/A | N/A | 1587.48 (upstream_qoi) | — | — | — |
| YUVA420P | encode | 131.22 | N/A | N/A | 535.45 (upstream_qoy) | — | — | — |
| YUVA420P | decode | 171.69 | N/A | N/A | 641.83 (upstream_qoy) | — | — | — |

- 码流总字节（4 布局 × 插件）：`r01_proto` RGB24 10,152,806 / RGBA32 1,874,964 / I420 6,848,206 / YUVA420P 1,471,998；`r02_tiers` RGB24 8,693,892 / I420 5,955,694；`r02_tiers_2_4` RGB24 10,152,806 / I420 6,848,206（与 r01 prototype 相同，符合 2_4 载荷等同 prototype 的源码注释）。r02 FULL 相对 2_4 码流：RGB24 -14.37%、I420 -13.03%，但速度更低（编码 0.853×/0.610×、解码 0.929×/0.744×）。
- bpp 汇总（stream*8/pixels）：r01 RGB24 9.6783、RGBA32 5.8053、I420 4.8306、YUVA420P 2.4575；r02_tiers RGB24 8.2876、I420 4.2011；upstream_qoi RGB24 6.1396、RGBA32 1.5960；upstream_qoy I420 3.2986、YUVA420P 0.6952。

### 结论要点、限制与异常

- 本组两轮对照：第 2 轮主实现 `r02_tiers` 在 RGB24/I420 的编码上相对第 1 轮 prototype 约 6.35×/6.44×，解码约 3.83×/2.79×，且码流更小（14.37%/13.03%）；第 1 轮 prototype 四布局均明显慢于 upstream（约 0.11–0.32×），第 2 轮主配置对上游编码 1.86–1.93×、解码 1.03–1.12×（解码 CI 跨 1，解码优势不稳健）。第 1 轮 prototype 相对上游全布局偏慢，属实现相对性能，不据此定性历史回退。
- 限制：第 1 轮 4:2:0 仅偶宽高；第 2 轮仅 RGB24/I420（RGBA32/YUVA420P N/A），仅 SCALAR unpack/固定 dict=DIRECT，实验码流不兼容 prototype/上游；第 2 轮 hotpath（仅解码）与 cuda（固定 4:2:0 GPU 原型）不纳入主表。仅测 public 整图 API 与调用内 malloc/free，非预分配/流式/GPU 模式。
- 异常/噪声：5 rounds × 100ms，样本 CV 约 12%–30%，loadavg 2.12→3.21（其他 agent 排队/构建；计时用模板 flock 与 CPU6 串行）；hw counters 可用（hw_ok 120/120），所以 instr/B、cycles/B 非空；bootstrap CI（seed 20261229，2000 次）较宽，结论只按同 run 配对与 CI 解读。
- 实测日期：2026-12-29 02:33:35–02:35:46 +08:00（UTC 2026-12-28T18:33:35Z–18:35:46Z），结果目录 `research/qoi-next/bench-rounds/results/rounds01-02/`。
- 环境：WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，Intel Core i9-9900K @3.60GHz，nproc=16，计时 pin CPU6；`env.txt` 记录 hw counters requested=1/available=1、24 jobs×5 rounds=120 samples、hw_ok_samples=120（instr/B、cycles/B 可用）。
- 工具链：gcc/g++ 16.2.1 20260810（driver 构建编译器相同，driver 构建时间 2026-12-29 02:27:56），Python 3.14.10，glibc 2.44；driver 与 upstream 插件为模板预构建共享产物。
- 运行方式：`bash research/qoi-next/bench-rounds/template/run_bench.sh <out> label=so ...`，环境变量显式 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；模板 check_manifest 通过 29 项/64,503,286 raw bytes（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；driver 单线程、`flock -x` 串行、CPU6。run_before/run_after loadavg=2.12→3.21（同期其他 agent 排队/构建，计时段由锁与 CPU6 隔离）。
- 数据集：同一 run 中 5 个插件（upstream_qoi、upstream_qoy、r01_proto、r02_tiers、r02_tiers_2_4）；verify.csv 88 行全部 status=ok，stream_sizes.csv 88 行；本报告主表保留全部 5 个 label 以便同 run 对照。
