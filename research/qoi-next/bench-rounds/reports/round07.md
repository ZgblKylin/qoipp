# qoi-next 第 7 轮 benchmark 实测报告（第 7–8 轮同 run 对比）

- 生成时间（UTC）：2026-12-28T18:35:03Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/rounds07-08`
- 轮次：7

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

### 本组与 label 归属
- 本报告为**第 7–8 轮同一次 run**（结果目录 `research/qoi-next/bench-rounds/results/rounds07-08/`）的统计输出；全部 6 个插件（含 upstream 两个基线）在同一次 driver 进程中随机交错计时，按 round 配对，因此组内跨轮比较与上游倍率处于同一环境。
- **第 7 轮主实现 label**：`r07_w8`（plugin name `rate8_w8`，RGB24 W8 `green_transform=false`，主口径）、`r07_gw8`（`rate8_gw8`，RGB24 GW8 `green_transform=true` 变体）。两者均同时支持 I420（`green_transform=false`，两插件在该布局走同一路径、输出等价）。
- **同 run 对照**：`r08_rgb8`（第 8 轮 rgb8，RGB24）、`r08_yuv8`（第 8 轮 yuv8，I420）作为对方轮次插件保留在全部表格中；`upstream_qoi`（RGB24/RGBA32）、`upstream_qoy`（I420/YUVA420P）为基线。

### 实测日期、环境、工具链与统一口径
- **实测日期/环境**：2026-12-29（Asia/Shanghai）；driver `timestamp_utc=2026-12-28T18:32:52Z`；run_before（18:32:31Z）loadavg=`2.11 0.97 0.64`；run_after（18:33:10Z）loadavg=`2.06 1.10 0.70`。
- **主机/系统**：WSL2，`Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname `Desktop-ZgblKylin`，CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`，nproc=16；driver 固定 CPU6（`taskset -c 6` + `sched_setaffinity`），`run_bench.sh` 以 `flock` 独占 `bench.lock` 串行计时。
- **工具链**：gcc/g++ `(GCC) 16.2.1 20260810`，Python `3.14.10`；driver 为现成 `bin/qoi-next-research/build-bench-rounds/qnb_driver`（`driver_build_compiler=16.2.1 20260810`，build `Dec 29 2026 02:27:56`），upstream 插件为现成 `plugins/upstream_qoi.so`、`plugins/upstream_qoy.so`，本次未改动 template/manifests/已有源码。
- **统一配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；固定 29 项数据集（RGB24 7 项/25,176,552 B；RGBA32 7 项/10,335,248 B；I420 8 项/17,011,956 B；YUVA420P 7 项/11,979,530 B；raw 合计 64,503,286 B），manifest 尺寸/SHA-256 校验通过；随机交错 Fisher–Yates(seed) 按 round 配对，`CLOCK_MONOTONIC_RAW`。
- **硬件计数**：`hw_requested=1`、`hw_available=1`；`perf_event_open` PERF_TYPE_HARDWARE instructions/cycles（exclude_kernel=1、exclude_hv=1），100/100 样本 `hw_ok=1`，无硬件计数不可用异常。instr/B、cycles/B 仅作近似参考（包含计时窗口内 free/时钟读取）。
- **校验**：`verify.csv` 共 74 行全部 `status=ok`（encode_ok=decode_ok=roundtrip_ok=1，逐项 encode→decode→memcmp 回环）：upstream_qoi 14（RGB24 7 + RGBA32 7）、upstream_qoy 15（I420 8 + YUVA420P 7）、r07_w8 15（RGB24 7 + I420 8）、r07_gw8 15（RGB24 7 + I420 8）、r08_rgb8 7（RGB24 7）、r08_yuv8 8（I420 8）。`raw_samples.csv` 100 行 = 20 jobs × 5 rounds。
- **上游基线口径**：upstream_qoi = `third_party/qoi.h` public `qoi_encode/qoi_decode`（RGB24/RGBA32，sRGB colorspace=0，每次调用 malloc）；upstream_qoy = `third_party/qoy.h` YCbCrA，I420/YUVA420P 布局端到端（计时调用内含 planar↔原生 2×2 块转换与临时缓冲 malloc/free，colorspace=sRGB）。

### 第 7 轮源文件、配置与编译
- **源文件**：`research/qoi-next/rate8/qn_rate8.hpp`（命名空间 `qnrate8`，C++14 scalar，纯头文件）。
- **适配器**：`research/qoi-next/bench-rounds/adapters/round07/r07_rate8.cpp`（同一源码，宏 `QNB_RATE8_GREEN_TRANSFORM=0/1` 编为 `r07_w8.so` / `r07_gw8.so`）；构建脚本 `bin/qoi-next-research/build-bench-rounds/groups/g4/build.sh`（ignored）。
- **配置/flags/policy/dict/unpack**：layout RGB24=0、I420=1；唯一正式 profile 为 block8 `FLAG_BLOCK8=1`（W8/GW8 完整编解码）；无 policy/dict/unpack/options 开关。RGB24：`r07_w8` green_transform=false（W8，主），`r07_gw8` green_transform=true（GW8，`FLAG_GREEN_TRANSFORM=0x02`）；I420：两插件均 green_transform=false（该 flag 仅 RGB24 有效）。码流 = **32 B header**（magic `QNR8`、version 1、layout、flags、width、height、payload_bits、payload CRC32、header CRC32）+ LSB-first payload；decode 校验 header CRC32、payload CRC32、padding 与布局/尺寸。
- **out_cap / 输出分配**：encode API 由调用方提供 `out/out_cap`；adapter 按最坏上界一次性 `malloc`：`32 + N + ceil(3*N/64) + 8` 字节（N=raw 字节=三平面样本总数；每 8 样本块最多 3+64 bit，尾样本 8 bit；实测 29 项固定集全部满足，未触发二次分配），不收缩。decode：adapter 先按请求布局/尺寸 `malloc` 精确 raw 大小，调用 `qnrate8::decode` 后校验 header 的 width/height/layout 与请求一致。`qnb_free = free`；输出 malloc/free 计入计时调用。
- **是否 SIMD**：**否**，纯标量 C++14；源码无 intrinsics/`#pragma GCC target`，编译无 `-march=native`、无任何 ISA/SIMD 开关。
- **编译命令**（统一 `-O2 -fPIC -shared -Wall -Wextra -DNDEBUG`；`-DNDEBUG` 与 `rate8/build.sh` 官方口径一致）：
  - `g++ -O2 -fPIC -shared -Wall -Wextra -DNDEBUG -std=c++14 -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rate8 -o bin/qoi-next-research/build-bench-rounds/groups/g4/plugins/r07_w8.so research/qoi-next/bench-rounds/adapters/round07/r07_rate8.cpp`
  - `g++ -O2 -fPIC -shared -Wall -Wextra -DNDEBUG -std=c++14 -DQNB_RATE8_GREEN_TRANSFORM=1 -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rate8 -o .../r07_gw8.so research/qoi-next/bench-rounds/adapters/round07/r07_rate8.cpp`
- **支持布局/掩码**：`r07_w8`/`r07_gw8` 均 `mask=0x55` → RGB24、I420 的 encode+decode；**RGBA32、YUVA420P 为 N/A**（实现无 alpha，未硬造）。因此 RGBA32/YUVA420P 表中只有 upstream 基线行，无本组插件的相对 upstream 倍率。

### 校验与码流
- 本次 run 中 `r07_w8` 15 行（RGB24 7 + I420 8）、`r07_gw8` 15 行（RGB24 7 + I420 8）verify 全部 `ok`；全 run 74 行全部 `ok`。
- 码流总量（29 项固定集中本布局全部 item）：
  - RGB24：`r07_w8` 7,380,918 B（bpp 7.036）；`r07_gw8` 6,727,676 B（bpp 6.413）；upstream_qoi 6,440,631 B（bpp 6.140）；对照 `r08_rgb8` 5,636,865 B（bpp 5.373）。相对 upstream 码流：W8 +14.6%、GW8 +4.5%、r08_rgb8 −12.5%。
  - I420：`r07_w8` = `r07_gw8` = 5,048,781 B（bpp 3.561）；upstream_qoy 4,676,288 B（bpp 3.299）；对照 `r08_yuv8` 3,903,106 B（bpp 2.753）。相对 upstream：rate8 +8.0%、r08_yuv8 −16.5%。
- 配置交叉核对（仅比对流字节，不引用历史性能数字）：`rate8/results/streams.csv` 与本次数据集的同名项中，W8 RGB24 3/3、GW8 RGB24 3/3、W8 I420 4/4 的 `w8_bytes/gw8_bytes` 与 adapter 输出完全一致（其余为第 7/8 轮新增数据项，历史记录无同 id 行）；memcmp 回环覆盖本次全部 30 条第 7 轮 verify 行。

### 结果（本次 run 实测；median MB/s；相对 upstream 为同 run 按 round 配对倍率中位数）
| 布局/操作 | upstream median | `r07_w8` | `r07_gw8` | 同 run 对照 `r08_rgb8` / `r08_yuv8` |
|---|---:|---|---|---|
| RGB24 encode | upstream_qoi 396.79 | **126.26**（0.351×，CI 0.298–0.433，0/5 轮更快） | **152.18**（0.410×，CI 0.365–0.456，0/5） | r08_rgb8 111.51（0.291×，CI 0.262–0.334，0/5） |
| RGB24 decode | upstream_qoi 544.34 | **136.10**（0.243×，CI 0.224–0.259，0/5） | **139.45**（0.257×，CI 0.229–0.264，0/5） | r08_rgb8 186.89（0.323×，CI 0.285–0.400，0/5） |
| I420 encode | upstream_qoy 391.97 | **135.86**（0.344×，CI 0.331–0.391，0/5） | **138.75**（0.338×，CI 0.236–0.401，0/5） | r08_yuv8 52.24（0.138×，CI 0.099–0.151，0/5） |
| I420 decode | upstream_qoy 465.18 | **133.00**（0.278×，CI 0.270–0.353，0/5） | **138.50**（0.270×，CI 0.214–0.374，0/5） | r08_yuv8 88.48（0.201×，CI 0.165–0.235，0/5） |

- **第 7 轮内部**：RGB24 上 `r07_gw8` 比 `r07_w8` encode 中位快 20.5%（152.18 vs 126.26），decode 中位高 2.5%（139.45 vs 136.10，两者 CI 大幅重叠，按噪声看待）；GW8 码流比 W8 小 8.9%（bpp 6.413 vs 7.036）。I420 上两插件同路径同配置，码流完全相同（5,048,781 B），encode 138.75 vs 135.86（+2.1%）、decode 138.50 vs 133.00（+4.1%），落在本轮 CV 13.8–15.7% 波动内，属噪声，不作性能差异结论。
- **与第 8 轮（同 run 对照）**：RGB24 上 `r08_rgb8` 的 decode 比 `r07_w8` 快 37.3%（186.89 vs 136.10），但 encode 慢 11.7%（111.51 vs 126.26）；相对 `r07_gw8` 为 encode 慢 26.7%、decode 快 34.0%。I420 上 `r08_yuv8` 明显更慢：encode 仅为 `r07_w8` 的 0.384×（52.24 vs 135.86）、decode 为 0.665×（88.48 vs 133.00），但码流 bpp 小 22.7%（2.753 vs 3.561）。
- **与上游**：第 7 轮两个插件在 RGB24 与 I420 上均慢于对应 upstream（0.243×–0.410×，0/5 轮更快）；指令密度也印证：RGB24 encode instr/B 60.73（W8）/60.32（GW8）vs upstream_qoi 16.76；decode 66.72/65.59 vs upstream 10.70；I420 encode 60.83 vs upstream_qoy 19.72；decode 68.25 vs 15.75。
- **不可比项**：RGBA32、YUVA420P 仅存在 upstream 基线行（upstream_qoi RGBA32 encode/decode 1001.72/1736.24 MB/s；upstream_qoy YUVA420P 718.39/829.05 MB/s），本组插件不支持，不做比较。

### 异常与限制
- **布局覆盖限制**：第 7/8 轮四个实现均不支持 RGBA32/YUVA420P；rgb8 仅 RGB24、yuv8 仅 I420；rate8 不支持 NV12 之外的 RGBA/YUVA（本模板只测四布局，NV12 不在 ABI 内）。未为不支持布局编写转换或硬造指标。
- **性能异常说明**：`r07_w8`/`r07_gw8` 的 I420 路径完全等价，其 encode/decode 中位差（2–4%）与 CV 13.75–15.72% 同量级，属测量波动；`r08_yuv8` I420 encode 52.24 MB/s 为全组最慢（instr/B 136.96 vs upstream_qoy 19.72），decode 88.48 MB/s（CV 16.52%），为第 8 轮 yuv8 实现在本机标量编译下的真实表现（verify 全部通过、码流字节合理），非 adapter 失败。
- **噪声**：运行窗口 loadavg ≈2（同机其他 agent 构建/排队），部分 job CV% 达 8–16%（如 upstream_qoi RGB24 encode CV 13.96%、`r07_gw8` I420 encode CV 15.72%、`r08_yuv8` I420 decode CV 16.52%、upstream_qoy I420 decode CV 13.21%）；小于约 10% 的差距不具判别力。flock 串行 + CPU6 pin + 随机交错 + 按 round 配对用于压低漂移，但无法消除同机负载/频率效应。
- **统计限制**：rounds=5，95% bootstrap CI 仅反映本次 run 内按 round 的抽样波动，不稳定；跨 run、跨布局的 MB/s 不可直接比较（raw 字节定义不同），所有倍率均在同 run、同布局、同操作内比较。
- **口径限制**：只测 public 整图 API；rate8 的 encode 输出缓冲由 adapter 在计时内按最坏上界 malloc、decode 精确 malloc；rgb8/yuv8 的 adapter 细节见第 8 轮 notes。未测预分配/复用输出缓冲模式、多线程或硬件计数缩放修正（cycles/B 仅近似参考）。
