# qoi-next 全 14 轮主实现同 run 实测报告（master-all）

- 生成时间（UTC）：2026-12-28T18:45:57Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/master-all`
- 轮次：all

## 结论摘要

- **RGB24**：r01_proto encode 0.315×（95% CI 0.311–0.327，0/7 轮更快）；r02_tiers_full encode 1.865×（95% CI 1.617–1.979，7/7 轮更快）；r03_lean_tiers encode 2.994×（95% CI 2.854–3.175，7/7 轮更快）；r04_lean_hot encode 3.055×（95% CI 3.028–3.357，7/7 轮更快）；r05_alpha encode 2.960×（95% CI 2.645–3.165，7/7 轮更快）；r06_integrate_alpha encode 3.127×（95% CI 2.955–3.237，7/7 轮更快）；r07_w8 encode 0.334×（95% CI 0.279–0.344，0/7 轮更快）；r07_gw8 encode 0.358×（95% CI 0.337–0.362，0/7 轮更快）；r08_rgb8 encode 0.298×（95% CI 0.288–0.322，0/7 轮更快）；r09_c99ref encode 0.256×（95% CI 0.248–0.263，0/7 轮更快）；r10_c99ref10 encode 0.219×（95% CI 0.212–0.225，0/7 轮更快）；r11_c99ref11 encode 0.224×（95% CI 0.220–0.234，0/7 轮更快）；r12_c99ref12 encode 0.214×（95% CI 0.198–0.231，0/7 轮更快）；r13_copy799 encode 0.224×（95% CI 0.210–0.238，0/7 轮更快）；r14_c99ref14 encode 0.219×（95% CI 0.201–0.242，0/7 轮更快）；r01_proto decode 0.270×（95% CI 0.258–0.301，0/7 轮更快）；r02_tiers_full decode 1.054×（95% CI 0.973–1.063，4/7 轮更快）；r03_lean_tiers decode 1.489×（95% CI 1.342–1.680，7/7 轮更快）；r04_lean_hot decode 1.478×（95% CI 1.217–1.727，6/7 轮更快）；r05_alpha decode 1.506×（95% CI 1.266–1.647，7/7 轮更快）；r06_integrate_alpha decode 1.647×（95% CI 1.607–1.763，7/7 轮更快）；r07_w8 decode 0.239×（95% CI 0.225–0.276，0/7 轮更快）；r07_gw8 decode 0.255×（95% CI 0.244–0.285，0/7 轮更快）；r08_rgb8 decode 0.332×（95% CI 0.319–0.350，0/7 轮更快）；r09_c99ref decode 0.220×（95% CI 0.194–0.234，0/7 轮更快）；r10_c99ref10 decode 0.213×（95% CI 0.203–0.245，0/7 轮更快）；r11_c99ref11 decode 0.199×（95% CI 0.176–0.242，0/7 轮更快）；r12_c99ref12 decode 0.207×（95% CI 0.205–0.215，0/7 轮更快）；r13_copy799 decode 0.203×（95% CI 0.201–0.224，0/7 轮更快）；r14_c99ref14 decode 0.218×（95% CI 0.208–0.243，0/7 轮更快）。
- **RGBA32**：r01_proto encode 0.128×（95% CI 0.104–0.140，0/7 轮更快）；r05_alpha encode 3.562×（95% CI 3.371–3.723，7/7 轮更快）；r06_integrate_alpha encode 3.231×（95% CI 3.147–3.468，7/7 轮更快）；r09_c99ref encode 0.267×（95% CI 0.244–0.280，0/7 轮更快）；r10_c99ref10 encode 0.252×（95% CI 0.246–0.291，0/7 轮更快）；r11_c99ref11 encode 0.278×（95% CI 0.252–0.311，0/7 轮更快）；r12_c99ref12 encode 0.276×（95% CI 0.268–0.336，0/7 轮更快）；r13_copy799 encode 0.283×（95% CI 0.264–0.342，0/7 轮更快）；r14_c99ref14 encode 0.286×（95% CI 0.265–0.302，0/7 轮更快）；r01_proto decode 0.109×（95% CI 0.106–0.112，0/7 轮更快）；r05_alpha decode 1.989×（95% CI 1.948–2.058，7/7 轮更快）；r06_integrate_alpha decode 1.888×（95% CI 1.743–1.944，6/7 轮更快）；r09_c99ref decode 0.298×（95% CI 0.260–0.312，0/7 轮更快）；r10_c99ref10 decode 0.228×（95% CI 0.215–0.254，0/7 轮更快）；r11_c99ref11 decode 0.294×（95% CI 0.254–0.312，0/7 轮更快）；r12_c99ref12 decode 0.283×（95% CI 0.229–0.295，0/7 轮更快）；r13_copy799 decode 0.272×（95% CI 0.261–0.296，0/7 轮更快）；r14_c99ref14 decode 0.303×（95% CI 0.296–0.314，0/7 轮更快）。
- **I420**：r01_proto encode 0.256×（95% CI 0.240–0.297，0/7 轮更快）；r02_tiers_full encode 1.960×（95% CI 1.891–2.386，7/7 轮更快）；r03_lean_tiers encode 3.355×（95% CI 3.117–3.620，7/7 轮更快）；r04_lean_hot encode 3.436×（95% CI 2.999–4.031，7/7 轮更快）；r05_alpha encode 3.434×（95% CI 3.024–3.949，7/7 轮更快）；r06_integrate_alpha encode 3.135×（95% CI 3.047–3.769，7/7 轮更快）；r07_w8 encode 0.345×（95% CI 0.299–0.389，0/7 轮更快）；r07_gw8 encode 0.311×（95% CI 0.298–0.378，0/7 轮更快）；r08_yuv8 encode 0.137×（95% CI 0.120–0.157，0/7 轮更快）；r09_c99ref encode 0.143×（95% CI 0.136–0.160，0/7 轮更快）；r10_c99ref10 encode 0.134×（95% CI 0.129–0.153，0/7 轮更快）；r11_c99ref11 encode 0.107×（95% CI 0.091–0.128，0/7 轮更快）；r12_c99ref12 encode 0.135×（95% CI 0.122–0.149，0/7 轮更快）；r13_copy799 encode 0.131×（95% CI 0.126–0.155，0/7 轮更快）；r14_c99ref14 encode 0.134×（95% CI 0.119–0.149，0/7 轮更快）；r01_proto decode 0.368×（95% CI 0.350–0.379，0/7 轮更快）；r02_tiers_full decode 1.200×（95% CI 1.103–1.268，7/7 轮更快）；r03_lean_tiers decode 1.621×（95% CI 1.358–1.913，7/7 轮更快）；r04_lean_hot decode 1.913×（95% CI 1.837–1.972，7/7 轮更快）；r05_alpha decode 1.976×（95% CI 1.685–1.992，7/7 轮更快）；r06_integrate_alpha decode 1.764×（95% CI 1.659–2.069，7/7 轮更快）；r07_w8 decode 0.270×（95% CI 0.257–0.314，0/7 轮更快）；r07_gw8 decode 0.276×（95% CI 0.262–0.331，0/7 轮更快）；r08_yuv8 decode 0.202×（95% CI 0.200–0.216，0/7 轮更快）；r09_c99ref decode 0.138×（95% CI 0.114–0.145，0/7 轮更快）；r10_c99ref10 decode 0.115×（95% CI 0.107–0.117，0/7 轮更快）；r11_c99ref11 decode 0.119×（95% CI 0.116–0.146，0/7 轮更快）；r12_c99ref12 decode 0.139×（95% CI 0.122–0.161，0/7 轮更快）；r13_copy799 decode 0.121×（95% CI 0.119–0.122，0/7 轮更快）；r14_c99ref14 decode 0.184×（95% CI 0.154–0.199，0/7 轮更快）。
- **YUVA420P**：r01_proto encode 0.186×（95% CI 0.183–0.249，0/7 轮更快）；r05_alpha encode 4.449×（95% CI 4.289–5.222，7/7 轮更快）；r06_integrate_alpha encode 4.673×（95% CI 4.203–5.629，7/7 轮更快）；r09_c99ref encode 0.329×（95% CI 0.289–0.363，0/7 轮更快）；r10_c99ref10 encode 0.407×（95% CI 0.363–0.495，0/7 轮更快）；r11_c99ref11 encode 0.336×（95% CI 0.278–0.389，0/7 轮更快）；r12_c99ref12 encode 0.343×（95% CI 0.302–0.430，0/7 轮更快）；r13_copy799 encode 0.331×（95% CI 0.315–0.399，0/7 轮更快）；r14_c99ref14 encode 0.340×（95% CI 0.292–0.405，0/7 轮更快）；r01_proto decode 0.277×（95% CI 0.261–0.295，0/7 轮更快）；r05_alpha decode 3.888×（95% CI 3.643–4.068，7/7 轮更快）；r06_integrate_alpha decode 3.939×（95% CI 3.543–4.084，7/7 轮更快）；r09_c99ref decode 0.473×（95% CI 0.444–0.541，0/7 轮更快）；r10_c99ref10 decode 0.535×（95% CI 0.523–0.593，0/7 轮更快）；r11_c99ref11 decode 0.646×（95% CI 0.585–0.667，0/7 轮更快）；r12_c99ref12 decode 0.684×（95% CI 0.678–0.714，0/7 轮更快）；r13_copy799 decode 0.633×（95% CI 0.566–0.659，0/7 轮更快）；r14_c99ref14 decode 0.877×（95% CI 0.872–0.924，0/7 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（150 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 120 ms（rounds=7）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:42:46Z。
- 运行前快照：time_utc=2026-12-28T18:42:33Z，loadavg=0.22 0.98 0.97 1/719 398088（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T18:45:09Z，loadavg=0.95 1.00 0.99 1/713 398652（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| r01_proto | prototype | 0xFF | research/qoi-next/prototype/qoi_next_proto.h+.c; qn_options_default() = {dict=direct(1), diff2=1, rgb_transform=0, pred420=0, raw_skip=0, long_match=0, tag_group=0, swar=0, slice_rows=0}; RGB24/RGBA32/I420/YUVA420P; whole-image qn_encode/qn_decode; output malloc+free; C99 scalar |
| r02_tiers_full | tiers_fast | 0x55 | research/qoi-next/tiers-fast/qn_tier_encode.hpp+qn_tier_decode.hpp; RGB24/I420; dict=DIRECT(1), unpack=SCALAR, policy=TIERS_FULL (main); experimental stream flags=0x400\|dict\|DIFF2; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline) |
| r03_lean_tiers | lean-tiers | 0x55 | research/qoi-next/lean-tiers/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SCALAR; RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r04_lean_hot | lean-hot | 0x55 | research/qoi-next/lean-hot/qn_lean_{encode,decode}.hpp; policy=POLICY_2_4_5 (mask 0x0D); decode unpack=SCALAR; RGB24/I420; RGBA32/YUVA420P N/A; encode_frame/decode_frame |
| r05_alpha | qnalpha | 0xFF | research/qoi-next/alpha/qn_alpha_encode.hpp+qn_alpha_decode.hpp; RGB24/RGBA32/I420/YUVA420P; policy=POLICY_2_4_5(2, mask 0x0D), unpack=SCALAR; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags) |
| r06_integrate_alpha | qnint | 0xFF | research/qoi-next/integrate-alpha/qn_int_encode.hpp+qn_int_decode.hpp (canonical QNXC header from integrate-core/qn_canonical.hpp); RGB24/RGBA32/I420/YUVA420P; tier_mask=0x0D (canonical flags 0x8000000D), unpack=SCALAR; whole-image API; output malloc+free; C++14 (-O2, x86-64 SSE2 baseline, no extra ISA flags) |
| r07_w8 | rate8_w8 | 0x55 | research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=false (W8); I420 green_transform=false; block8 profile FLAG_BLOCK8=1; 32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD |
| r07_gw8 | rate8_gw8 | 0x55 | research/qoi-next/rate8/qn_rate8.hpp (round 7 C++14 scalar); RGB24 green_transform=true (GW8); I420 green_transform=false (equivalent to W8 for I420); block8 profile FLAG_BLOCK8=1; 32B header + payload/header CRC32; encode buffers allocated by adapter then freed via qnb_free; no SIMD |
| r08_rgb8 | rgb8 | 0x11 | research/qoi-next/rgb8/qn_rgb8.hpp (round 8 C++17 scalar); RGB24 only; GROUP8 profile flags=0x01; 20B header + 12B tail + CRC32; streaming Encoder begin/push_row/finish over whole-image rows; growable adapter sink buffer (malloc/realloc); decode whole-image; no SIMD |
| r08_yuv8 | yuv8 | 0x44 | research/qoi-next/yuv8/src/yuv8_codec.hpp (round 8 scalar); I420 only; encodeI420/decodeI420 default CodecLimits (max_dimension=65536 max_raw_bytes=256MiB); flags=0; 20B header + 12B tail + CRC32; whole-image RowSource/ByteSink adapter; growable sink buffer; CodecError caught; C++20 build; no SIMD |
| r09_c99ref | c99ref | 0xFF | research/qoi-next/c99ref/qoi_next.h (round 9, legacy QNRG/QNA9/QNY9); RGB/RGBA flags=0; I420 flags=QOI_NEXT_YUV9_DEFAULT(7); YUVA420P flags=0; colorspace=0; decode out_format=QOI_NEXT_KEEP; malloc whole-image API; C99 scalar |
| r10_c99ref10 | c99ref10 | 0xFF | research/qoi-next/c99ref10/qoi_next.h (round 10, QNC2); RGB/RGBA/I420 flags=0; YUVA420P flags=QOI_NEXT_ROW_RUN(1)->layoutflags 0x0D; colorspace=0; decode out_format=QOI_NEXT_KEEP; int-return malloc whole-image API; C99 scalar |
| r11_c99ref11 | c99ref11 | 0xFF | research/qoi-next/c99ref11/qoi_next.h; QNC2; RGB24/RGBA32/I420 desc.flags=0; YUVA420P desc.flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode QOI_NEXT_KEEP; whole-image malloc API; scalar C99 |
| r12_c99ref12 | c99ref12 | 0xFF | research/qoi-next/c99ref12/qoi_next.h; QNC2; RGB24/RGBA32/I420 desc.flags=0; YUVA420P desc.flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode QOI_NEXT_KEEP; whole-image malloc API; scalar C99 |
| r13_copy799 | copy799 | 0xFF | r13_copy799: copy799/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| r14_c99ref14 | c99ref14 | 0xFF | r14_c99ref14: c99ref14/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |

## 验证结果

- `verify.csv`：380 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：380 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 436.90 | 基线 | — | — | 16.76 | 9.47 | 6.140 | 6.54 |
| r01_proto | 135.68 | 0.315× | [0.311, 0.327] | 0/7 | 74.47 | 31.29 | 9.678 | 6.06 |
| r02_tiers_full | 782.36 | 1.865× | [1.617, 1.979] | 7/7 | 13.36 | 5.28 | 8.288 | 19.80 |
| r03_lean_tiers | 1324.96 | 2.994× | [2.854, 3.175] | 7/7 | 7.64 | 3.12 | 9.290 | 8.14 |
| r04_lean_hot | 1356.38 | 3.055× | [3.028, 3.357] | 7/7 | 7.64 | 3.02 | 9.290 | 5.63 |
| r05_alpha | 1251.47 | 2.960× | [2.645, 3.165] | 7/7 | 7.64 | 3.27 | 9.290 | 10.20 |
| r06_integrate_alpha | 1343.28 | 3.127× | [2.955, 3.237] | 7/7 | 7.61 | 3.02 | 9.290 | 8.60 |
| r07_w8 | 145.71 | 0.334× | [0.279, 0.344] | 0/7 | 60.73 | 28.21 | 7.036 | 12.54 |
| r07_gw8 | 150.03 | 0.358× | [0.337, 0.362] | 0/7 | 60.32 | 27.42 | 6.413 | 4.84 |
| r08_rgb8 | 128.92 | 0.298× | [0.288, 0.322] | 0/7 | 62.34 | 32.02 | 5.373 | 8.27 |
| r09_c99ref | 111.21 | 0.256× | [0.248, 0.263] | 0/7 | 78.92 | 37.06 | 5.373 | 4.74 |
| r10_c99ref10 | 95.17 | 0.219× | [0.212, 0.225] | 0/7 | 94.44 | 42.51 | 5.373 | 9.05 |
| r11_c99ref11 | 97.08 | 0.224× | [0.220, 0.234] | 0/7 | 87.85 | 42.66 | 5.373 | 8.36 |
| r12_c99ref12 | 95.40 | 0.214× | [0.198, 0.231] | 0/7 | 88.16 | 43.44 | 5.373 | 6.73 |
| r13_copy799 | 96.17 | 0.224× | [0.210, 0.238] | 0/7 | 88.31 | 43.33 | 5.373 | 3.87 |
| r14_c99ref14 | 92.70 | 0.219× | [0.201, 0.242] | 0/7 | 88.31 | 44.75 | 5.373 | 4.89 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 623.19 | 基线 | — | — | 10.70 | 6.62 | 6.140 | 7.53 |
| r01_proto | 166.81 | 0.270× | [0.258, 0.301] | 0/7 | 60.59 | 24.53 | 9.678 | 6.42 |
| r02_tiers_full | 636.60 | 1.054× | [0.973, 1.063] | 4/7 | 17.37 | 6.29 | 8.288 | 8.91 |
| r03_lean_tiers | 893.76 | 1.489× | [1.342, 1.680] | 7/7 | 12.17 | 4.57 | 9.290 | 8.99 |
| r04_lean_hot | 903.76 | 1.478× | [1.217, 1.727] | 6/7 | 12.17 | 4.56 | 9.290 | 24.59 |
| r05_alpha | 927.62 | 1.506× | [1.266, 1.647] | 7/7 | 11.49 | 4.47 | 9.290 | 10.58 |
| r06_integrate_alpha | 1032.32 | 1.647× | [1.607, 1.763] | 7/7 | 11.48 | 4.06 | 9.290 | 6.34 |
| r07_w8 | 150.26 | 0.239× | [0.225, 0.276] | 0/7 | 66.72 | 27.32 | 7.036 | 8.87 |
| r07_gw8 | 158.38 | 0.255× | [0.244, 0.285] | 0/7 | 65.59 | 26.14 | 6.413 | 11.36 |
| r08_rgb8 | 205.86 | 0.332× | [0.319, 0.350] | 0/7 | 48.05 | 20.07 | 5.373 | 5.15 |
| r09_c99ref | 142.38 | 0.220× | [0.194, 0.234] | 0/7 | 79.14 | 29.24 | 5.373 | 16.79 |
| r10_c99ref10 | 133.84 | 0.213× | [0.203, 0.245] | 0/7 | 84.54 | 30.82 | 5.373 | 15.52 |
| r11_c99ref11 | 128.01 | 0.199× | [0.176, 0.242] | 0/7 | 84.74 | 32.21 | 5.373 | 13.14 |
| r12_c99ref12 | 129.88 | 0.207× | [0.205, 0.215] | 0/7 | 84.11 | 31.60 | 5.373 | 7.01 |
| r13_copy799 | 129.57 | 0.203× | [0.201, 0.224] | 0/7 | 83.88 | 31.25 | 5.373 | 8.53 |
| r14_c99ref14 | 135.90 | 0.218× | [0.208, 0.243] | 0/7 | 66.93 | 30.03 | 5.373 | 3.50 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1094.57 | 基线 | — | — | 8.19 | 3.77 | 1.596 | 11.39 |
| r01_proto | 142.90 | 0.128× | [0.104, 0.140] | 0/7 | 65.67 | 29.27 | 5.805 | 18.64 |
| r05_alpha | 3774.64 | 3.562× | [3.371, 3.723] | 7/7 | 2.32 | 1.08 | 7.073 | 9.46 |
| r06_integrate_alpha | 3534.96 | 3.231× | [3.147, 3.468] | 7/7 | 2.32 | 1.16 | 7.073 | 11.68 |
| r09_c99ref | 275.98 | 0.267× | [0.244, 0.280] | 0/7 | 38.72 | 15.13 | 1.280 | 5.45 |
| r10_c99ref10 | 281.82 | 0.252× | [0.246, 0.291] | 0/7 | 24.49 | 14.46 | 1.246 | 10.71 |
| r11_c99ref11 | 297.70 | 0.278× | [0.252, 0.311] | 0/7 | 23.11 | 13.96 | 1.019 | 5.16 |
| r12_c99ref12 | 302.15 | 0.276× | [0.268, 0.336] | 0/7 | 23.19 | 13.56 | 1.019 | 3.72 |
| r13_copy799 | 298.05 | 0.283× | [0.264, 0.342] | 0/7 | 24.44 | 13.80 | 1.007 | 5.94 |
| r14_c99ref14 | 303.11 | 0.286× | [0.265, 0.302] | 0/7 | 24.44 | 13.69 | 1.007 | 6.84 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1894.09 | 基线 | — | — | 4.33 | 2.15 | 1.596 | 6.26 |
| r01_proto | 208.27 | 0.109× | [0.106, 0.112] | 0/7 | 52.85 | 19.70 | 5.805 | 6.93 |
| r05_alpha | 3802.37 | 1.989× | [1.948, 2.058] | 7/7 | 2.57 | 1.07 | 7.073 | 12.30 |
| r06_integrate_alpha | 3662.64 | 1.888× | [1.743, 1.944] | 6/7 | 2.56 | 1.14 | 7.073 | 25.05 |
| r09_c99ref | 570.02 | 0.298× | [0.260, 0.312] | 0/7 | 17.46 | 7.26 | 1.280 | 11.98 |
| r10_c99ref10 | 431.92 | 0.228× | [0.215, 0.254] | 0/7 | 19.89 | 9.17 | 1.246 | 11.71 |
| r11_c99ref11 | 551.89 | 0.294× | [0.254, 0.312] | 0/7 | 19.14 | 7.44 | 1.019 | 10.05 |
| r12_c99ref12 | 543.48 | 0.283× | [0.229, 0.295] | 0/7 | 19.17 | 7.62 | 1.019 | 22.70 |
| r13_copy799 | 516.19 | 0.272× | [0.261, 0.296] | 0/7 | 19.05 | 8.01 | 1.007 | 8.10 |
| r14_c99ref14 | 573.26 | 0.303× | [0.296, 0.314] | 0/7 | 17.28 | 7.25 | 1.007 | 7.51 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 438.72 | 基线 | — | — | 19.72 | 9.54 | 3.299 | 14.64 |
| r01_proto | 105.38 | 0.256× | [0.240, 0.297] | 0/7 | 74.21 | 38.08 | 4.831 | 11.68 |
| r02_tiers_full | 862.32 | 1.960× | [1.891, 2.386] | 7/7 | 10.60 | 4.82 | 4.201 | 5.08 |
| r03_lean_tiers | 1459.41 | 3.355× | [3.117, 3.620] | 7/7 | 5.50 | 2.86 | 4.694 | 8.72 |
| r04_lean_hot | 1439.55 | 3.436× | [2.999, 4.031] | 7/7 | 5.50 | 2.82 | 4.694 | 7.83 |
| r05_alpha | 1463.85 | 3.434× | [3.024, 3.949] | 7/7 | 5.44 | 2.76 | 4.694 | 9.26 |
| r06_integrate_alpha | 1396.27 | 3.135× | [3.047, 3.769] | 7/7 | 5.32 | 2.93 | 4.694 | 7.52 |
| r07_w8 | 140.89 | 0.345× | [0.299, 0.389] | 0/7 | 60.83 | 29.48 | 3.561 | 14.38 |
| r07_gw8 | 138.39 | 0.311× | [0.298, 0.378] | 0/7 | 60.83 | 29.77 | 3.561 | 12.46 |
| r08_yuv8 | 59.57 | 0.137× | [0.120, 0.157] | 0/7 | 136.96 | 70.07 | 2.753 | 11.08 |
| r09_c99ref | 61.18 | 0.143× | [0.136, 0.160] | 0/7 | 143.57 | 67.72 | 2.683 | 8.84 |
| r10_c99ref10 | 57.38 | 0.134× | [0.129, 0.153] | 0/7 | 160.39 | 71.31 | 2.683 | 5.78 |
| r11_c99ref11 | 44.28 | 0.107× | [0.091, 0.128] | 0/7 | 185.37 | 92.96 | 2.683 | 8.50 |
| r12_c99ref12 | 55.96 | 0.135× | [0.122, 0.149] | 0/7 | 154.19 | 72.81 | 2.683 | 6.54 |
| r13_copy799 | 57.27 | 0.131× | [0.126, 0.155] | 0/7 | 154.42 | 71.61 | 2.683 | 4.41 |
| r14_c99ref14 | 55.22 | 0.134× | [0.119, 0.149] | 0/7 | 154.46 | 75.00 | 2.683 | 15.91 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 515.59 | 基线 | — | — | 15.75 | 7.82 | 3.299 | 12.44 |
| r01_proto | 179.70 | 0.368× | [0.350, 0.379] | 0/7 | 54.74 | 23.00 | 4.831 | 20.91 |
| r02_tiers_full | 583.43 | 1.200× | [1.103, 1.268] | 7/7 | 15.70 | 7.16 | 4.201 | 6.73 |
| r03_lean_tiers | 805.80 | 1.621× | [1.358, 1.913] | 7/7 | 11.49 | 5.05 | 4.694 | 13.29 |
| r04_lean_hot | 1013.23 | 1.913× | [1.837, 1.972] | 7/7 | 10.27 | 4.07 | 4.694 | 17.82 |
| r05_alpha | 918.72 | 1.976× | [1.685, 1.992] | 7/7 | 10.27 | 4.33 | 4.694 | 7.81 |
| r06_integrate_alpha | 871.56 | 1.764× | [1.659, 2.069] | 7/7 | 10.38 | 4.70 | 4.694 | 5.10 |
| r07_w8 | 139.35 | 0.270× | [0.257, 0.314] | 0/7 | 68.25 | 30.00 | 3.561 | 8.35 |
| r07_gw8 | 139.57 | 0.276× | [0.262, 0.331] | 0/7 | 68.25 | 28.70 | 3.561 | 6.25 |
| r08_yuv8 | 107.55 | 0.202× | [0.200, 0.216] | 0/7 | 56.71 | 38.50 | 2.753 | 6.91 |
| r09_c99ref | 64.57 | 0.138× | [0.114, 0.145] | 0/7 | 129.70 | 63.26 | 2.683 | 7.80 |
| r10_c99ref10 | 58.49 | 0.115× | [0.107, 0.117] | 0/7 | 124.30 | 70.07 | 2.683 | 7.53 |
| r11_c99ref11 | 61.35 | 0.119× | [0.116, 0.146] | 0/7 | 124.62 | 66.82 | 2.683 | 2.31 |
| r12_c99ref12 | 68.37 | 0.139× | [0.122, 0.161] | 0/7 | 124.62 | 59.89 | 2.683 | 5.82 |
| r13_copy799 | 62.46 | 0.121× | [0.119, 0.122] | 0/7 | 124.39 | 66.63 | 2.683 | 7.68 |
| r14_c99ref14 | 90.89 | 0.184× | [0.154, 0.199] | 0/7 | 67.06 | 44.17 | 2.683 | 7.11 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 754.84 | 基线 | — | — | 12.26 | 5.38 | 0.695 | 14.13 |
| r01_proto | 152.96 | 0.186× | [0.183, 0.249] | 0/7 | 54.48 | 26.77 | 2.458 | 5.98 |
| r05_alpha | 3497.02 | 4.449× | [4.289, 5.222] | 7/7 | 2.08 | 1.19 | 2.732 | 8.89 |
| r06_integrate_alpha | 3527.20 | 4.673× | [4.203, 5.629] | 7/7 | 2.09 | 1.16 | 2.732 | 9.04 |
| r09_c99ref | 249.55 | 0.329× | [0.289, 0.363] | 0/7 | 34.21 | 16.16 | 0.806 | 16.89 |
| r10_c99ref10 | 312.29 | 0.407× | [0.363, 0.495] | 0/7 | 34.90 | 13.26 | 0.643 | 9.13 |
| r11_c99ref11 | 242.18 | 0.336× | [0.278, 0.389] | 0/7 | 37.79 | 16.96 | 0.613 | 12.32 |
| r12_c99ref12 | 262.04 | 0.343× | [0.302, 0.430] | 0/7 | 37.13 | 15.62 | 0.613 | 6.20 |
| r13_copy799 | 251.10 | 0.331× | [0.315, 0.399] | 0/7 | 37.24 | 16.58 | 0.613 | 7.79 |
| r14_c99ref14 | 256.29 | 0.340× | [0.292, 0.405] | 0/7 | 37.25 | 16.26 | 0.613 | 10.44 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 868.03 | 基线 | — | — | 8.12 | 4.74 | 0.695 | 8.76 |
| r01_proto | 247.22 | 0.277× | [0.261, 0.295] | 0/7 | 39.78 | 16.54 | 2.458 | 12.47 |
| r05_alpha | 3374.59 | 3.888× | [3.643, 4.068] | 7/7 | 2.80 | 1.23 | 2.732 | 3.93 |
| r06_integrate_alpha | 3206.29 | 3.939× | [3.543, 4.084] | 7/7 | 2.80 | 1.30 | 2.732 | 7.09 |
| r09_c99ref | 399.27 | 0.473× | [0.444, 0.541] | 0/7 | 21.53 | 10.21 | 0.806 | 7.86 |
| r10_c99ref10 | 482.79 | 0.535× | [0.523, 0.593] | 0/7 | 17.88 | 8.44 | 0.643 | 10.03 |
| r11_c99ref11 | 543.94 | 0.646× | [0.585, 0.667] | 0/7 | 15.79 | 7.55 | 0.613 | 5.86 |
| r12_c99ref12 | 589.58 | 0.684× | [0.678, 0.714] | 0/7 | 15.79 | 6.93 | 0.613 | 4.04 |
| r13_copy799 | 530.60 | 0.633× | [0.566, 0.659] | 0/7 | 15.76 | 7.85 | 0.613 | 9.44 |
| r14_c99ref14 | 768.78 | 0.877× | [0.872, 0.924] | 0/7 | 9.38 | 5.23 | 0.613 | 7.49 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r01_proto | 7 | 25176552 | 10152806 | 9.678 |
| RGB24 | r02_tiers_full | 7 | 25176552 | 8693892 | 8.288 |
| RGB24 | r03_lean_tiers | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r04_lean_hot | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r05_alpha | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r06_integrate_alpha | 7 | 25176552 | 9745306 | 9.290 |
| RGB24 | r07_w8 | 7 | 25176552 | 7380918 | 7.036 |
| RGB24 | r07_gw8 | 7 | 25176552 | 6727676 | 6.413 |
| RGB24 | r08_rgb8 | 7 | 25176552 | 5636865 | 5.373 |
| RGB24 | r09_c99ref | 7 | 25176552 | 5636865 | 5.373 |
| RGB24 | r10_c99ref10 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r11_c99ref11 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r12_c99ref12 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r13_copy799 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r14_c99ref14 | 7 | 25176552 | 5636732 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r01_proto | 7 | 10335248 | 1874964 | 5.805 |
| RGBA32 | r05_alpha | 7 | 10335248 | 2284304 | 7.073 |
| RGBA32 | r06_integrate_alpha | 7 | 10335248 | 2284304 | 7.073 |
| RGBA32 | r09_c99ref | 7 | 10335248 | 413307 | 1.280 |
| RGBA32 | r10_c99ref10 | 7 | 10335248 | 402285 | 1.246 |
| RGBA32 | r11_c99ref11 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r12_c99ref12 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r13_copy799 | 7 | 10335248 | 325177 | 1.007 |
| RGBA32 | r14_c99ref14 | 7 | 10335248 | 325177 | 1.007 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r01_proto | 8 | 17011956 | 6848206 | 4.831 |
| I420 | r02_tiers_full | 8 | 17011956 | 5955694 | 4.201 |
| I420 | r03_lean_tiers | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r04_lean_hot | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r05_alpha | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r06_integrate_alpha | 8 | 17011956 | 6653804 | 4.694 |
| I420 | r07_w8 | 8 | 17011956 | 5048781 | 3.561 |
| I420 | r07_gw8 | 8 | 17011956 | 5048781 | 3.561 |
| I420 | r08_yuv8 | 8 | 17011956 | 3903106 | 2.753 |
| I420 | r09_c99ref | 8 | 17011956 | 3803319 | 2.683 |
| I420 | r10_c99ref10 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r11_c99ref11 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r12_c99ref12 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r13_copy799 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r14_c99ref14 | 8 | 17011956 | 3803167 | 2.683 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r01_proto | 7 | 11979530 | 1471998 | 2.458 |
| YUVA420P | r05_alpha | 7 | 11979530 | 1636476 | 2.732 |
| YUVA420P | r06_integrate_alpha | 7 | 11979530 | 1636476 | 2.732 |
| YUVA420P | r09_c99ref | 7 | 11979530 | 483053 | 0.806 |
| YUVA420P | r10_c99ref10 | 7 | 11979530 | 385226 | 0.643 |
| YUVA420P | r11_c99ref11 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r12_c99ref12 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r13_copy799 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r14_c99ref14 | 7 | 11979530 | 367118 | 0.613 |

## 与上游差距

- RGB24 encode：r01_proto 相对 upstream_qoi 中位倍率 0.315×（95% CI 0.311–0.327；0/7 轮中插件更快，整体更慢）；插件 median 135.68 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r02_tiers_full 相对 upstream_qoi 中位倍率 1.865×（95% CI 1.617–1.979；7/7 轮中插件更快，整体更快）；插件 median 782.36 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r03_lean_tiers 相对 upstream_qoi 中位倍率 2.994×（95% CI 2.854–3.175；7/7 轮中插件更快，整体更快）；插件 median 1324.96 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r04_lean_hot 相对 upstream_qoi 中位倍率 3.055×（95% CI 3.028–3.357；7/7 轮中插件更快，整体更快）；插件 median 1356.38 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r05_alpha 相对 upstream_qoi 中位倍率 2.960×（95% CI 2.645–3.165；7/7 轮中插件更快，整体更快）；插件 median 1251.47 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r06_integrate_alpha 相对 upstream_qoi 中位倍率 3.127×（95% CI 2.955–3.237；7/7 轮中插件更快，整体更快）；插件 median 1343.28 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r07_w8 相对 upstream_qoi 中位倍率 0.334×（95% CI 0.279–0.344；0/7 轮中插件更快，整体更慢）；插件 median 145.71 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r07_gw8 相对 upstream_qoi 中位倍率 0.358×（95% CI 0.337–0.362；0/7 轮中插件更快，整体更慢）；插件 median 150.03 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r08_rgb8 相对 upstream_qoi 中位倍率 0.298×（95% CI 0.288–0.322；0/7 轮中插件更快，整体更慢）；插件 median 128.92 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.256×（95% CI 0.248–0.263；0/7 轮中插件更快，整体更慢）；插件 median 111.21 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.219×（95% CI 0.212–0.225；0/7 轮中插件更快，整体更慢）；插件 median 95.17 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.224×（95% CI 0.220–0.234；0/7 轮中插件更快，整体更慢）；插件 median 97.08 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.214×（95% CI 0.198–0.231；0/7 轮中插件更快，整体更慢）；插件 median 95.40 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r13_copy799 相对 upstream_qoi 中位倍率 0.224×（95% CI 0.210–0.238；0/7 轮中插件更快，整体更慢）；插件 median 96.17 MB/s，upstream median 436.90 MB/s。
- RGB24 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.219×（95% CI 0.201–0.242；0/7 轮中插件更快，整体更慢）；插件 median 92.70 MB/s，upstream median 436.90 MB/s。
- RGB24 decode：r01_proto 相对 upstream_qoi 中位倍率 0.270×（95% CI 0.258–0.301；0/7 轮中插件更快，整体更慢）；插件 median 166.81 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r02_tiers_full 相对 upstream_qoi 中位倍率 1.054×（95% CI 0.973–1.063；4/7 轮中插件更快，整体更快）；插件 median 636.60 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r03_lean_tiers 相对 upstream_qoi 中位倍率 1.489×（95% CI 1.342–1.680；7/7 轮中插件更快，整体更快）；插件 median 893.76 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r04_lean_hot 相对 upstream_qoi 中位倍率 1.478×（95% CI 1.217–1.727；6/7 轮中插件更快，整体更快）；插件 median 903.76 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r05_alpha 相对 upstream_qoi 中位倍率 1.506×（95% CI 1.266–1.647；7/7 轮中插件更快，整体更快）；插件 median 927.62 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r06_integrate_alpha 相对 upstream_qoi 中位倍率 1.647×（95% CI 1.607–1.763；7/7 轮中插件更快，整体更快）；插件 median 1032.32 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r07_w8 相对 upstream_qoi 中位倍率 0.239×（95% CI 0.225–0.276；0/7 轮中插件更快，整体更慢）；插件 median 150.26 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r07_gw8 相对 upstream_qoi 中位倍率 0.255×（95% CI 0.244–0.285；0/7 轮中插件更快，整体更慢）；插件 median 158.38 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r08_rgb8 相对 upstream_qoi 中位倍率 0.332×（95% CI 0.319–0.350；0/7 轮中插件更快，整体更慢）；插件 median 205.86 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.220×（95% CI 0.194–0.234；0/7 轮中插件更快，整体更慢）；插件 median 142.38 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.213×（95% CI 0.203–0.245；0/7 轮中插件更快，整体更慢）；插件 median 133.84 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.199×（95% CI 0.176–0.242；0/7 轮中插件更快，整体更慢）；插件 median 128.01 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.207×（95% CI 0.205–0.215；0/7 轮中插件更快，整体更慢）；插件 median 129.88 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r13_copy799 相对 upstream_qoi 中位倍率 0.203×（95% CI 0.201–0.224；0/7 轮中插件更快，整体更慢）；插件 median 129.57 MB/s，upstream median 623.19 MB/s。
- RGB24 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.218×（95% CI 0.208–0.243；0/7 轮中插件更快，整体更慢）；插件 median 135.90 MB/s，upstream median 623.19 MB/s。
- RGBA32 encode：r01_proto 相对 upstream_qoi 中位倍率 0.128×（95% CI 0.104–0.140；0/7 轮中插件更快，整体更慢）；插件 median 142.90 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r05_alpha 相对 upstream_qoi 中位倍率 3.562×（95% CI 3.371–3.723；7/7 轮中插件更快，整体更快）；插件 median 3774.64 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r06_integrate_alpha 相对 upstream_qoi 中位倍率 3.231×（95% CI 3.147–3.468；7/7 轮中插件更快，整体更快）；插件 median 3534.96 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.267×（95% CI 0.244–0.280；0/7 轮中插件更快，整体更慢）；插件 median 275.98 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.252×（95% CI 0.246–0.291；0/7 轮中插件更快，整体更慢）；插件 median 281.82 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.278×（95% CI 0.252–0.311；0/7 轮中插件更快，整体更慢）；插件 median 297.70 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.276×（95% CI 0.268–0.336；0/7 轮中插件更快，整体更慢）；插件 median 302.15 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r13_copy799 相对 upstream_qoi 中位倍率 0.283×（95% CI 0.264–0.342；0/7 轮中插件更快，整体更慢）；插件 median 298.05 MB/s，upstream median 1094.57 MB/s。
- RGBA32 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.286×（95% CI 0.265–0.302；0/7 轮中插件更快，整体更慢）；插件 median 303.11 MB/s，upstream median 1094.57 MB/s。
- RGBA32 decode：r01_proto 相对 upstream_qoi 中位倍率 0.109×（95% CI 0.106–0.112；0/7 轮中插件更快，整体更慢）；插件 median 208.27 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r05_alpha 相对 upstream_qoi 中位倍率 1.989×（95% CI 1.948–2.058；7/7 轮中插件更快，整体更快）；插件 median 3802.37 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r06_integrate_alpha 相对 upstream_qoi 中位倍率 1.888×（95% CI 1.743–1.944；6/7 轮中插件更快，整体更快）；插件 median 3662.64 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.298×（95% CI 0.260–0.312；0/7 轮中插件更快，整体更慢）；插件 median 570.02 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.228×（95% CI 0.215–0.254；0/7 轮中插件更快，整体更慢）；插件 median 431.92 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r11_c99ref11 相对 upstream_qoi 中位倍率 0.294×（95% CI 0.254–0.312；0/7 轮中插件更快，整体更慢）；插件 median 551.89 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.283×（95% CI 0.229–0.295；0/7 轮中插件更快，整体更慢）；插件 median 543.48 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r13_copy799 相对 upstream_qoi 中位倍率 0.272×（95% CI 0.261–0.296；0/7 轮中插件更快，整体更慢）；插件 median 516.19 MB/s，upstream median 1894.09 MB/s。
- RGBA32 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.303×（95% CI 0.296–0.314；0/7 轮中插件更快，整体更慢）；插件 median 573.26 MB/s，upstream median 1894.09 MB/s。
- I420 encode：r01_proto 相对 upstream_qoy 中位倍率 0.256×（95% CI 0.240–0.297；0/7 轮中插件更快，整体更慢）；插件 median 105.38 MB/s，upstream median 438.72 MB/s。
- I420 encode：r02_tiers_full 相对 upstream_qoy 中位倍率 1.960×（95% CI 1.891–2.386；7/7 轮中插件更快，整体更快）；插件 median 862.32 MB/s，upstream median 438.72 MB/s。
- I420 encode：r03_lean_tiers 相对 upstream_qoy 中位倍率 3.355×（95% CI 3.117–3.620；7/7 轮中插件更快，整体更快）；插件 median 1459.41 MB/s，upstream median 438.72 MB/s。
- I420 encode：r04_lean_hot 相对 upstream_qoy 中位倍率 3.436×（95% CI 2.999–4.031；7/7 轮中插件更快，整体更快）；插件 median 1439.55 MB/s，upstream median 438.72 MB/s。
- I420 encode：r05_alpha 相对 upstream_qoy 中位倍率 3.434×（95% CI 3.024–3.949；7/7 轮中插件更快，整体更快）；插件 median 1463.85 MB/s，upstream median 438.72 MB/s。
- I420 encode：r06_integrate_alpha 相对 upstream_qoy 中位倍率 3.135×（95% CI 3.047–3.769；7/7 轮中插件更快，整体更快）；插件 median 1396.27 MB/s，upstream median 438.72 MB/s。
- I420 encode：r07_w8 相对 upstream_qoy 中位倍率 0.345×（95% CI 0.299–0.389；0/7 轮中插件更快，整体更慢）；插件 median 140.89 MB/s，upstream median 438.72 MB/s。
- I420 encode：r07_gw8 相对 upstream_qoy 中位倍率 0.311×（95% CI 0.298–0.378；0/7 轮中插件更快，整体更慢）；插件 median 138.39 MB/s，upstream median 438.72 MB/s。
- I420 encode：r08_yuv8 相对 upstream_qoy 中位倍率 0.137×（95% CI 0.120–0.157；0/7 轮中插件更快，整体更慢）；插件 median 59.57 MB/s，upstream median 438.72 MB/s。
- I420 encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.143×（95% CI 0.136–0.160；0/7 轮中插件更快，整体更慢）；插件 median 61.18 MB/s，upstream median 438.72 MB/s。
- I420 encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.134×（95% CI 0.129–0.153；0/7 轮中插件更快，整体更慢）；插件 median 57.38 MB/s，upstream median 438.72 MB/s。
- I420 encode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.107×（95% CI 0.091–0.128；0/7 轮中插件更快，整体更慢）；插件 median 44.28 MB/s，upstream median 438.72 MB/s。
- I420 encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.135×（95% CI 0.122–0.149；0/7 轮中插件更快，整体更慢）；插件 median 55.96 MB/s，upstream median 438.72 MB/s。
- I420 encode：r13_copy799 相对 upstream_qoy 中位倍率 0.131×（95% CI 0.126–0.155；0/7 轮中插件更快，整体更慢）；插件 median 57.27 MB/s，upstream median 438.72 MB/s。
- I420 encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.134×（95% CI 0.119–0.149；0/7 轮中插件更快，整体更慢）；插件 median 55.22 MB/s，upstream median 438.72 MB/s。
- I420 decode：r01_proto 相对 upstream_qoy 中位倍率 0.368×（95% CI 0.350–0.379；0/7 轮中插件更快，整体更慢）；插件 median 179.70 MB/s，upstream median 515.59 MB/s。
- I420 decode：r02_tiers_full 相对 upstream_qoy 中位倍率 1.200×（95% CI 1.103–1.268；7/7 轮中插件更快，整体更快）；插件 median 583.43 MB/s，upstream median 515.59 MB/s。
- I420 decode：r03_lean_tiers 相对 upstream_qoy 中位倍率 1.621×（95% CI 1.358–1.913；7/7 轮中插件更快，整体更快）；插件 median 805.80 MB/s，upstream median 515.59 MB/s。
- I420 decode：r04_lean_hot 相对 upstream_qoy 中位倍率 1.913×（95% CI 1.837–1.972；7/7 轮中插件更快，整体更快）；插件 median 1013.23 MB/s，upstream median 515.59 MB/s。
- I420 decode：r05_alpha 相对 upstream_qoy 中位倍率 1.976×（95% CI 1.685–1.992；7/7 轮中插件更快，整体更快）；插件 median 918.72 MB/s，upstream median 515.59 MB/s。
- I420 decode：r06_integrate_alpha 相对 upstream_qoy 中位倍率 1.764×（95% CI 1.659–2.069；7/7 轮中插件更快，整体更快）；插件 median 871.56 MB/s，upstream median 515.59 MB/s。
- I420 decode：r07_w8 相对 upstream_qoy 中位倍率 0.270×（95% CI 0.257–0.314；0/7 轮中插件更快，整体更慢）；插件 median 139.35 MB/s，upstream median 515.59 MB/s。
- I420 decode：r07_gw8 相对 upstream_qoy 中位倍率 0.276×（95% CI 0.262–0.331；0/7 轮中插件更快，整体更慢）；插件 median 139.57 MB/s，upstream median 515.59 MB/s。
- I420 decode：r08_yuv8 相对 upstream_qoy 中位倍率 0.202×（95% CI 0.200–0.216；0/7 轮中插件更快，整体更慢）；插件 median 107.55 MB/s，upstream median 515.59 MB/s。
- I420 decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.138×（95% CI 0.114–0.145；0/7 轮中插件更快，整体更慢）；插件 median 64.57 MB/s，upstream median 515.59 MB/s。
- I420 decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.115×（95% CI 0.107–0.117；0/7 轮中插件更快，整体更慢）；插件 median 58.49 MB/s，upstream median 515.59 MB/s。
- I420 decode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.119×（95% CI 0.116–0.146；0/7 轮中插件更快，整体更慢）；插件 median 61.35 MB/s，upstream median 515.59 MB/s。
- I420 decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.139×（95% CI 0.122–0.161；0/7 轮中插件更快，整体更慢）；插件 median 68.37 MB/s，upstream median 515.59 MB/s。
- I420 decode：r13_copy799 相对 upstream_qoy 中位倍率 0.121×（95% CI 0.119–0.122；0/7 轮中插件更快，整体更慢）；插件 median 62.46 MB/s，upstream median 515.59 MB/s。
- I420 decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.184×（95% CI 0.154–0.199；0/7 轮中插件更快，整体更慢）；插件 median 90.89 MB/s，upstream median 515.59 MB/s。
- YUVA420P encode：r01_proto 相对 upstream_qoy 中位倍率 0.186×（95% CI 0.183–0.249；0/7 轮中插件更快，整体更慢）；插件 median 152.96 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r05_alpha 相对 upstream_qoy 中位倍率 4.449×（95% CI 4.289–5.222；7/7 轮中插件更快，整体更快）；插件 median 3497.02 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r06_integrate_alpha 相对 upstream_qoy 中位倍率 4.673×（95% CI 4.203–5.629；7/7 轮中插件更快，整体更快）；插件 median 3527.20 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.329×（95% CI 0.289–0.363；0/7 轮中插件更快，整体更慢）；插件 median 249.55 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.407×（95% CI 0.363–0.495；0/7 轮中插件更快，整体更慢）；插件 median 312.29 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.336×（95% CI 0.278–0.389；0/7 轮中插件更快，整体更慢）；插件 median 242.18 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.343×（95% CI 0.302–0.430；0/7 轮中插件更快，整体更慢）；插件 median 262.04 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r13_copy799 相对 upstream_qoy 中位倍率 0.331×（95% CI 0.315–0.399；0/7 轮中插件更快，整体更慢）；插件 median 251.10 MB/s，upstream median 754.84 MB/s。
- YUVA420P encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.340×（95% CI 0.292–0.405；0/7 轮中插件更快，整体更慢）；插件 median 256.29 MB/s，upstream median 754.84 MB/s。
- YUVA420P decode：r01_proto 相对 upstream_qoy 中位倍率 0.277×（95% CI 0.261–0.295；0/7 轮中插件更快，整体更慢）；插件 median 247.22 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r05_alpha 相对 upstream_qoy 中位倍率 3.888×（95% CI 3.643–4.068；7/7 轮中插件更快，整体更快）；插件 median 3374.59 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r06_integrate_alpha 相对 upstream_qoy 中位倍率 3.939×（95% CI 3.543–4.084；7/7 轮中插件更快，整体更快）；插件 median 3206.29 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.473×（95% CI 0.444–0.541；0/7 轮中插件更快，整体更慢）；插件 median 399.27 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.535×（95% CI 0.523–0.593；0/7 轮中插件更快，整体更慢）；插件 median 482.79 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r11_c99ref11 相对 upstream_qoy 中位倍率 0.646×（95% CI 0.585–0.667；0/7 轮中插件更快，整体更慢）；插件 median 543.94 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.684×（95% CI 0.678–0.714；0/7 轮中插件更快，整体更慢）；插件 median 589.58 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r13_copy799 相对 upstream_qoy 中位倍率 0.633×（95% CI 0.566–0.659；0/7 轮中插件更快，整体更慢）；插件 median 530.60 MB/s，upstream median 868.03 MB/s。
- YUVA420P decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.877×（95% CI 0.872–0.924；0/7 轮中插件更快，整体更慢）；插件 median 768.78 MB/s，upstream median 868.03 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

# master-all 备注：口径、标签对照与限制

## 1. 本次 run 口径

- **同一次 run**：18 个 label（16 个主实现/变体 + 2 个 upstream）在单次 `run_bench.sh` 调用、单个 `qnb_driver` 进程中完成；模板输出 `driver.log` 记录 `measurement done: rows=728 jobs=104 rounds=7 target_ms=120 warmup_ms=150 seed=20261229 cpu=6 hw_ok_samples=728`。
- **标准配置**：`ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229`；`run_bench.sh` 在仓库根对 `bin/qoi-next-research/build-bench-rounds/bench.lock` 持有 `flock -x` 排他锁，并用 `taskset -c 6` 固定 CPU6；driver 内部再次 `sched_setaffinity` 固定 CPU6。
- **时间与环境**：`run_before.txt` 2026-12-28T18:42:33Z（本地 2026-12-29 02:42:33 +08:00），`run_after.txt` 2026-12-28T18:45:09Z；run 前 loadavg `0.22 0.98 0.97`，run 后 `0.95 1.00 0.99`；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`（16 threads），内核 `6.18.58.1-microsoft-standard-WSL2 x86_64`；driver 由 g++ 16.2.1 构建。
- **固定数据集**：4 个 manifest 共 29 项、raw 合计 64,503,286 B（7/7/8/7）；由 `run_bench.sh` 在计时锁外调用 `check_manifest.py` 做路径/字节数/SHA-256 校验。
- **硬件计数**：`hw_requested=1`、`hw_available=1`；每个 sample 都记录 `hw_ok=1`；`PERF_TYPE_HARDWARE` 的 instructions/cycles，`exclude_kernel=1`、`exclude_hv=1`。
- **编译口径**：gcc/g++ `-O2`，每轮分别使用其实现要求的 C99/C++14/C++17/C++20；主实现插件均未使用 `-march=native`，未添加额外 ISA 编译开关。C++14 轮次以 x86-64 基线 SSE2 编译（`__SSE2__` 默认存在），但这不等于启用了各轮可选的 SIMD 解码 unpack 路径；见标签表中的 SIMD 说明。
- **API 与计时边界**：插件 public 整图 ABI；encode/decode 的整图输出分配、以及调用方在计时窗口内 `qnb_free` 的释放都计入 elapsed；计时窗口内无 I/O、无校验、无日志。`upstream_qoy` 按模板要求采用布局端到端口径，在计时调用内包含 planar↔QOY 原生 2×2 块布局转换及临时缓冲的 malloc/free。
- **布局按 mask 实测**：driver 对每个插件只验证/计时其 `qnb_mask()` 真实支持的布局；`upstream_qoi` 只测 RGB24/RGBA32，`upstream_qoy` 只测 I420/YUVA420P。
- **统计口径**：`median_mbps` 为 7 个 round 样本的中位数；相对 upstream 的 `ratio_median` 是同一 run 内逐 round 配对的 `plugin mbps / upstream mbps` 中位数；95% CI 为对配对比值做 2000 次有放回重采样（seed 20261229）的 percentile 区间；`faster_rounds` 为比值 >1.0 的 round 数。`bpp = stream_bytes * 8 / 该布局总像素数`；`instr/B`、`cycles/B` 只取 `hw_ok=1` 的样本逐 sample 归一化后取中位数。

## 2. 每个 label 的轮次、源文件、配置与支持布局

| label | 轮次/角色 | 源实现 | 关键配置 | SIMD/编译说明 | ABI 布局（mask）与限制 |
|---|---|---|---|---|---|
| r01_proto | R1 主实现 | `research/qoi-next/prototype/qoi_next_proto.h` + `qoi_next_proto.c` | `qn_options_default()`：dict=direct(1), diff2=1，其余选项 0；whole-image `qn_encode`/`qn_decode`；colorspace 未单独配置（默认） | C99 `-O2`，标量 `-std=c99`，无 SIMD 开关 | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65535；I420/YUVA420P 要求宽高均为偶数（固定数据集均满足） |
| r02_tiers_full | R2 主实现 | `tiers-fast/qn_tier_encode.hpp` + `qn_tier_decode.hpp` | dict=DIRECT(1), unpack=SCALAR, policy=TIERS_FULL（主）；stream flags 含 0x400|dict|DIFF2 | C++14 `-O2`，x86-64 SSE2 基线；decode 主 label 走 `UNPACK_SCALAR`（头文件中的 SIMD/SWAR unpack 未在主 label 启用） | RGB24/I420（0x55）；无 RGBA32/YUVA420P（alpha=0）；任意 W/H（尾块/通用路径）；NV12 不是 ABI 布局 |
| r03_lean_tiers | R3 主实现 | `lean-tiers/qn_lean_encode.hpp` + `qn_lean_decode.hpp` | policy=POLICY_2_4_5（tier mask 0x0D）；decode unpack=SCALAR；header flags 0x400 族 + mask<<12 | C++14 `-O2`，x86-64 SSE2 基线；主 label decode 为 SCALAR（`r03_lean_simd` 补充变体不在本次 master run） | RGB24/I420（0x55）；无 alpha；任意 W/H；NV12 不是 ABI 布局 |
| r04_lean_hot | R4 主实现 | `lean-hot/qn_lean_encode.hpp` + `qn_lean_decode.hpp` | policy=POLICY_2_4_5（mask 0x0D）；decode unpack=SCALAR | C++14 `-O2`，x86-64 SSE2 基线；主 label decode 为 SCALAR；第 4 轮 hot-loop 改动针对可选 SIMD 解码路径，`r04_leanhot_simd` 补充变体不在本次 master run，故主 label 的 R4/R3 对比不代表 SIMD 热循环收益 | RGB24/I420（0x55）；无 alpha；任意 W/H |
| r05_alpha | R5 主实现 | `alpha/qn_alpha_encode.hpp` + `qn_alpha_decode.hpp` | policy=POLICY_2_4_5(2, mask 0x0D)；unpack=SCALAR；whole-image | C++14 `-O2`，x86-64 SSE2 基线，无额外 ISA 开关；decode 主 label SCALAR | RGB24/RGBA32/I420/YUVA420P（0xFF）；任意 W/H；NV12/NV12A 未暴露 |
| r06_integrate_alpha | R6 主实现 | `integrate-alpha/qn_int_encode.hpp` + `qn_int_decode.hpp`（canonical header 来自 `integrate-core/qn_canonical.hpp`） | tier_mask=0x0D；canonical flags 0x8000000D；unpack=SCALAR；whole-image | C++14 `-O2`，x86-64 SSE2 基线，无额外 ISA 开关；decode 主 label SCALAR | RGB24/RGBA32/I420/YUVA420P（0xFF）；任意 W/H；源码六布局，ABI 只取四布局（NV12/NV12A 不计） |
| r07_w8 | R7 主实现（W8 变体） | `rate8/qn_rate8.hpp` | block8 profile `FLAG_BLOCK8=1`；RGB24 `green_transform=false`（W8）；I420 `green_transform=false`；32B header + payload/header CRC32；adapter 一次 malloc 最坏界并原样保留 | C++14 scalar，无 SIMD 开关；官方/构建均 `-O2 -std=c++14 -DNDEBUG` | RGB24/I420（0x55）；无 alpha；W/H<=1<<24 |
| r07_gw8 | R7 变体（GW8） | 同 `rate8/qn_rate8.hpp` | 同 W8，但 RGB24 `green_transform=true`（GW8）；I420 `green_transform=false`（对 I420 与 W8 等价）；其余同上 | C++14 scalar，无 SIMD 开关 | RGB24/I420（0x55）；无 alpha；W/H<=1<<24；GW8 仅影响 RGB24 |
| r08_rgb8 | R8 主实现（RGB 专用） | `rgb8/qn_rgb8.hpp` | GROUP8 profile flags=0x01；20B header + 12B tail + CRC32；encoder 为 begin/push_row/finish 流式接口，adapter 在整图计时调用内逐行 push；growable malloc/realloc sink | C++17 scalar，无 SIMD 开关 | RGB24（0x11）；W/H<=1<<24；无 RGBA/I420/YUVA |
| r08_yuv8 | R8 主实现（I420 专用） | `yuv8/src/yuv8_codec.hpp` | encodeI420/decodeI420；默认 `CodecLimits`（max_dimension=65536，max_raw_bytes=256MiB）；flags=0；20B header + 12B tail + CRC32；growable sink；CodecError 转非零返回 | C++20 scalar，无 SIMD 开关 | I420（0x44）；无 RGB/RGBA/YUVA；W/H<=65536 且 raw<=256MiB |
| r09_c99ref | R9 主实现 | `c99ref/qoi_next.h`（`QOI_NEXT_IMPLEMENTATION`） | legacy QNRG/QNA9/QNY9；C99；colorspace=0；flags：RGB/RGBA=0，I420=`YUV9_DEFAULT(7)`，YUVA420P=0；decode `out_format=KEEP`；whole-image malloc API | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；RGB/RGBA<=1<<24；I420/YUVA<=65536 且 raw<=256MiB；legacy 容器，不是 QNC2 |
| r10_c99ref10 | R10 主实现 | `c99ref10/qoi_next.h` | QNC2；int-return whole-image malloc API；flags：RGB/RGBA/I420=0，YUVA420P=`ROW_RUN(1)`、layoutflags 0x0D；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r11_c99ref11 | R11 主实现 | `c99ref11/qoi_next.h` | QNC2；flags：RGB24=0x00、RGBA32=0x24、I420=0x01、YUVA420P=0x15；desc.flags：YUVA420P=ROW_RUN(1)，其余 0；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r12_c99ref12 | R12 主实现 | `c99ref12/qoi_next.h` | QNC2；flags 同 R11（0x00/0x24/0x01/0x15）；desc.flags：仅 YUVA420P=ROW_RUN(1)；colorspace=0；decode KEEP；whole-image malloc | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536；源码注释为 798 counted/800 预算 |
| r13_copy799 | R13 主实现 | `copy799/qoi_next.h` | QNC2；flags 同 R12；仅 RGBA32 增加短 RUN→COPY_UP 编码策略（解码器不变）；其余布局编码输出与 c99ref12 相同；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r14_c99ref14 | R14 主实现 | `c99ref14/qoi_next.h` | QNC2；四布局 flags 同 R12/R13；包含 copy799 E；源码支持八格式（+I422/YUVA422P/I444/YUVA444P），但 ABI/固定数据集只测四布局 | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536；新四布局不在本 master 对照内 |
| upstream_qoi | upstream 基线 | `third_party/qoi.h` | public `qoi_encode`/`qoi_decode`；channels 3/4；sRGB（colorspace=0）；每次调用 malloc | C 参考实现 | RGB24/RGBA32（0x33） |
| upstream_qoy | upstream 基线 | `third_party/qoy.h` | public `qoy_encode`/`qoy_decode`；`QOY_FORMAT_YCBCR420A`；I420=3 通道、YUVA420P=4 通道；sRGB；planar↔原生 2×2 块转换及临时 malloc/free 在计时调用内（布局端到端） | C 参考实现 | I420/YUVA420P（0xCC）；不测 prepare/core 模式 |

说明：上表中的 mask 为本次 `env.txt` 记录的 `qnb_mask()`（bit0..3 编码、bit4..7 解码，四布局均对称）。除表中说明外，R1–R8 的 `qnb_info` 与对应 adapter 的配置一致；R9–R14 的 `qnb_info` 与 C99 header 的 flags 约定一致。

## 3. 格式语义差异：只能做同布局实现成本对照

- **各轮码流不是同一种格式**。R1 是 prototype 自有格式；R2–R4 是 tiers/lean 族实验格式（R2 flags 0x400|dict|DIFF2；R3/R4 0x400 族 + mask<<12）；R5 alpha 与 R6 integrate-alpha 使用各自的 policy/tier mask（R6 是 canonical QNXC 头 0x80000000|mask）；R7 rate8 是 block8 + 32B 头/CRC；R8 rgb8 与 yuv8 是两套独立流（20B 头 + 12B 尾 + CRC）；R9 是 legacy QNRG/QNA9/QNY9；R10+ 是 QNC2，其中 R10 的 RGBA/I420/YUVA layout flags 与 R11 起的 0x24/0x01/0x15 不同（R10 YUVA 用 ROW_RUN 得 0x0D；R11 起 YUVA 0x15 由 ROW_RUN 得到）。这些码流不能互相解码，也不能当作同一格式的不同实现版本。
- **跨轮变化混合了格式/语法变化与实现成本变化**。例如 R9→R10 同时发生 legacy→QNC2 容器切换与 flags 语义变化（R9 I420 flags=7、YUVA flags=0；R10+ I420 flags=0x01、YUVA ROW_RUN/0x15）；R10→R11 的 RGBA flags 从 0x04 变为 0x24、YUVA 从 0x0D 变为 0x15。`master-all-deltas.md` 中的比值只回答“同布局同操作下，本次实现 A 相对实现 B 的吞吐成本”，不是压缩率等价条件下的纯算法收益。
- **早期轮次受约束不同，不能与后期格式的压缩率混为一谈**。R1–R8 的语法/容器/档位策略（R2 TIERS_FULL，R3–R6 policy 2_4_5 / tier mask 0x0D，R7 W8/GW8，R8 的 RGB8/YUV8 分离）与 R9–R14 的 C99/QNC2 规则不同；各轮的 `bpp` 只描述该轮自己码流的字节/像素，不能直接当成同等语法能力下的压缩效率排序。
- **轨迹跨实现谱系**。R1–R6 主要是 C++ 旧轮实现；R7 是 rate8；R8 是 rgb8/yuv8 两套布局专用实现；R9 才引入四布局 C99 c99ref（legacy 容器），之后 R10–R14 是 QNC2 的正式 C99 谱系。R08→R09、R09→R10 的相邻跨度不是同一实现的局部微优化，回退分析时必须结合容器/语法/实现谱系一起看。
- **R2–R4 与 R5–R7 的布局覆盖本身有缺口**：R2–R4 只有 RGB24/I420，无 RGBA32/YUVA420P；R7 也只有 RGB24/I420；R8 拆成 rgb8（RGB24）与 yuv8（I420）；因此主轨迹只在“两插件都支持”的布局单元格上配对（见 `pairwise_rounds.csv` 的布局交集），不能把缺失布局视为性能 0 或插值。
- **SIMD 变体未混入主 label**：R3/R4 主 label 的 decode 为 SCALAR，`*_simd` 补充变体未纳入 master run；R4 的 hot-loop 改动在可选的 SIMD 解码路径，主 label 不适合单独度量那部分收益。R5/R6 主 label decode 同样为 SCALAR。C99 主实现为标量 C99，R7/R8 为标量 C++。
- **布局/操作不可横向混比**：MB/s 的分母是各布局 raw 字节（RGB24=3B/px、RGBA32=4B/px、I420≈1.5B/px、YUVA420P≈2.5B/px），且各布局数据集项数/分辨率不同；只能比较同布局同 op 的比值。`bpp` 是全布局 item 汇总，受多个 item 尺寸构成影响；上表的限制/布局支持必须先读。
- **统计解释**：7 个 round 的配对 bootstrap CI 只反映本次 run 内的 round 抽样波动（且固定 seed、2000 次重采样、percentile），不能覆盖跨 run 频率/负载/温度变化，也不代表对代码改动的因果推断；`cycles/B` 未按 `time_enabled`/`time_running` 缩放，只作近似参考。

## 4. 实测覆盖与核对

- 本次 run：`verify.csv` 380 行全部 `status=ok` 且 `encode_ok=decode_ok=roundtrip_ok=1`；`stream_sizes.csv` 380 行；`raw_samples.csv` 728 行（104 jobs × 7 rounds）；`env.txt` 记录 `plugin_count=18`、`dataset.items=29`、`dataset.raw_bytes=64503286`、`rounds=7`、`target_ms=120`、`warmup_ms=150`、`seed=20261229`、`hw_available=1`。
- 布局项数：RGB24=7、RGBA32=7、I420=8、YUVA420P=7，合计 29；52 个 plugin×layout 组合（9 个四布局 label = 36；5 个 RGB/I420 label = 10；r08_rgb8/r08_yuv8 = 2；upstream 4；合计 52），每个组合每轮 2 个 op（encode/decode）共 104 jobs。
- 每个 sample 的 `seed=20261229`、`target_ms=120`、`cpu=6`、`hw_ok=1`；每个 `(plugin, layout, op)` 覆盖 round 0..6 共 7 个样本。
- 单 run 证据：`results/master-all/driver.log` 只有一条最终 `measurement done` 汇总行；`run_before.txt`/`run_after.txt` 记录同一 out_dir；全部 `verify.csv`/`stream_sizes.csv`/`raw_samples.csv` 由同一次 driver 输出。
- 本 master 汇总未修改 template、manifests、任何已有源码或其他组结果；未执行 git add/commit。

## 5. 文件

- 结果：`research/qoi-next/bench-rounds/results/master-all/{verify.csv,stream_sizes.csv,raw_samples.csv,env.txt,driver.log,run_before.txt,run_after.txt,summary.json,summary.csv,pairwise_rounds.csv,round_primary_table.csv}`
- 报告：`reports/master-all.md`（analyze.py 生成，含相对 upstream 与完整统计）、`reports/master-all-deltas.md`（同 run 配对跨轮对照）、`reports/master-all-notes.md`（本备注）
- 脚本：`research/qoi-next/bench-rounds/adapters/master/pairwise_rounds.py`、`adapters/master/round_primary_table.py`（运行证据与启动脚本在 ignored `bin/qoi-next-research/build-bench-rounds/groups/master/`）
