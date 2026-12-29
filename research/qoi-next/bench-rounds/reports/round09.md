# qoi-next 第 9 轮 benchmark 实测报告（r09_c99ref 主实现，含第 10 轮同 run 对照）

- 生成时间（UTC）：2026-12-28T18:37:02Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds09-10`
- 轮次：09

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

（第 9 轮 notes；以下数字均来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；driver 单线程、`sched_setaffinity` + `taskset -c 6` 固定 CPU6；`flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行计时。
- **工具链**：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10（analyze.py）；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，经 `template/run_bench.sh` 运行；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 路径/字节数/SHA-256 校验通过。
- **硬件计数**：`perf_event_open` 可用（`hw_available=1`，instructions+cycles，exclude_kernel=1、exclude_hv=1）；`raw_samples.csv` 150 行 = 30 jobs × 5 rounds，全部 `hw_ok=1`。
- **负载快照**：run_before loadavg 2.06 1.09 0.69 → run_after 2.69 1.68 0.97（其他 agent 的构建/任务与本次共享机器；计时本身由 flock 串行，仅 CPU6 上计时）。

| label | 归属轮次 | 角色 | 源文件 | 支持布局（mask） |
|---|---|---|---|---|
| `r09_c99ref` | 第 9 轮 | **主实现** | `research/qoi-next/c99ref/qoi_next.h` | RGB24/RGBA32/I420/YUVA420P（`0xFF`） |
| `r09_yuv9` | 第 9 轮 | 可选 C++ 分布局对照 | `research/qoi-next/yuv9/src/yuv9_codec.hpp` | I420（`0x44`） |
| `r09_alpha9` | 第 9 轮 | 可选 C++ 分布局对照 | `research/qoi-next/alpha9/alpha9_buffers.hpp`（含 `qn_rgba9.hpp`/`qn_yuva9.hpp`/`qn_qna9_common.hpp`） | RGBA32/YUVA420P（`0xAA`） |
| `r10_c99ref10` | 第 10 轮 | 对端轮次主实现（本报告同 run 对照保留） | `research/qoi-next/c99ref10/qoi_next.h` | 四布局（`0xFF`） |
| `upstream_qoi` | 上游基线 | 对照 | `third_party/qoi.h`（模板预构建插件） | RGB24/RGBA32（`0x33`） |
| `upstream_qoy` | 上游基线 | 对照 | `third_party/qoy.h`（模板预构建插件，布局端到端） | I420/YUVA420P（`0xCC`） |

### B. 第 9 轮实现、配置与编译
- **主实现 `r09_c99ref`**：`research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c` 仅包含 `c99ref/qoi_next.h`（`#define QOI_NEXT_IMPLEMENTATION`），实现 C ABI `qnb_mask=0xFF`（四布局 encode+decode）。整图 public API：`qoi_next_encode(raw, &d, &n)` 返回 malloc 指针；`qoi_next_decode(stream, n, &d, QOI_NEXT_KEEP)` 返回 malloc 指针；`qnb_free=free`；不使用调用方预分配缓冲。配置：`d.width/height/format`，`d.colorspace=0`；`d.flags`：I420 用 `QOI_NEXT_YUV9_DEFAULT=7`，RGB/RGBA/YUVA420P 用 0（该实现忽略这三种格式的 flags）；decode `out_format=QOI_NEXT_KEEP`。旧容器 QNRG v1 / QNA9 v1 / QNY9 v2（非 QNC2）。无 policy/dict/unpack 选项。
  - 编译（-O2，C99，纯标量，无 SIMD/ISA 开关）：
    ```
    gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_c99ref.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c
    ```
- **可选 `r09_yuv9`**：`adapters/round09/r09_yuv9.cpp` 包装 `yuv9_codec.hpp`（QNY9 v2，仅 I420）；`encodeI420(w,h,flags=7,RowSource&,ByteSink&)`（flags bit0 短尾 GH + bit1 tag14 + bit2 row COPY）与 `decodeI420(stream,size,ByteSink&)`；编码/解码内部 vector 缓冲与最终拷贝到 malloc 的缓冲都计入计时；`qnb_free=free`。纯标量，无 SIMD/ISA 开关。使用 `-std=c++17`（头文件使用 `inline constexpr` 变量；原 `yuv9/src/run_all.sh` 用 `-std=c++20`，C++17 已可编译；未用 C++14 的原因即此）。仅 I420，其余布局 N/A。
    ```
    g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv9/src \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_yuv9.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_yuv9.cpp
    ```
- **可选 `r09_alpha9`**：`adapters/round09/r09_alpha9.cpp` 包装 `alpha9_buffers.hpp` 的整图 buffer API `encode_rgba9_buffer`/`decode_rgba9_alloc` 与 `encode_yuva9_buffer`/`decode_yuva9_alloc`（QNA9 v1 legacy 容器，固定 ALPHA flags）；输出 vector 拷贝到 malloc，`qnb_free=free`；仅 RGBA32/YUVA420P，其余布局 N/A。纯标量，无 SIMD/ISA 开关。使用 `-std=c++14 -DNDEBUG`（与该目录 `build.sh` 一致）。
    ```
    g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha9 \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_alpha9.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_alpha9.cpp
    ```
- **对端 `r10_c99ref10`（同 run 对照）**：第 10 轮 C99 QNC2 实现，四布局；RGB/RGBA/I420 `flags=0`，YUVA420P `flags=QOI_NEXT_ROW_RUN(1)`（layoutflags 0x0D，正式 ROWRUN 配置，见 `c99ref10/REPORT.md` §2.5/§3 与头注释；`qnref.c` 只对 `yuvar` 传该 flags）；`colorspace=0`；decode `QOI_NEXT_KEEP`。编译命令见第 10 轮 notes。
- **上游基线**：`upstream_qoi` 为 `third_party/qoi.h` 的 RGB24/RGBA32（colorspace=0）；`upstream_qoy` 为 `third_party/qoy.h` I420/YUVA420P，采用布局端到端口径（计时内包含 planar↔原生 2×2 块布局转换及临时缓冲 malloc/free），`colorspace=0`。二者均为模板预构建插件，非本组源码。

### C. 验证与运行完整性
- `verify.csv` 共 **109** 行，全部 `encode_ok=1, decode_ok=1, roundtrip_ok=1, status=ok`（0 失败）。其中 `r09_c99ref` 29/29（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；`r09_yuv9` 8/8（I420）；`r09_alpha9` 14/14（RGBA32 7、YUVA420P 7）；对端 `r10_c99ref10` 29/29；上游 `upstream_qoi` 14/14、`upstream_qoy` 15/15。合计 6 个 label。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log` 均存在；`analyze.py` 校验通过（`verify OK: rows=109; labels=6/6; summary rows=30`）。
- 回环：每个 plugin×layout×item 执行 encode→decode→与 raw 逐字节 memcmp；I420/YUVA420P 包含全部 chroma/alpha 平面。raw/stream 字节数合理（见下方码流汇总）。

### D. 第 9 轮结果（median MB/s，相对 upstream 为同 run 按 round 配对的比值中位数及 95% bootstrap CI）
| 实现 | 布局 | op | median MB/s | 相对 upstream | 95% CI | upstream MB/s | vs upstream 更快轮数 |
|---|---|---|---:|---:|---|---:|---:|
| r09_c99ref | RGB24 | encode | 82.31 | 0.250 | [0.207, 0.299] | 336.75 | 0/5 |
| r09_c99ref | RGB24 | decode | 97.44 | 0.194 | [0.177, 0.211] | 528.02 | 0/5 |
| r09_c99ref | RGBA32 | encode | 205.93 | 0.253 | [0.184, 0.300] | 805.50 | 0/5 |
| r09_c99ref | RGBA32 | decode | 405.17 | 0.287 | [0.245, 0.356] | 1434.65 | 0/5 |
| r09_c99ref | I420 | encode | 49.25 | 0.156 | [0.146, 0.174] | 288.94 | 0/5 |
| r09_c99ref | I420 | decode | 49.57 | 0.120 | [0.098, 0.127] | 421.09 | 0/5 |
| r09_c99ref | YUVA420P | encode | 173.74 | 0.324 | [0.261, 0.458] | 530.42 | 0/5 |
| r09_c99ref | YUVA420P | decode | 312.31 | 0.513 | [0.400, 0.555] | 667.62 | 0/5 |
| r09_yuv9(可选) | I420 | encode | 48.64 | 0.137 | [0.114, 0.172] | 288.94 | 0/5 |
| r09_yuv9(可选) | I420 | decode | 77.84 | 0.185 | [0.152, 0.213] | 421.09 | 0/5 |
| r09_alpha9(可选) | RGBA32 | encode | 280.03 | 0.356 | [0.309, 0.465] | 805.50 | 0/5 |
| r09_alpha9(可选) | RGBA32 | decode | 674.68 | 0.446 | [0.343, 0.570] | 1434.65 | 0/5 |
| r09_alpha9(可选) | YUVA420P | encode | 179.60 | 0.308 | [0.272, 0.457] | 530.42 | 0/5 |
| r09_alpha9(可选) | YUVA420P | decode | 556.82 | 0.801 | [0.679, 0.939] | 667.62 | 0/5 |

- **码流**（`stream_sizes.csv` 汇总）：r09_c99ref RGB24 5,636,865 B（bpp 5.3734）/ RGBA32 413,307 B（1.2797）/ I420 3,803,319 B（2.6828）/ YUVA420P 483,053 B（0.8065）；r09_yuv9 I420 3,803,319 B（与 r09_c99ref 完全相同）；r09_alpha9 RGBA32 413,307 B、YUVA420P 483,053 B（均与 r09_c99ref 相同）。上游：RGB24 6,440,631 B（6.1396）、RGBA32 515,474 B（1.5960）、I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。第 9 轮 YUVA 码流（483,053 B）大于上游 QOY（416,389 B）；其余布局小于上游。
- **观测**：第 9 轮所有插件在全部布局/操作上均慢于上游 QOI/QOY（比值 0.120–0.801，`faster_rounds=0/5`），无一项超过 1.0。这是“qoi-next 研究实现 vs 已优化上游编解码器”的绝对值差距，不代表同轮回归；同一 run 内跨轮对比见下节。

### E. 与第 10 轮（`r10_c99ref10`）的同 run 差异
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

- **稳定的差异**：第 10 轮 RGBA32 encode（5/5 更快，逐轮比值中位 +15.0%）与 YUVA420P encode（5/5 更快，+30.2%，ROW_RUN 码流减小）明显改善；第 10 轮 RGB24 encode（1/5 更快，中位 −20.1%）与 RGBA32 decode（1/5，中位 −19.0%）与 I420 encode（1/5，中位 −14.2%）更慢。I420 decode、RGB24 decode、YUVA420P decode 的逐轮结果混合（3/5、2/5、3/5），≤约 10% 量级的点差异在 5 轮、CV 最高 19.5% 的条件下不足以下强结论。
- **码流大小差异**（r10 vs r9，均为 29 项总和）：RGB24 5,636,732 vs 5,636,865（−133 B）；RGBA32 402,285 vs 413,307（−11,022 B，−2.67%）；I420 3,803,167 vs 3,803,319（−152 B）；YUVA420P 385,226 vs 483,053（−97,827 B，−20.25%）。第 10 轮 YUVA420P 的 bpp 0.6431 低于上游 QOY 的 0.6952，而第 9 轮为 0.8065。
- **可选 C++ 对照 vs 第 9 轮主实现（同 run，同码流字节）**：`r09_yuv9` I420 相对 `r09_c99ref` encode 中位比 0.917（1/5 更快，混合）、decode 1.551（5/5 更快）；`r09_alpha9` RGBA32 encode 1.309（5/5）、decode 1.554（5/5）；`r09_alpha9` YUVA420P encode 0.997（2/5，混合）、decode 1.692（5/5）。三者码流字节分别与 `r09_c99ref` 对应布局完全一致（yuv9 I420 3,803,319；alpha9 RGBA 413,307、YUVA 483,053），说明差异在运行实现/适配层而非码流格式。

### F. 限制与异常
- **非 SIMD 口径**：四个插件全部纯标量 C99/C++（无 `-march=native`、无 `-mavx2/-msse3` 等 ISA 开关）；`r09_yuv9` 用 C++17、`r09_alpha9` 用 C++14；编译命令已逐条列出。
- **None policy/dict/unpack**：第 9 轮 API 无 policy/dict/unpack/profile 选项；I420 flags 仅取正式推荐 7，未测 flags 0..6；YUVA 的 flags 被实现忽略。第 10 轮 YUVA 仅测正式 ROWRUN（0x0D），未测 baseline 0x05；其余 flags 固定 0。
- **适配层开销**：C99 两个主实现直接调用返回 malloc 的 public API；可选 yuv9/alpha9 用 C++ vector 包装并额外拷贝到 malloc 输出，该开销在计时区间内，比较时需注意。所有插件输出均由 `qnb_free=free` 释放，不使用预分配缓冲。
- **上游 QOY 口径**：`upstream_qoy` 含 planar↔QOY 原生 2×2 块布局转换与临时 malloc/free（布局端到端），而 qoi-next C99 直接接受/返回 planar，不做布局转换；因此 YUV 布局的上游倍率不能简单外推到“纯 codec core”对比。
- **数值噪声**：5 rounds、每 sample 100 ms；CV 范围 4.8%–19.5%（本组全部 label/布局/操作）；跨轮/可选对照的点估计与逐轮胜出数未做 bootstrap CI，且对端轮次与可选插件同 run 但并非按轮配对的 bootstrap 检验；CV 与负载（loadavg 2.06→2.69）限制了微小差异的判定。
- **硬件计数局限**：全部样本 `hw_ok=1`，但 instructions/cycles 排除 kernel/hv 且包含 free、时钟读取等 harness 开销，未按 time_enabled/time_running 缩放，instr/B、cycles/B 仅作近似参考；无不可用异常。
- **数据集局限**：固定 29 项均为 manifest 给定尺寸（该数据集 I420/YUVA 项目均为常规/偶宽高场景），未覆盖奇数宽高/边界尺寸；验证覆盖 4 布局但仅在 manifest 项目上。
- **报告一致性**：`reports/round09.md`、`reports/round10.md`、`reports/rounds09-10.md` 均由同一 `results/rounds09-10` 生成（完整 6 插件 + 上游同 run 表）；轮次标题只标注重心，不代表不同 run。
