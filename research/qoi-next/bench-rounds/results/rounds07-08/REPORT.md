# qoi-next 第 7–8 轮 benchmark 实测报告（整组）

- 生成时间（UTC）：2026-12-28T18:35:04Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds07-08`
- 轮次：07-08

## 结论摘要

- **RGB24**：r07_w8 encode 0.351×（95% CI 0.298–0.433，0/5 轮更快）；r07_gw8 encode 0.410×（95% CI 0.365–0.456，0/5 轮更快）；r08_rgb8 encode 0.291×（95% CI 0.262–0.334，0/5 轮更快）；r07_w8 decode 0.243×（95% CI 0.224–0.259，0/5 轮更快）；r07_gw8 decode 0.257×（95% CI 0.229–0.264，0/5 轮更快）；r08_rgb8 decode 0.323×（95% CI 0.285–0.400，0/5 轮更快）。
- **RGBA32**：无可用 upstream 配对结果。
- **I420**：r07_w8 encode 0.344×（95% CI 0.331–0.391，0/5 轮更快）；r07_gw8 encode 0.338×（95% CI 0.236–0.401，0/5 轮更快）；r08_yuv8 encode 0.138×（95% CI 0.099–0.151，0/5 轮更快）；r07_w8 decode 0.278×（95% CI 0.270–0.353，0/5 轮更快）；r07_gw8 decode 0.270×（95% CI 0.214–0.374，0/5 轮更快）；r08_yuv8 decode 0.201×（95% CI 0.165–0.235，0/5 轮更快）。
- **YUVA420P**：无可用 upstream 配对结果。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（100 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 100 ms（rounds=5）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:32:52Z。
- 运行前快照：time_utc=2026-12-28T18:32:31Z，loadavg=2.11 0.97 0.64 3/739 394764（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:33:10Z，loadavg=2.06 1.10 0.70 2/749 395072（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r07_w8 | rate8_w8 | 0x55 | research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=false (W8); I420 green_transform=false; block8 profile FLAG_BLOCK8=1; 32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD |
| r07_gw8 | rate8_gw8 | 0x55 | research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=true (GW8); I420 green_transform=false (equivalent to W8 for I420); block8 profile FLAG_BLOCK8=1; 32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD |
| r08_rgb8 | rgb8 | 0x11 | research/qoi-next/rgb8/qn_rgb8.hpp (round 8 C++17 scalar); RGB24 only; GROUP8 profile flags=0x01; 20B header + 12B tail + CRC32; streaming Encoder begin/push_row/finish over whole-image rows; growable adapter sink buffer (malloc/realloc); decode whole-image; no SIMD |
| r08_yuv8 | yuv8 | 0x44 | research/qoi-next/yuv8/src/yuv8_codec.hpp (round 8 scalar); I420 only; encodeI420/decodeI420 default CodecLimits (max_dimension=65536 max_raw_bytes=256MiB); flags=0; 20B header + 12B tail + CRC32; whole-image RowSource/ByteSink adapter; growable sink buffer; CodecError caught; C++20 build; no SIMD |

## 验证结果

- `verify.csv`：74 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：74 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 396.79 | 基线 | — | — | 16.76 | 10.25 | 6.140 | 13.96 |
| r07_w8 | 126.26 | 0.351× | [0.298, 0.433] | 0/5 | 60.73 | 31.79 | 7.036 | 8.40 |
| r07_gw8 | 152.18 | 0.410× | [0.365, 0.456] | 0/5 | 60.32 | 27.12 | 6.413 | 8.15 |
| r08_rgb8 | 111.51 | 0.291× | [0.262, 0.334] | 0/5 | 62.34 | 36.38 | 5.373 | 7.93 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 544.34 | 基线 | — | — | 10.70 | 7.23 | 6.140 | 12.75 |
| r07_w8 | 136.10 | 0.243× | [0.224, 0.259] | 0/5 | 66.72 | 30.02 | 7.036 | 13.03 |
| r07_gw8 | 139.45 | 0.257× | [0.229, 0.264] | 0/5 | 65.59 | 29.80 | 6.413 | 7.84 |
| r08_rgb8 | 186.89 | 0.323× | [0.285, 0.400] | 0/5 | 48.05 | 21.72 | 5.373 | 8.80 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1001.72 | 基线 | — | — | 8.19 | 4.16 | 1.596 | 3.92 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1736.24 | 基线 | — | — | 4.33 | 2.40 | 1.596 | 8.54 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 391.97 | 基线 | — | — | 19.72 | 10.34 | 3.299 | 6.52 |
| r07_w8 | 135.86 | 0.344× | [0.331, 0.391] | 0/5 | 60.83 | 30.27 | 3.561 | 2.42 |
| r07_gw8 | 138.75 | 0.338× | [0.236, 0.401] | 0/5 | 60.83 | 30.04 | 3.561 | 15.72 |
| r08_yuv8 | 52.24 | 0.138× | [0.099, 0.151] | 0/5 | 136.96 | 76.44 | 2.753 | 13.99 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 465.18 | 基线 | — | — | 15.75 | 8.76 | 3.299 | 13.21 |
| r07_w8 | 133.00 | 0.278× | [0.270, 0.353] | 0/5 | 68.25 | 30.78 | 3.561 | 8.03 |
| r07_gw8 | 138.50 | 0.270× | [0.214, 0.374] | 0/5 | 68.25 | 29.99 | 3.561 | 13.75 |
| r08_yuv8 | 88.48 | 0.201× | [0.165, 0.235] | 0/5 | 56.71 | 44.18 | 2.753 | 16.52 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 718.39 | 基线 | — | — | 12.26 | 5.79 | 0.695 | 6.18 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 829.05 | 基线 | — | — | 8.12 | 4.97 | 0.695 | 14.57 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r07_w8 | 7 | 25176552 | 7380918 | 7.036 |
| RGB24 | r07_gw8 | 7 | 25176552 | 6727676 | 6.413 |
| RGB24 | r08_rgb8 | 7 | 25176552 | 5636865 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r07_w8 | 8 | 17011956 | 5048781 | 3.561 |
| I420 | r07_gw8 | 8 | 17011956 | 5048781 | 3.561 |
| I420 | r08_yuv8 | 8 | 17011956 | 3903106 | 2.753 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |

## 与上游差距

- RGB24 encode：r07_w8 相对 upstream_qoi 中位倍率 0.351×（95% CI 0.298–0.433；0/5 轮中插件更快，整体更慢）；插件 median 126.26 MB/s，upstream median 396.79 MB/s。
- RGB24 encode：r07_gw8 相对 upstream_qoi 中位倍率 0.410×（95% CI 0.365–0.456；0/5 轮中插件更快，整体更慢）；插件 median 152.18 MB/s，upstream median 396.79 MB/s。
- RGB24 encode：r08_rgb8 相对 upstream_qoi 中位倍率 0.291×（95% CI 0.262–0.334；0/5 轮中插件更快，整体更慢）；插件 median 111.51 MB/s，upstream median 396.79 MB/s。
- RGB24 decode：r07_w8 相对 upstream_qoi 中位倍率 0.243×（95% CI 0.224–0.259；0/5 轮中插件更快，整体更慢）；插件 median 136.10 MB/s，upstream median 544.34 MB/s。
- RGB24 decode：r07_gw8 相对 upstream_qoi 中位倍率 0.257×（95% CI 0.229–0.264；0/5 轮中插件更快，整体更慢）；插件 median 139.45 MB/s，upstream median 544.34 MB/s。
- RGB24 decode：r08_rgb8 相对 upstream_qoi 中位倍率 0.323×（95% CI 0.285–0.400；0/5 轮中插件更快，整体更慢）；插件 median 186.89 MB/s，upstream median 544.34 MB/s。
- I420 encode：r07_w8 相对 upstream_qoy 中位倍率 0.344×（95% CI 0.331–0.391；0/5 轮中插件更快，整体更慢）；插件 median 135.86 MB/s，upstream median 391.97 MB/s。
- I420 encode：r07_gw8 相对 upstream_qoy 中位倍率 0.338×（95% CI 0.236–0.401；0/5 轮中插件更快，整体更慢）；插件 median 138.75 MB/s，upstream median 391.97 MB/s。
- I420 encode：r08_yuv8 相对 upstream_qoy 中位倍率 0.138×（95% CI 0.099–0.151；0/5 轮中插件更快，整体更慢）；插件 median 52.24 MB/s，upstream median 391.97 MB/s。
- I420 decode：r07_w8 相对 upstream_qoy 中位倍率 0.278×（95% CI 0.270–0.353；0/5 轮中插件更快，整体更慢）；插件 median 133.00 MB/s，upstream median 465.18 MB/s。
- I420 decode：r07_gw8 相对 upstream_qoy 中位倍率 0.270×（95% CI 0.214–0.374；0/5 轮中插件更快，整体更慢）；插件 median 138.50 MB/s，upstream median 465.18 MB/s。
- I420 decode：r08_yuv8 相对 upstream_qoy 中位倍率 0.201×（95% CI 0.165–0.235；0/5 轮中插件更快，整体更慢）；插件 median 88.48 MB/s，upstream median 465.18 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

本报告是**第 7–8 轮整组**（同一 run：`results/rounds07-08/`，6 插件含 upstream 基线）的合并视图；`reports/round07.md` 与 `reports/round08.md` 分别为两轮报告，基于同一结果目录生成。

### label 与轮次/实现映射
| label | 轮次 | 实现源文件 | 配置（flags/policy/dict/unpack） | SIMD | 支持布局 | mask |
|---|---|---|---|---|---|---|
| r07_w8 | 第 7 轮（主） | research/qoi-next/rate8/qn_rate8.hpp | RGB24 W8 green_transform=false（block8 FLAG_BLOCK8=1）；I420 green_transform=false；C++14 scalar；无 policy/dict/unpack；32B header+CRC32 | 否 | RGB24、I420 | 0x55 |
| r07_gw8 | 第 7 轮（变体） | research/qoi-next/rate8/qn_rate8.hpp | RGB24 GW8 green_transform=true；I420 同 W8（等价）；其余同 r07_w8 | 否 | RGB24、I420 | 0x55 |
| r08_rgb8 | 第 8 轮（主） | research/qoi-next/rgb8/qn_rgb8.hpp | RGB24 only；FLAG_GROUP8=0x01（唯一 v1 profile）；流式 Encoder begin/push_row/finish 整图拆行；20B header+12B tail+CRC32；C++17 scalar | 否 | RGB24 | 0x11 |
| r08_yuv8 | 第 8 轮（主） | research/qoi-next/yuv8/src/yuv8_codec.hpp | I420 only；encodeI420/decodeI420 默认 CodecLimits(65536 / 256MiB)，flags=0；整图 RowSource/ByteSink；CodecError 捕获；20B header+12B tail+CRC32；C++20 scalar | 否 | I420 | 0x44 |
| upstream_qoi | 基线 | third_party/qoi.h | RGB24/RGBA32；sRGB colorspace=0；public qoi_encode/qoi_decode；每次调用 malloc | 上游库自身 | RGB24、RGBA32 | 0x33 |
| upstream_qoy | 基线 | third_party/qoy.h | YCbCrA；I420/YUVA420P；布局端到端（planar↔原生 2×2 块转换含临时缓冲）；sRGB | 上游库自身 | I420、YUVA420P | 0xCC |

### 适配器与构建
- 适配器源码：`research/qoi-next/bench-rounds/adapters/round07/r07_rate8.cpp`、`adapters/round08/r08_rgb8.cpp`、`adapters/round08/r08_yuv8.cpp`。
- 构建脚本：`bin/qoi-next-research/build-bench-rounds/groups/g4/build.sh`；产物 `bin/qoi-next-research/build-bench-rounds/groups/g4/plugins/{r07_w8,r07_gw8,r08_rgb8,r08_yuv8}.so`。
- 编译统一 `-O2 -fPIC -shared -Wall -Wextra -DNDEBUG`，无 `-march=native`、无 SIMD/ISA 开关：rate8 `-std=c++14`（对齐 rate8/build.sh）；rgb8 `-std=c++17`（对齐 rgb8/build.sh）；yuv8 `-std=c++20`（对齐 yuv8/src/run_all.sh 官方口径，另加 `-DNDEBUG`，三头均无 assert 使用）。
- 输出分配口径：rate8 encode 由 adapter 一次 malloc 最坏上界 `32+N+ceil(3N/64)+8`、decode 精确 raw malloc；rgb8 经 Sink 写增长缓冲（初值 `raw+raw/8+4096`）、decode 精确 malloc；yuv8 经 ByteSink 写增长缓冲（初值 `raw+raw/16+4096`）、decode 写预分配精确 raw 缓冲；`qnb_free=free`；以上分配/free 均在计时调用内。

### 校验与配置核对
- 本次 run `verify.csv` 74 行全部 `status=ok`：r07_w8 15、r07_gw8 15、r08_rgb8 7、r08_yuv8 8、upstream_qoi 14、upstream_qoy 15；encode/decode/memcmp 全部通过。`raw_samples.csv` 100 行（20 jobs × 5 rounds）。
- 流字节配置核对（不引用历史性能数字）：rate8/results/streams.csv 同 id 项（RGB24 W8 3/3、GW8 3/3、I420 W8 4/4）与 adapter 字节一致；rgb8/results/rgb8_streams.csv 同 id 项 5/5 一致；yuv8 单一配置无同 id 历史行可对。

### 整组实测汇总（median MB/s；相对 upstream 为同 run 按 round 配对倍率中位数，95% bootstrap CI）
| 布局/操作 | upstream | r07_w8 | r07_gw8 | r08_rgb8 | r08_yuv8 |
|---|---:|---|---|---|---|
| RGB24 encode | upstream_qoi 396.79 | 126.26（0.351×，CI 0.298–0.433，0/5） | 152.18（0.410×，CI 0.365–0.456，0/5） | 111.51（0.291×，CI 0.262–0.334，0/5） | N/A（仅 I420） |
| RGB24 decode | upstream_qoi 544.34 | 136.10（0.243×，CI 0.224–0.259，0/5） | 139.45（0.257×，CI 0.229–0.264，0/5） | 186.89（0.323×，CI 0.285–0.400，0/5） | N/A |
| I420 encode | upstream_qoy 391.97 | 135.86（0.344×，CI 0.331–0.391，0/5） | 138.75（0.338×，CI 0.236–0.401，0/5） | N/A（仅 RGB24） | 52.24（0.138×，CI 0.099–0.151，0/5） |
| I420 decode | upstream_qoy 465.18 | 133.00（0.278×，CI 0.270–0.353，0/5） | 138.50（0.270×，CI 0.214–0.374，0/5） | N/A | 88.48（0.201×，CI 0.165–0.235，0/5） |
| RGBA32 enc/dec | upstream_qoi 1001.72 / 1736.24 | N/A | N/A | N/A | N/A |
| YUVA420P enc/dec | upstream_qoy 718.39 / 829.05 | N/A | N/A | N/A | N/A |

码流 bpp（同布局汇总）：RGB24 upstream_qoi 6.140、r07_w8 7.036、r07_gw8 6.413、r08_rgb8 5.373；I420 upstream_qoy 3.299、rate8（两 label）3.561、r08_yuv8 2.753。

### 组内轮次对比与结论要点
- **第 7 轮内部**：RGB24 上 GW8（r07_gw8）比 W8（r07_w8）encode 快 20.5%、码流小 8.9%，decode 差 2.5%（噪声）；I420 上两 label 同路径同码流（5,048,781 B），2–4% 差异在 CV 13.8–15.7% 内属噪声。
- **第 8 轮 vs 第 7 轮**：RGB24 上 r08_rgb8 decode 快 37.3%（vs r07_w8）、encode 慢 11.7%，码流 bpp 小 23.6%；I420 上 r08_yuv8 encode 0.384×、decode 0.665×（明显更慢），但 bpp 小 22.7%。
- **相对 upstream**：本组所有插件×支持布局×操作均慢于对应上游（0.138×–0.410×，所有对比 0/5 轮更快），且码流并不总是更小（如 rate8 RGB24 W8 bpp 7.036 > upstream_qoi 6.140）。
- **布局覆盖**：第 7/8 轮无 RGBA32/YUVA420P 实现；第 8 轮 rgb8/yuv8 分工覆盖 RGB24/I420；未强行构造不支持布局。

- **实测日期/环境**：2026-12-29（Asia/Shanghai）；driver `timestamp_utc=2026-12-28T18:32:52Z`；run_before（18:32:31Z）loadavg=`2.11 0.97 0.64`；run_after（18:33:10Z）loadavg=`2.06 1.10 0.70`。
- **主机/系统**：WSL2，`Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname `Desktop-ZgblKylin`，CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`，nproc=16；driver 固定 CPU6（`taskset -c 6` + `sched_setaffinity`），`run_bench.sh` 以 `flock` 独占 `bench.lock` 串行计时。
- **工具链**：gcc/g++ `(GCC) 16.2.1 20260810`，Python `3.14.10`；driver 为现成 `bin/qoi-next-research/build-bench-rounds/qnb_driver`（`driver_build_compiler=16.2.1 20260810`，build `Dec 29 2026 02:27:56`），upstream 插件为现成 `plugins/upstream_qoi.so`、`plugins/upstream_qoy.so`，本次未改动 template/manifests/已有源码。
- **统一配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；固定 29 项数据集（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；raw 合计 64,503,286 B），manifest 尺寸/SHA-256 校验通过；随机交错 Fisher–Yates(seed) 按 round 配对，`CLOCK_MONOTONIC_RAW`。
- **硬件计数**：`hw_requested=1`、`hw_available=1`；`perf_event_open` PERF_TYPE_HARDWARE instructions/cycles（exclude_kernel=1、exclude_hv=1），100/100 样本 `hw_ok=1`，无硬件计数不可用异常。instr/B、cycles/B 仅作近似参考（包含计时窗口内 free/时钟读取）。
- **校验**：`verify.csv` 共 74 行全部 `status=ok`（encode_ok=decode_ok=roundtrip_ok=1，逐项 encode→decode→memcmp 回环）：upstream_qoi 14（RGB24 7 + RGBA32 7）、upstream_qoy 15（I420 8 + YUVA420P 7）、r07_w8 15（RGB24 7 + I420 8）、r07_gw8 15（RGB24 7 + I420 8）、r08_rgb8 7（RGB24 7）、r08_yuv8 8（I420 8）。`raw_samples.csv` 100 行 = 20 jobs × 5 rounds。
- **上游基线口径**：upstream_qoi = `third_party/qoi.h` public `qoi_encode/qoi_decode`（RGB24/RGBA32，sRGB colorspace=0，每次调用 malloc）；upstream_qoy = `third_party/qoy.h` YCbCrA，I420/YUVA420P 布局端到端（计时调用内含 planar↔原生 2×2 块转换与临时缓冲 malloc/free，colorspace=sRGB）。

### 异常与限制
- **硬件计数**：可用（hw_available=1，100/100 hw_ok=1），无计数不可用异常。
- **性能异常标注**：r08_yuv8 I420 encode/decode 为全组最低（52.24 / 88.48 MB/s，encode instr/B 136.96 vs upstream_qoy 19.72），属第 8 轮 yuv8 实现真实表现；r07_gw8 的 I420 与 r07_w8 同码流，轮间差异属噪声；r08_rgb8 encode 最慢（111.51 MB/s，含逐行 push_row+finish 与增长缓冲 memcpy 的固有成本），decode 最快（186.89 MB/s）。
- **噪声**：run 期间 loadavg≈2.1/2.06，部分 job CV% 8–16%（最高 r08_yuv8 I420 decode 16.52%、r07_gw8 I420 encode 15.72%、upstream_qoi RGB24 encode 13.96%）；小差距不具判别力。
- **统计与口径**：rounds=5，bootstrap CI 仅反映本次 run 内 round 抽样，不稳定；跨 run/跨布局 MB/s 不可比；只测 public 整图 API（adapter 输出 malloc/free 计入）；cycles/B 未做 time_enabled/time_running 缩放；无预分配/多线程/硬件计数替代口径。
- **文件**：原始数据 `research/qoi-next/bench-rounds/results/rounds07-08/{verify.csv,stream_sizes.csv,raw_samples.csv,env.txt,run_before.txt,run_after.txt,driver.log,summary.json,summary.csv}`；报告 `reports/round07.md`、`reports/round08.md`、`reports/rounds07-08.md`；notes `reports/round07-notes.md`、`reports/round08-notes.md`、`reports/rounds07-08-notes.md`；适配器 `adapters/round07/`、`adapters/round08/`；构建产物与脚本在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g4/`。
