# qoi-next 第 9–10 轮 benchmark 整组实测报告（同 run 对比）

- 生成时间（UTC）：2026-12-28T18:37:14Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds09-10`
- 轮次：09-10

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

（第 9–10 轮整组 notes；全部数字来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；单线程 driver 固定 CPU6（`taskset -c 6` + `sched_setaffinity`）；`flock -x` 串行计时；gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：一次 run 内含全部 6 个插件 + 2 个固定 upstream 插件；`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 校验通过；`hw_available=1`，150/150 样本 `hw_ok=1`；loadavg 2.06→2.69。
- **标签→轮次/角色**：
  - `r09_c99ref` — 第 9 轮**主实现**，`research/qoi-next/c99ref/qoi_next.h`，四布局，mask `0xFF`。
  - `r09_yuv9` — 第 9 轮可选 C++ 分布局对照，`research/qoi-next/yuv9/src/yuv9_codec.hpp`，仅 I420，mask `0x44`。
  - `r09_alpha9` — 第 9 轮可选 C++ 分布局对照，`research/qoi-next/alpha9/alpha9_buffers.hpp`（+`qn_rgba9.hpp`/`qn_yuva9.hpp`），仅 RGBA32/YUVA420P，mask `0xAA`。
  - `r10_c99ref10` — 第 10 轮**主实现**，`research/qoi-next/c99ref10/qoi_next.h`，四布局，mask `0xFF`。
  - `upstream_qoi` — 上游 `third_party/qoi.h`，RGB24/RGBA32，mask `0x33`（模板预构建）。
  - `upstream_qoy` — 上游 `third_party/qoy.h`，I420/YUVA420P，mask `0xCC`（模板预构建，布局端到端）。

### B. 配置、编译与适配摘要
- **第 9 轮 `r09_c99ref`**：legacy 容器（QNRG v1/QNA9 v1/QNY9 v2）；`desc.colorspace=0`；I420 `flags=QOI_NEXT_YUV9_DEFAULT(7)`，RGB/RGBA/YUVA420P `flags=0`；encode `qoi_next_encode(raw,&d,&n)` 返回 malloc 指针；decode `qoi_next_decode(stream,size,&d,QOI_NEXT_KEEP)`；`qnb_free=free`。编译：`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref -o bin/.../groups/g5/plugins/r09_c99ref.so research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c`。纯标量，无 SIMD/ISA 开关。
- **第 10 轮 `r10_c99ref10`**：QNC2 容器；`desc.colorspace=0`；RGB/RGBA/I420 `flags=0`，YUVA420P `flags=QOI_NEXT_ROW_RUN(1)` → layoutflags `0x0D`（正式 ROWRUN 配置，依据 `c99ref10/qoi_next.h` 头注释与 `c99ref10/REPORT.md` §2.5/§3；`qnref.c` 只对 `yuvar` 设置该 flags）；encode `qoi_next_encode(raw,&d,&out,&size)` 返回 int 并 malloc 输出；decode `qoi_next_decode(stream,size,&d,QOI_NEXT_KEEP,&out)`；`qnb_free=free`。编译：`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref10 -o bin/.../groups/g5/plugins/r10_c99ref10.so research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c`。纯标量，无 SIMD/ISA 开关。
- **可选 `r09_yuv9`**：`encodeI420(w,h,flags=7,RowSource&,ByteSink&)` / `decodeI420(stream,size,ByteSink&)`（QNY9 v2，仅 I420）；C++17（头文件使用 `inline constexpr` 变量；原 `run_all.sh` 用 C++20，C++17 可编译；非 SIMD）；编译：`g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv9/src -o bin/.../groups/g5/plugins/r09_yuv9.so research/qoi-next/bench-rounds/adapters/round09/r09_yuv9.cpp`。
- **可选 `r09_alpha9`**：`encode_rgba9_buffer`/`decode_rgba9_alloc`、`encode_yuva9_buffer`/`decode_yuva9_alloc`（QNA9 v1 legacy，固定 ALPHA flags）；仅 RGBA32/YUVA420P；C++14 `-DNDEBUG`（与 `alpha9/build.sh` 一致）；编译：`g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha9 -o bin/.../groups/g5/plugins/r09_alpha9.so research/qoi-next/bench-rounds/adapters/round09/r09_alpha9.cpp`。
- **统一 ABI/计时口径**：均为 public 整图 API；输出由插件 malloc、调用方在计时内 `qnb_free` 释放；不使用调用方预分配缓冲。C99 两实现直接返回 malloc 缓冲；yuv9/alpha9 在计时内用 vector 包装并拷贝到 malloc 输出（适配层开销计入）。无 policy/dict/unpack 选项；flags 选择如上。
- **上游口径**：`upstream_qoi` RGB24/RGBA32 colorspace=0；`upstream_qoy` I420/YUVA420P colorspace=0，布局端到端（计时内 planar↔QOY 原生 2×2 块布局转换 + 临时 malloc/free）。

### C. 验证与运行完整性
- `verify.csv` **109** 行全部 `status=ok`（encode_ok=decode_ok=roundtrip_ok=1）：r09_c99ref 29/29（RGB 7、RGBA 7、I420 8、YUVA 7）；r09_yuv9 8/8（I420）；r09_alpha9 14/14（RGBA 7、YUVA 7）；r10_c99ref10 29/29（四布局）；upstream_qoi 14/14；upstream_qoy 15/15。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json/csv`、`REPORT.md` 均在 `results/rounds09-10/`。`analyze.py` 三次调用均输出 `verify OK: rows=109; labels=6/6; summary rows=30`。

### D. 整组同 run 结果（median MB/s；括号内为相对 upstream 的配对中位倍率）
| 布局 | 实现 | encode MB/s (×upstream) | decode MB/s (×upstream) | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 336.75 (1.000) | 528.02 (1.000) | 6,440,631 | 6.1396 |
| RGB24 | r09_c99ref | 82.31 (0.250) | 97.44 (0.194) | 5,636,865 | 5.3734 |
| RGB24 | r10_c99ref10 | 71.76 (0.200) | 101.33 (0.186) | 5,636,732 | 5.3733 |
| RGBA32 | upstream_qoi | 805.50 (1.000) | 1434.65 (1.000) | 515,474 | 1.5960 |
| RGBA32 | r09_c99ref | 205.93 (0.253) | 405.17 (0.287) | 413,307 | 1.2797 |
| RGBA32 | r10_c99ref10 | 241.69 (0.318) | 349.62 (0.246) | 402,285 | 1.2456 |
| RGBA32 | r09_alpha9 | 280.03 (0.356) | 674.68 (0.446) | 413,307 | 1.2797 |
| I420 | upstream_qoy | 288.94 (1.000) | 421.09 (1.000) | 4,676,288 | 3.2986 |
| I420 | r09_c99ref | 49.25 (0.156) | 49.57 (0.120) | 3,803,319 | 2.6828 |
| I420 | r10_c99ref10 | 41.72 (0.134) | 52.91 (0.122) | 3,803,167 | 2.6827 |
| I420 | r09_yuv9 | 48.64 (0.137) | 77.84 (0.185) | 3,803,319 | 2.6828 |
| YUVA420P | upstream_qoy | 530.42 (1.000) | 667.62 (1.000) | 416,389 | 0.6952 |
| YUVA420P | r09_c99ref | 173.74 (0.324) | 312.31 (0.513) | 483,053 | 0.8065 |
| YUVA420P | r10_c99ref10 | 223.98 (0.422) | 367.93 (0.540) | 385,226 | 0.6431 |
| YUVA420P | r09_alpha9 | 179.60 (0.308) | 556.82 (0.801) | 483,053 | 0.8065 |

- 所有 qoi-next 插件的全部布局/操作均慢于上游（倍率中位 0.120–0.801，`faster_rounds=0/5`）；无任何布局/操作超过上游。上游 QOY 的 YUV 口径包含布局转换，且 qoi-next 为研究性标量实现，比较应强调同 run 内逐轮差异而非跨轮绝对数字。
- 码流方面：qoi-next 各实现 RGB/RGBA/I420 码流均小于上游；YUVA420P 上第 9 轮（r09_c99ref/r09_alpha9，483,053 B）大于上游 QOY（416,389 B），第 10 轮 ROWRUN（385,226 B）小于上游。

### E. 组内轮次/实现对比要点（同 run，点估计与逐轮配对胜出数）
- **r10_c99ref10 vs r09_c99ref（按布局/操作，逐轮 5 轮中 r10 更快轮数）**：
  - RGB24 encode 71.76 vs 82.31（中位比 0.799，r10 1/5 更快）→ 第 10 轮更慢；decode 101.33 vs 97.44（0.978，2/5）→ 混合。
  - RGBA32 encode 241.69 vs 205.93（1.150，5/5）→ 第 10 轮显著更快；decode 349.62 vs 405.17（0.810，1/5）→ 第 10 轮显著更慢。
  - I420 encode 41.72 vs 49.25（0.858，1/5）→ 第 10 轮更慢；decode 52.91 vs 49.57（1.062，3/5）→ 混合偏正。
  - YUVA420P encode 223.98 vs 173.74（1.302，5/5）→ 第 10 轮显著更快（对应 ROW_RUN 码流 −20.25%）；decode 367.93 vs 312.31（1.284，3/5）→ 正向但逐轮混合。
- **码流差异（r10 vs r9）**：RGB24 −133 B；RGBA32 −11,022 B（−2.67%）；I420 −152 B；YUVA420P −97,827 B（−20.25%）。
- **可选 C++ 对照 vs 第 9 轮 C99 主实现**：`r09_yuv9` I420 vs `r09_c99ref`：encode 48.64 vs 49.25（中位比 0.917，1/5，混合），decode 77.84 vs 49.57（1.551，5/5 更快），码流字节完全相同（3,803,319 B）。`r09_alpha9` vs `r09_c99ref`：RGBA32 encode 280.03 vs 205.93（1.309，5/5）、decode 674.68 vs 405.17（1.554，5/5）；YUVA420P encode 179.60 vs 173.74（0.997，2/5，混合）、decode 556.82 vs 312.31（1.692，5/5）；码流字节分别完全相同（RGBA 413,307 B、YUVA 483,053 B）。
- 结论：第 10 轮相对第 9 轮是**布局/操作相关**的混合变化（RGBA encode、YUVA encode 明确改善；RGB encode、RGBA decode、I420 encode 明确回退；其余混合）；不能概括为整体加速或整体回退。

### F. 限制与异常（整组）
- **非 SIMD**：四个插件全部纯标量（无 `-march=native`、无 ISA 开关）；C99 两实现用 `-std=c99`；`r09_yuv9` 因头文件 `inline constexpr` 变量用 C++17（原实现脚本用 C++20），`r09_alpha9` 用 C++14 `-DNDEBUG`。
- **配置覆盖有限**：第 9 轮 I420 仅测正式 flags=7（0..6 未测），YUVA flags 被实现忽略；第 10 轮 YUVA 仅测正式 ROWRUN 0x0D（baseline 0x05 未测），其余 flags=0；无 policy/dict/unpack/profile 变体。
- **适配层差异**：C99 主实现无额外拷贝；yuv9/alpha9 在计时内经过 vector 包装/拷贝，其速度包含适配层成本；所有插件输出均经 `qnb_free=free` 释放。
- **统计与噪声**：5 rounds、100 ms/sample，全部 label/布局/操作 CV 4.8%–19.5%；跨轮与可选对照为点估计 + 逐轮胜出数（非 bootstrap CI）；loadavg 2.06→2.69，虽计时 flock 串行在 CPU6，同机其它构建/任务仍可能带来波动；约 10% 以内差异不宜过度解读。
- **硬件计数**：可用（150/150 `hw_ok=1`），排除 kernel/hv 且包含 free/时钟等 harness 开销、未缩放，仅近似参考；无不可用异常。
- **数据集**：固定 29 项 manifest 尺寸，未覆盖奇数宽高/边界尺寸；报告复用同一 run，标题区分轮次/组仅为展示。
