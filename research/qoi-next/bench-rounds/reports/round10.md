# qoi-next 第 10 轮 benchmark 实测报告（r10_c99ref10 主实现，含第 9 轮同 run 对照）

- 生成时间（UTC）：2026-12-28T18:37:03Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds09-10`
- 轮次：10

## 结论摘要

- **RGB24**：r09_c99ref encode 0.250×（95% CI 0.207–0.299，0/5 轮更快）；r10_c99ref10 encode 0.200×（95% CI 0.186–0.277，0/5 轮更快）；r09_c99ref decode 0.194×（95% CI 0.177–0.211，0/5 轮更快）；r10_c99ref10 decode 0.186×（95% CI 0.154–0.301，0/5 轮更快）。
- **RGBA32**：r09_c99ref encode 0.253×（95% CI 0.184–0.300，0/5 轮更快）；r10_c99ref10 encode 0.318×（95% CI 0.258–0.358，0/5 轮更快）；r09_alpha9 encode 0.356×（95% CI 0.309–0.465，0/5 轮更快）；r09_c99ref decode 0.287×（95% CI 0.245–0.356，0/5 轮更快）；r10_c99ref10 decode 0.246×（95% CI 0.204–0.279，0/5 轮更快）；r09_alpha9 decode 0.446×（95% CI 0.343–0.570，0/5 轮更快）。
- **I420**：r09_c99ref encode 0.156×（95% CI 0.146–0.174，0/5 轮更快）；r10_c99ref10 encode 0.134×（95% CI 0.118–0.174，0/5 轮更快）；r09_yuv9 encode 0.137×（95% CI 0.114–0.172，0/5 轮更快）；r09_c99ref decode 0.120×（95% CI 0.098–0.127，0/5 轮更快）；r10_c99ref10 decode 0.122×（95% CI 0.095–0.139，0/5 轮更快）；r09_yuv9 decode 0.185×（95% CI 0.152–0.213，0/5 轮更快）。
- **YUVA420P**：r09_c99ref encode 0.324×（95% CI 0.261–0.458，0/5 轮更快）；r10_c99ref10 encode 0.422×（95% CI 0.297–0.530，0/5 轮更快）；r09_alpha9 encode 0.308×（95% CI 0.272–0.457，0/5 轮更快）；r09_c99ref decode 0.513×（95% CI 0.400–0.555，0/5 轮更快）；r10_c99ref10 decode 0.540×（95% CI 0.512–0.695，0/5 轮更快）；r09_alpha9 decode 0.801×（95% CI 0.679–0.939，0/5 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:34:51Z。
- 运行前快照：time_utc=2026-12-28T18:33:09Z，loadavg=2.06 1.09 0.69 3/749 395064（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:35:25Z，loadavg=2.69 1.68 0.97 3/741 395861（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r09_c99ref | c99ref | 0xFF | research/qoi-next/c99ref/qoi_next.h (round 9, legacy QNRG/QNA9/QNY9); RGB/RGBA flags=0; I420 flags=QOI_NEXT_YUV9_DEFAULT(7); YUVA420P flags=0; colorspace=0; decode out_format=QOI_NEXT_KEEP; malloc whole-image API; C99 scalar |
| r10_c99ref10 | c99ref10 | 0xFF | research/qoi-next/c99ref10/qoi_next.h (round 10, QNC2); RGB/RGBA/I420 flags=0; YUVA420P flags=QOI_NEXT_ROW_RUN(1)->layoutflags 0x0D; colorspace=0; decode out_format=QOI_NEXT_KEEP; int-return malloc whole-image API; C99 scalar |
| r09_yuv9 | yuv9 | 0x44 | research/qoi-next/yuv9/src/yuv9_codec.hpp (round 9, QNY9 v2, I420 only); flags=7 (short-tail GH + tag14 + row COPY); encodeI420/decodeI420 RowSource/ByteSink; C++ scalar wrapper with vector->malloc final copy; no SIMD flags |
| r09_alpha9 | alpha9 | 0xAA | research/qoi-next/alpha9/alpha9_buffers.hpp (round 9, QNA9 v1 legacy); RGBA32 + YUVA420P only; encode_rgba9_buffer/encode_yuva9_buffer; decode_*_alloc; C++ scalar; no SIMD flags |

## 验证结果

- `verify.csv`：109 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：109 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 336.75 | 基线 | — | — | 16.76 | 10.78 | 6.140 | 12.56 |
| r09_c99ref | 82.31 | 0.250× | [0.207, 0.299] | 0/5 | 78.92 | 44.54 | 5.373 | 8.63 |
| r10_c99ref10 | 71.76 | 0.200× | [0.186, 0.277] | 0/5 | 94.44 | 52.16 | 5.373 | 11.11 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 528.02 | 基线 | — | — | 10.70 | 7.39 | 6.140 | 18.37 |
| r09_c99ref | 97.44 | 0.194× | [0.177, 0.211] | 0/5 | 79.14 | 36.77 | 5.373 | 18.92 |
| r10_c99ref10 | 101.33 | 0.186× | [0.154, 0.301] | 0/5 | 84.54 | 36.58 | 5.373 | 15.35 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 805.50 | 基线 | — | — | 8.19 | 4.81 | 1.596 | 13.50 |
| r09_c99ref | 205.93 | 0.253× | [0.184, 0.300] | 0/5 | 38.71 | 18.59 | 1.280 | 15.97 |
| r10_c99ref10 | 241.69 | 0.318× | [0.258, 0.358] | 0/5 | 24.49 | 15.43 | 1.246 | 12.26 |
| r09_alpha9 | 280.03 | 0.356× | [0.309, 0.465] | 0/5 | 25.29 | 13.41 | 1.280 | 4.85 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1434.65 | 基线 | — | — | 4.33 | 2.60 | 1.596 | 13.43 |
| r09_c99ref | 405.17 | 0.287× | [0.245, 0.356] | 0/5 | 17.46 | 9.18 | 1.280 | 5.14 |
| r10_c99ref10 | 349.62 | 0.246× | [0.204, 0.279] | 0/5 | 19.89 | 10.52 | 1.246 | 8.86 |
| r09_alpha9 | 674.68 | 0.446× | [0.343, 0.570] | 0/5 | 8.68 | 5.72 | 1.280 | 19.46 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 288.94 | 基线 | — | — | 19.72 | 11.99 | 3.299 | 14.66 |
| r09_c99ref | 49.25 | 0.156× | [0.146, 0.174] | 0/5 | 143.57 | 78.08 | 2.683 | 12.00 |
| r10_c99ref10 | 41.72 | 0.134× | [0.118, 0.174] | 0/5 | 160.39 | 86.31 | 2.683 | 11.69 |
| r09_yuv9 | 48.64 | 0.137× | [0.114, 0.172] | 0/5 | 138.13 | 76.79 | 2.683 | 15.65 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 421.09 | 基线 | — | — | 15.75 | 9.09 | 3.299 | 8.43 |
| r09_c99ref | 49.57 | 0.120× | [0.098, 0.127] | 0/5 | 129.70 | 75.99 | 2.683 | 8.41 |
| r10_c99ref10 | 52.91 | 0.122× | [0.095, 0.139] | 0/5 | 124.30 | 74.77 | 2.683 | 11.61 |
| r09_yuv9 | 77.84 | 0.185× | [0.152, 0.213] | 0/5 | 64.91 | 48.37 | 2.683 | 13.27 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 530.42 | 基线 | — | — | 12.26 | 6.58 | 0.695 | 18.16 |
| r09_c99ref | 173.74 | 0.324× | [0.261, 0.458] | 0/5 | 34.21 | 19.69 | 0.806 | 7.08 |
| r10_c99ref10 | 223.98 | 0.422× | [0.297, 0.530] | 0/5 | 34.90 | 17.08 | 0.643 | 16.99 |
| r09_alpha9 | 179.60 | 0.308× | [0.272, 0.457] | 0/5 | 36.23 | 19.73 | 0.806 | 8.57 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 667.62 | 基线 | — | — | 8.12 | 5.39 | 0.695 | 9.54 |
| r09_c99ref | 312.31 | 0.513× | [0.400, 0.555] | 0/5 | 21.53 | 11.66 | 0.806 | 11.32 |
| r10_c99ref10 | 367.93 | 0.540× | [0.512, 0.695] | 0/5 | 17.88 | 9.94 | 0.643 | 18.14 |
| r09_alpha9 | 556.82 | 0.801× | [0.679, 0.939] | 0/5 | 8.99 | 6.97 | 0.806 | 15.00 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r09_c99ref | 7 | 25176552 | 5636865 | 5.373 |
| RGB24 | r10_c99ref10 | 7 | 25176552 | 5636732 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r09_c99ref | 7 | 10335248 | 413307 | 1.280 |
| RGBA32 | r10_c99ref10 | 7 | 10335248 | 402285 | 1.246 |
| RGBA32 | r09_alpha9 | 7 | 10335248 | 413307 | 1.280 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r09_c99ref | 8 | 17011956 | 3803319 | 2.683 |
| I420 | r10_c99ref10 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r09_yuv9 | 8 | 17011956 | 3803319 | 2.683 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r09_c99ref | 7 | 11979530 | 483053 | 0.806 |
| YUVA420P | r10_c99ref10 | 7 | 11979530 | 385226 | 0.643 |
| YUVA420P | r09_alpha9 | 7 | 11979530 | 483053 | 0.806 |

## 与上游差距

- RGB24 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.250×（95% CI 0.207–0.299；0/5 轮中插件更快，整体更慢）；插件 median 82.31 MB/s，upstream median 336.75 MB/s。
- RGB24 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.200×（95% CI 0.186–0.277；0/5 轮中插件更快，整体更慢）；插件 median 71.76 MB/s，upstream median 336.75 MB/s。
- RGB24 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.194×（95% CI 0.177–0.211；0/5 轮中插件更快，整体更慢）；插件 median 97.44 MB/s，upstream median 528.02 MB/s。
- RGB24 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.186×（95% CI 0.154–0.301；0/5 轮中插件更快，整体更慢）；插件 median 101.33 MB/s，upstream median 528.02 MB/s。
- RGBA32 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.253×（95% CI 0.184–0.300；0/5 轮中插件更快，整体更慢）；插件 median 205.93 MB/s，upstream median 805.50 MB/s。
- RGBA32 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.318×（95% CI 0.258–0.358；0/5 轮中插件更快，整体更慢）；插件 median 241.69 MB/s，upstream median 805.50 MB/s。
- RGBA32 encode：r09_alpha9 相对 upstream_qoi 中位倍率 0.356×（95% CI 0.309–0.465；0/5 轮中插件更快，整体更慢）；插件 median 280.03 MB/s，upstream median 805.50 MB/s。
- RGBA32 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.287×（95% CI 0.245–0.356；0/5 轮中插件更快，整体更慢）；插件 median 405.17 MB/s，upstream median 1434.65 MB/s。
- RGBA32 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.246×（95% CI 0.204–0.279；0/5 轮中插件更快，整体更慢）；插件 median 349.62 MB/s，upstream median 1434.65 MB/s。
- RGBA32 decode：r09_alpha9 相对 upstream_qoi 中位倍率 0.446×（95% CI 0.343–0.570；0/5 轮中插件更快，整体更慢）；插件 median 674.68 MB/s，upstream median 1434.65 MB/s。
- I420 encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.156×（95% CI 0.146–0.174；0/5 轮中插件更快，整体更慢）；插件 median 49.25 MB/s，upstream median 288.94 MB/s。
- I420 encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.134×（95% CI 0.118–0.174；0/5 轮中插件更快，整体更慢）；插件 median 41.72 MB/s，upstream median 288.94 MB/s。
- I420 encode：r09_yuv9 相对 upstream_qoy 中位倍率 0.137×（95% CI 0.114–0.172；0/5 轮中插件更快，整体更慢）；插件 median 48.64 MB/s，upstream median 288.94 MB/s。
- I420 decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.120×（95% CI 0.098–0.127；0/5 轮中插件更快，整体更慢）；插件 median 49.57 MB/s，upstream median 421.09 MB/s。
- I420 decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.122×（95% CI 0.095–0.139；0/5 轮中插件更快，整体更慢）；插件 median 52.91 MB/s，upstream median 421.09 MB/s。
- I420 decode：r09_yuv9 相对 upstream_qoy 中位倍率 0.185×（95% CI 0.152–0.213；0/5 轮中插件更快，整体更慢）；插件 median 77.84 MB/s，upstream median 421.09 MB/s。
- YUVA420P encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.324×（95% CI 0.261–0.458；0/5 轮中插件更快，整体更慢）；插件 median 173.74 MB/s，upstream median 530.42 MB/s。
- YUVA420P encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.422×（95% CI 0.297–0.530；0/5 轮中插件更快，整体更慢）；插件 median 223.98 MB/s，upstream median 530.42 MB/s。
- YUVA420P encode：r09_alpha9 相对 upstream_qoy 中位倍率 0.308×（95% CI 0.272–0.457；0/5 轮中插件更快，整体更慢）；插件 median 179.60 MB/s，upstream median 530.42 MB/s。
- YUVA420P decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.513×（95% CI 0.400–0.555；0/5 轮中插件更快，整体更慢）；插件 median 312.31 MB/s，upstream median 667.62 MB/s。
- YUVA420P decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.540×（95% CI 0.512–0.695；0/5 轮中插件更快，整体更慢）；插件 median 367.93 MB/s，upstream median 667.62 MB/s。
- YUVA420P decode：r09_alpha9 相对 upstream_qoy 中位倍率 0.801×（95% CI 0.679–0.939；0/5 轮中插件更快，整体更慢）；插件 median 556.82 MB/s，upstream median 667.62 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

（第 10 轮 notes；以下数字均来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；driver 单线程、`sched_setaffinity` + `taskset -c 6` 固定 CPU6；`flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行计时。
- **工具链**：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10（analyze.py）；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，经 `template/run_bench.sh` 运行；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 路径/字节数/SHA-256 校验通过。
- **硬件计数**：`perf_event_open` 可用（`hw_available=1`，instructions+cycles，exclude_kernel=1、exclude_hv=1）；`raw_samples.csv` 150 行 = 30 jobs × 5 rounds，全部 `hw_ok=1`。
- **负载快照**：run_before loadavg 2.06 1.09 0.69 → run_after 2.69 1.68 0.97（其他 agent 的构建/任务与本次共享机器；计时本身由 flock 串行，仅 CPU6 上计时）。

| label | 归属轮次 | 角色 | 源文件 | 支持布局（mask） |
|---|---|---|---|---|
| `r10_c99ref10` | 第 10 轮 | **主实现** | `research/qoi-next/c99ref10/qoi_next.h` | RGB24/RGBA32/I420/YUVA420P（`0xFF`） |
| `r09_c99ref` | 第 9 轮 | 对端轮次主实现（本报告同 run 对照保留） | `research/qoi-next/c99ref/qoi_next.h` | 四布局（`0xFF`） |
| `r09_yuv9` | 第 9 轮 | 可选 C++ 分布局对照（同 run 对照保留） | `research/qoi-next/yuv9/src/yuv9_codec.hpp` | I420（`0x44`） |
| `r09_alpha9` | 第 9 轮 | 可选 C++ 分布局对照（同 run 对照保留） | `research/qoi-next/alpha9/alpha9_buffers.hpp`（含 `qn_rgba9.hpp`/`qn_yuva9.hpp`/`qn_qna9_common.hpp`） | RGBA32/YUVA420P（`0xAA`） |
| `upstream_qoi` | 上游基线 | 对照 | `third_party/qoi.h`（模板预构建插件） | RGB24/RGBA32（`0x33`） |
| `upstream_qoy` | 上游基线 | 对照 | `third_party/qoy.h`（模板预构建插件，布局端到端） | I420/YUVA420P（`0xCC`） |

### B. 第 10 轮实现、配置与编译
- **主实现 `r10_c99ref10`**：`research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c` 仅包含 `c99ref10/qoi_next.h`（`#define QOI_NEXT_IMPLEMENTATION`），实现 C ABI `qnb_mask=0xFF`（四布局 encode+decode）。整图 public API：`int r = qoi_next_encode(raw, &d, &out, &out_size)` 返回 malloc 输出；`int r = qoi_next_decode(stream, size, &d, QOI_NEXT_KEEP, &out)` 返回 malloc 原始像素；`qnb_free=free`；不使用调用方预分配缓冲。
  - **容器/配置**：QNC2（magic `QNC2` + 1B layoutflags + ULEB128 width/height + LSB-first payload + 4B CRC-32），`d.colorspace=0`。layoutflags：RGB24 `0x00`、RGBA32 `0x04`（RGBA10 64 表 + 17-bit 单次 hint 引用）、I420 `0x01`（flags7 平面块编解码）、YUVA420P `0x0D`（四平面 + ROW_RUN 行包络：0=CODED_ROW、10=REPEAT_RUN+gamma(n)、11=CONST_RUN+值+gamma(n)）。
  - **YUVA420P flags 选择依据**：`c99ref10/qoi_next.h` 头注释明确 `desc.flags=QOI_NEXT_ROW_RUN(1)` 选择 SYNTAX=1 ROWRUN（layoutflags `0x0D`），`c99ref10/REPORT.md` §2.5/§3 将其列为本轮纳入正式核心的候选/正式配置；`qnref.c` 的 CLI 仅对 `yuvar` 传 `QOI_NEXT_ROW_RUN`（`yuva` 为 0x05 baseline）。本适配器按 lead 指定的正式主配置对 YUVA420P 传 `QOI_NEXT_ROW_RUN`，并在 decode 后断言 `d.flags == QOI_NEXT_ROW_RUN`（其余布局 flags=0）；RGB/RGBA/I420 编码 `d.flags=0`（头文件说明非 YUVA 非 0 将返回 `ERR_FLAGS`）。
  - 编译（-O2，C99，纯标量，无 SIMD/ISA 开关）：
    ```
    gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref10 \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r10_c99ref10.so \
      research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c
    ```
- **无 policy/dict/unpack/profile 选项**：`c99ref10` 只有 `width/height/format/colorspace/flags`；没有调用方缓冲/容量接口；无流式入口。W/H 限定 1..65536，超出返回 `ERR_LIMIT`；本 run 的 29 项均在范围内。
- **对端 `r09_c99ref`（同 run 对照）**：第 9 轮 C99 legacy 容器实现，四布局；I420 `flags=QOI_NEXT_YUV9_DEFAULT(7)`，RGB/RGBA/YUVA420P `flags=0`，`colorspace=0`，decode `QOI_NEXT_KEEP`。编译命令见第 9 轮 notes。
- **可选 `r09_yuv9`/`r09_alpha9`（同 run 对照）**：第 9 轮 C++ 分布局实现，`r09_yuv9` 仅 I420（flags=7，C++17），`r09_alpha9` 仅 RGBA32/YUVA420P（QNA9 v1，C++14 -DNDEBUG）；均为纯标量，具体见第 9 轮 notes。
- **上游基线**：`upstream_qoi` 为 `third_party/qoi.h` 的 RGB24/RGBA32（colorspace=0）；`upstream_qoy` 为 `third_party/qoy.h` I420/YUVA420P 布局端到端（计时内包含 planar↔原生 2×2 块布局转换及临时 malloc/free），`colorspace=0`。

### C. 验证与运行完整性
- `verify.csv` 共 **109** 行，全部 `encode_ok=1, decode_ok=1, roundtrip_ok=1, status=ok`（0 失败）。其中 `r10_c99ref10` **29/29**（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；对端第 9 轮 `r09_c99ref` 29/29、`r09_yuv9` 8/8、`r09_alpha9` 14/14；上游 `upstream_qoi` 14/14、`upstream_qoy` 15/15。合计 6 个 label。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log` 均存在；`analyze.py` 校验通过（`verify OK: rows=109; labels=6/6; summary rows=30`）。
- 回环：每个 plugin×layout×item 执行 encode→decode→与 raw 逐字节 memcmp；I420/YUVA420P 包含全部 chroma/alpha 平面。raw/stream 字节数合理（见下方码流汇总）。

### D. 第 10 轮结果（median MB/s，相对 upstream 为同 run 按 round 配对的比值中位数及 95% bootstrap CI）
| 实现 | 布局 | op | median MB/s | 相对 upstream | 95% CI | upstream MB/s | vs upstream 更快轮数 |
|---|---|---|---:|---:|---|---:|---:|
| r10_c99ref10 | RGB24 | encode | 71.76 | 0.200 | [0.186, 0.277] | 336.75 | 0/5 |
| r10_c99ref10 | RGB24 | decode | 101.33 | 0.186 | [0.154, 0.301] | 528.02 | 0/5 |
| r10_c99ref10 | RGBA32 | encode | 241.69 | 0.318 | [0.258, 0.358] | 805.50 | 0/5 |
| r10_c99ref10 | RGBA32 | decode | 349.62 | 0.246 | [0.204, 0.279] | 1434.65 | 0/5 |
| r10_c99ref10 | I420 | encode | 41.72 | 0.134 | [0.118, 0.174] | 288.94 | 0/5 |
| r10_c99ref10 | I420 | decode | 52.91 | 0.122 | [0.095, 0.139] | 421.09 | 0/5 |
| r10_c99ref10 | YUVA420P | encode | 223.98 | 0.422 | [0.297, 0.530] | 530.42 | 0/5 |
| r10_c99ref10 | YUVA420P | decode | 367.93 | 0.540 | [0.512, 0.695] | 667.62 | 0/5 |

- **码流**（`stream_sizes.csv` 汇总）：r10_c99ref10 RGB24 5,636,732 B（bpp 5.3733）/ RGBA32 402,285 B（1.2456）/ I420 3,803,167 B（2.6827）/ YUVA420P 385,226 B（0.6431）。上游：RGB24 6,440,631 B（6.1396）、RGBA32 515,474 B（1.5960）、I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。四个布局码流均小于上游；YUVA420P ROW_RUN 码流显著小于第 9 轮 483,053 B。
- **观测**：第 10 轮所有布局/操作均慢于上游 QOI/QOY（比值 0.122–0.540，`faster_rounds=0/5`）；无一项达到上游速度。该差距是研究实现与已优化上游编解码器的绝对值差，不应解读为第 10 轮自身的回归；同 run 的第 9 轮对照见下节。

### E. 与第 9 轮（`r09_c99ref`）的同 run 差异
- 下表为同 run 中位 MB/s 比值（r10/r09）及逐 round 配对胜出数（5 轮中 r10 更快的轮数；由 `raw_samples.csv` 计算，非模板 CI）：
| 布局 | op | r09_c99ref MB/s | r10_c99ref10 MB/s | 中位比 r10/r09 | 点估计变化 | r10 更快轮数 | 逐轮比值 |
|---|---|---:|---:|---:|---:|---:|---|
| RGB24 | encode | 82.31 | 71.76 | 0.799 | −12.8% | 1/5 | 1.083, 0.927, 0.749, 0.749, 0.799 |
| RGB24 | decode | 97.44 | 101.33 | 0.978 | +4.0% | 2/5 | 1.188, 1.445, 0.806, 0.797, 0.978 |
| RGBA32 | encode | 205.93 | 241.69 | 1.150 | +17.4% | 5/5 | 1.881, 1.024, 1.055, 1.150, 1.192 |
| RGBA32 | decode | 405.17 | 349.62 | 0.810 | −13.7% | 1/5 | 0.805, 0.782, 0.810, 1.026, 0.830 |
| I420 | encode | 49.25 | 41.72 | 0.858 | −15.3% | 1/5 | 0.757, 0.952, 0.858, 0.856, 1.003 |
| I420 | decode | 49.57 | 52.91 | 1.062 | +6.7% | 3/5 | 1.062, 0.779, 1.127, 1.222, 0.966 |
| YUVA420P | encode | 173.74 | 223.98 | 1.302 | +28.9% | 5/5 | 1.139, 1.054, 1.464, 1.384, 1.302 |
| YUVA420P | decode | 312.31 | 367.93 | 1.284 | +17.8% | 3/5 | 1.284, 0.998, 0.942, 1.349, 1.400 |

- **稳定的差异**：第 10 轮相对第 9 轮在 RGBA32 encode（5/5 更快，逐轮比值中位 +15.0%）与 YUVA420P encode（5/5 更快，+30.2%，对应 ROW_RUN 码流减小 20.25%）明显改善；RGB24 encode（1/5 更快，中位 −20.1%）、RGBA32 decode（1/5，−19.0%）、I420 encode（1/5，−14.2%）更慢。I420 decode、RGB24 decode、YUVA420P decode 逐轮结果混合（3/5、2/5、3/5），在 5 轮、CV 最高 19.5% 下不足以给出强结论。
- **码流大小差异**（r10 vs r9，29 项总和）：RGB24 5,636,732 vs 5,636,865（−133 B）；RGBA32 402,285 vs 413,307（−11,022 B，−2.67%）；I420 3,803,167 vs 3,803,319（−152 B）；YUVA420P 385,226 vs 483,053（−97,827 B，−20.25%）。第 9 轮 YUVA 码流大于上游 QOY（483,053 vs 416,389 B），第 10 轮 ROW_RUN 低于上游（385,226 B）。
- **第 9 轮可选 C++ 对照（同 run）**：`r09_yuv9` I420 中位 MB/s encode 48.64/decode 77.84；`r09_alpha9` RGBA32 280.03/674.68、YUVA420P 179.60/556.82；其码流字节与 `r09_c99ref` 对应布局完全相同（yuv9 I420 3,803,319；alpha9 RGBA 413,307、YUVA 483,053），相对第 9 轮主实现的差异属实现/适配层速度差异。完整表见 `reports/round09.md` 或 `reports/rounds09-10.md`。

### F. 限制与异常
- **非 SIMD 口径**：`r10_c99ref10` 为纯标量 C99（-O2，无 `-march=native`、无 `-mavx2/-msse3` 等 ISA 开关）；第 9 轮 C++ 对照 `r09_yuv9` 用 C++17、`r09_alpha9` 用 C++14，也均为标量，编译命令已在第 9 轮 notes 列出。
- **配置选择限制**：第 10 轮仅测 YUVA420P 正式 ROWRUN（0x0D，`desc.flags=1`），未测 baseline 0x05；RGB/RGBA/I420 flags=0（该实现禁止非 YUVA 非 0 flags）；`colorspace=0`；无 policy/dict/unpack 选项，无其他 profile 变体。
- **适配层开销**：`r10_c99ref10` 直接调用返回 malloc 的整图 public API，无额外拷贝；`qnb_free=free`。第 9 轮可选 yuv9/alpha9 在计时区间内使用 vector 并拷贝到 malloc 输出，会抬高其计时成本。
- **上游 QOY 口径**：`upstream_qoy` 计时内包含 planar↔QOY 原生块布局转换及临时缓冲 malloc/free（布局端到端），而 qoi-next C99 直接接受/返回 planar，不做布局转换；YUV 上游倍率不是纯 core 对比。
- **数值噪声**：5 rounds、每 sample 100 ms；本组全部 label/布局/操作 CV 范围 4.8%–19.5%；跨轮/可选对照为点估计 + 逐轮胜出数，未做配对 bootstrap CI；loadavg 2.06→2.69 表示同机其他构建/任务存在，虽然计时由 flock 串行在 CPU6，仍可能引入波动。
- **硬件计数局限**：全部样本 `hw_ok=1`，但 instructions/cycles 排除 kernel/hv 且包含 free、时钟读取等 harness 开销，未按 time_enabled/time_running 缩放，instr/B、cycles/B 仅近似参考；无不可用异常。
- **数据集局限**：固定 29 项均为 manifest 给定尺寸，未覆盖奇数宽高/边界尺寸；`c99ref10` 的 W/H 上限 65536 未在边界上测试（仅 manifest 项目验证通过）。
- **报告一致性**：`reports/round10.md`、`reports/round09.md`、`reports/rounds09-10.md` 均由同一 `results/rounds09-10` 生成（完整 6 插件 + 上游同 run 表）；标题仅标注重心，并非不同 run。
