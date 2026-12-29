# qoi-next 第 9–14 轮不必要性能回退消融实测报告（CRC 查表与 gap8）

- 生成时间（UTC）：2026-12-28T19:04:01Z
- 结果目录：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/bench-rounds/results/ablation`
- 轮次：ablation

## 结论摘要

- **RGB24**：r09_c99ref encode 0.257×（95% CI 0.244–0.268，0/7 轮更快）；r10_c99ref10 encode 0.219×（95% CI 0.197–0.221，0/7 轮更快）；r10_crc_table encode 0.259×（95% CI 0.240–0.269，0/7 轮更快）；r12_c99ref12 encode 0.202×（95% CI 0.199–0.207，0/7 轮更快）；r12_nogap encode 0.200×（95% CI 0.199–0.210，0/7 轮更快）；r14_c99ref14 encode 0.209×（95% CI 0.195–0.214，0/7 轮更快）；r14_crc_table encode 0.244×（95% CI 0.230–0.253，0/7 轮更快）；r09_c99ref decode 0.232×（95% CI 0.216–0.239，0/7 轮更快）；r10_c99ref10 decode 0.202×（95% CI 0.194–0.206，0/7 轮更快）；r10_crc_table decode 0.264×（95% CI 0.247–0.274，0/7 轮更快）；r12_c99ref12 decode 0.213×（95% CI 0.192–0.216，0/7 轮更快）；r12_nogap decode 0.212×（95% CI 0.206–0.215，0/7 轮更快）；r14_c99ref14 decode 0.234×（95% CI 0.228–0.235，0/7 轮更快）；r14_crc_table decode 0.297×（95% CI 0.286–0.302，0/7 轮更快）。
- **RGBA32**：r09_c99ref encode 0.247×（95% CI 0.242–0.252，0/7 轮更快）；r10_c99ref10 encode 0.266×（95% CI 0.256–0.276，0/7 轮更快）；r10_crc_table encode 0.288×（95% CI 0.274–0.294，0/7 轮更快）；r12_c99ref12 encode 0.273×（95% CI 0.261–0.288，0/7 轮更快）；r12_nogap encode 0.270×（95% CI 0.267–0.281，0/7 轮更快）；r14_c99ref14 encode 0.265×（95% CI 0.259–0.274，0/7 轮更快）；r14_crc_table encode 0.293×（95% CI 0.281–0.304，0/7 轮更快）；r09_c99ref decode 0.295×（95% CI 0.272–0.326，0/7 轮更快）；r10_c99ref10 decode 0.254×（95% CI 0.253–0.275，0/7 轮更快）；r10_crc_table decode 0.307×（95% CI 0.289–0.349，0/7 轮更快）；r12_c99ref12 decode 0.282×（95% CI 0.273–0.316，0/7 轮更快）；r12_nogap decode 0.280×（95% CI 0.268–0.307，0/7 轮更快）；r14_c99ref14 decode 0.298×（95% CI 0.284–0.318，0/7 轮更快）；r14_crc_table decode 0.324×（95% CI 0.314–0.358，0/7 轮更快）。
- **I420**：r09_c99ref encode 0.141×（95% CI 0.140–0.143，0/7 轮更快）；r10_c99ref10 encode 0.137×（95% CI 0.132–0.139，0/7 轮更快）；r10_crc_table encode 0.147×（95% CI 0.142–0.156，0/7 轮更快）；r12_c99ref12 encode 0.131×（95% CI 0.129–0.139，0/7 轮更快）；r12_nogap encode 0.130×（95% CI 0.128–0.134，0/7 轮更快）；r14_c99ref14 encode 0.130×（95% CI 0.127–0.133，0/7 轮更快）；r14_crc_table encode 0.148×（95% CI 0.141–0.150，0/7 轮更快）；r09_c99ref decode 0.120×（95% CI 0.117–0.123，0/7 轮更快）；r10_c99ref10 decode 0.109×（95% CI 0.109–0.114，0/7 轮更快）；r10_crc_table decode 0.125×（95% CI 0.123–0.126，0/7 轮更快）；r12_c99ref12 decode 0.126×（95% CI 0.126–0.130，0/7 轮更快）；r12_nogap decode 0.126×（95% CI 0.125–0.127，0/7 轮更快）；r14_c99ref14 decode 0.170×（95% CI 0.167–0.173，0/7 轮更快）；r14_crc_table decode 0.201×（95% CI 0.195–0.203，0/7 轮更快）。
- **YUVA420P**：r09_c99ref encode 0.333×（95% CI 0.315–0.351，0/7 轮更快）；r10_c99ref10 encode 0.373×（95% CI 0.338–0.396，0/7 轮更快）；r10_crc_table encode 0.390×（95% CI 0.377–0.419，0/7 轮更快）；r12_c99ref12 encode 0.311×（95% CI 0.289–0.313，0/7 轮更快）；r12_nogap encode 0.383×（95% CI 0.363–0.387，0/7 轮更快）；r14_c99ref14 encode 0.300×（95% CI 0.287–0.340，0/7 轮更快）；r14_crc_table encode 0.323×（95% CI 0.313–0.361，0/7 轮更快）；r09_c99ref decode 0.512×（95% CI 0.495–0.522，0/7 轮更快）；r10_c99ref10 decode 0.566×（95% CI 0.551–0.579，0/7 轮更快）；r10_crc_table decode 0.631×（95% CI 0.621–0.661，0/7 轮更快）；r12_c99ref12 decode 0.668×（95% CI 0.637–0.675，0/7 轮更快）；r12_nogap decode 0.629×（95% CI 0.604–0.650，0/7 轮更快）；r14_c99ref14 decode 0.902×（95% CI 0.876–0.959，0/7 轮更快）；r14_crc_table decode 1.092×（95% CI 1.011–1.109，6/7 轮更快）。

## 环境与口径

- 数据集：固定 29 项（RGB24 7、RGBA32 7、I420 8、YUVA420P 7，4 个 manifest）；本结果覆盖 29 项，raw 共 64503286 字节。覆盖全部 4 种布局。
- 编译：gcc/g++ `-O2`（C99/C++14）；无 `-march=native`、无 SIMD 编译开关。
- 接口：插件 public 整图 API；encode/decode 在计时调用内自行分配输出，调用方以 `qnb_free` 释放；不测预分配模式。
- 计时：单线程；pin CPU 6；同一进程内随机交错所有插件×布局×操作，每轮 Fisher–Yates 重排（seed=20261229），按 round 配对；`CLOCK_MONOTONIC_RAW`；每个 job 先 warmup（150 ms），每个 sample 至少完成 1 个完整 pass 直到 elapsed ≥ 120 ms（rounds=7）。
- 吞吐：`MB/s = raw_bytes_per_pass × passes / elapsed`（10^6 字节/秒，按各布局全部 item 的 raw 字节计）；本报告的 median/p10/p90/CV% 均按 sample 的 MB/s 计算，CV% = 样本标准差/均值×100。
- 硬件计数：`perf_event_open`（PERF_TYPE_HARDWARE，instructions/cycles，exclude_kernel=1，exclude_hv=1）；hw_requested=1，hw_available=1；仅 `hw_ok=1` 的 sample 计入 instr/B、cycles/B（分母为 raw_bytes × passes）。计数包含计时循环内输出 free 与计时调用，不含内核/虚拟化。
- 串行：`run_bench.sh` 用 `flock` 独占 `bin/qoi-next-research/build-bench-rounds/bench.lock` 后运行 driver，计时任务固定 CPU6。
- 环境：hostname=Desktop-ZgblKylin；kernel=6.18.58.1-microsoft-standard-WSL2；CPU=Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz；nproc=16；driver compiler=16.2.1 20260810；driver build=Dec 29 2026 02:27:56；driver time=2026-12-28T18:59:12Z。
- 运行前快照：time_utc=2026-12-28T18:59:04Z，loadavg=0.41 0.23 0.47 1/714 400869（见对应快照文件）。
- 运行后快照：time_utc=2026-12-28T19:00:41Z，loadavg=0.89 0.45 0.53 1/711 401064（见对应快照文件）。

| 插件 label | 插件名 | mask | 说明 |
|---|---|---|---|
| upstream_qoi | upstream_qoi | 0x33 | third_party/qoi.h public qoi_encode/qoi_decode; RGB24/RGBA32; sRGB (colorspace=0); per-call malloc |
| upstream_qoy | upstream_qoy | 0xCC | third_party/qoy.h YCbCrA (QOY_FORMAT_YCBCR420A); I420=3/YUVA420P=4; planar<->native conversion inside timed call (layout e2e); sRGB; per-call malloc |
| r09_c99ref | c99ref | 0xFF | research/qoi-next/c99ref/qoi_next.h (round 9, legacy QNRG/QNA9/QNY9); RGB/RGBA flags=0; I420 flags=QOI_NEXT_YUV9_DEFAULT(7); YUVA420P flags=0; colorspace=0; decode out_format=QOI_NEXT_KEEP; malloc whole-image API; C99 scalar |
| r10_c99ref10 | c99ref10 | 0xFF | research/qoi-next/c99ref10/qoi_next.h (round 10, QNC2); RGB/RGBA/I420 flags=0; YUVA420P flags=QOI_NEXT_ROW_RUN(1)->layoutflags 0x0D; colorspace=0; decode out_format=QOI_NEXT_KEEP; int-return malloc whole-image API; C99 scalar |
| r10_crc_table | c99ref10_crctable | 0xFF | ablation r10_crc_table: c99ref10 header with c99ref 256-entry table CRC-32; RGB/RGBA/I420 flags=0; YUVA420P flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode out_format=QOI_NEXT_KEEP; int-return malloc whole-image API; C99 scalar |
| r12_c99ref12 | c99ref12 | 0xFF | research/qoi-next/c99ref12/qoi_next.h; QNC2; RGB24/RGBA32/I420 desc.flags=0; YUVA420P desc.flags=QOI_NEXT_ROW_RUN(1); colorspace=0; decode QOI_NEXT_KEEP; whole-image malloc API; scalar C99 |
| r12_nogap | c99ref12_nogap | 0xFF | ablation r12_nogap: c99ref12/qoi_next.h with qn_yuv_put calling qn_row_put(..., 0) (gap8 encoding candidate disabled; decoder still accepts gap8); QNC2; RGB24/RGBA32/I420 flags=0; YUVA420P flags=ROW_RUN(1) layoutflags 0x15; colorspace=0; decode KEEP; whole-image malloc API; scalar C99 |
| r14_c99ref14 | c99ref14 | 0xFF | r14_c99ref14: c99ref14/qoi_next.h (C99 scalar, gcc -O2 -std=c99, no ISA flags); ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |
| r14_crc_table | c99ref14_crctable | 0xFF | ablation r14_crc_table: c99ref14/qoi_next.h with c99ref 256-entry table CRC-32; C99 scalar, gcc -O2 -std=c99, no ISA flags; ABI layouts RGB24/RGBA32/I420/YUVA420P; colorspace=0; desc.flags=0 except YUVA420P=QOI_NEXT_ROW_RUN(1); decode out_format=QOI_NEXT_KEEP; whole-image malloc API |

## 验证结果

- `verify.csv`：232 行，全部通过（encode_ok=1、decode_ok=1、roundtrip_ok=1、status=ok）；每项均执行 encode → decode → 与 raw 字节 memcmp 回环。
- `stream_sizes.csv`：232 行，逐 plugin×item 记录 raw/stream 字节与 bpp。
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
| upstream_qoi | 487.36 | 基线 | — | — | 16.76 | 8.47 | 6.140 | 4.18 |
| r09_c99ref | 126.97 | 0.257× | [0.244, 0.268] | 0/7 | 78.92 | 32.77 | 5.373 | 7.45 |
| r10_c99ref10 | 103.17 | 0.219× | [0.197, 0.221] | 0/7 | 94.44 | 40.42 | 5.373 | 3.82 |
| r10_crc_table | 126.54 | 0.259× | [0.240, 0.269] | 0/7 | 81.49 | 33.24 | 5.373 | 5.57 |
| r12_c99ref12 | 99.14 | 0.202× | [0.199, 0.207] | 0/7 | 88.16 | 41.32 | 5.373 | 2.79 |
| r12_nogap | 99.16 | 0.200× | [0.199, 0.210] | 0/7 | 88.16 | 42.03 | 5.373 | 1.93 |
| r14_c99ref14 | 98.89 | 0.209× | [0.195, 0.214] | 0/7 | 88.31 | 41.76 | 5.373 | 3.39 |
| r14_crc_table | 115.38 | 0.244× | [0.230, 0.253] | 0/7 | 74.21 | 35.24 | 5.373 | 4.36 |

### RGB24 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 683.75 | 基线 | — | — | 10.70 | 6.08 | 6.140 | 1.83 |
| r09_c99ref | 156.56 | 0.232× | [0.216, 0.239] | 0/7 | 79.14 | 26.23 | 5.373 | 6.02 |
| r10_c99ref10 | 135.51 | 0.202× | [0.194, 0.206] | 0/7 | 84.54 | 30.72 | 5.373 | 4.84 |
| r10_crc_table | 177.10 | 0.264× | [0.247, 0.274] | 0/7 | 70.44 | 23.43 | 5.373 | 7.43 |
| r12_c99ref12 | 139.63 | 0.213× | [0.192, 0.216] | 0/7 | 84.11 | 29.81 | 5.373 | 7.68 |
| r12_nogap | 140.87 | 0.212× | [0.206, 0.215] | 0/7 | 84.11 | 29.03 | 5.373 | 2.89 |
| r14_c99ref14 | 159.00 | 0.234× | [0.228, 0.235] | 0/7 | 66.93 | 26.38 | 5.373 | 2.66 |
| r14_crc_table | 203.03 | 0.297× | [0.286, 0.302] | 0/7 | 52.82 | 20.61 | 5.373 | 5.32 |

### RGBA32 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 1168.06 | 基线 | — | — | 8.19 | 3.51 | 1.596 | 5.39 |
| r09_c99ref | 285.57 | 0.247× | [0.242, 0.252] | 0/7 | 38.71 | 14.37 | 1.280 | 1.43 |
| r10_c99ref10 | 307.99 | 0.266× | [0.256, 0.276] | 0/7 | 24.49 | 13.40 | 1.246 | 3.39 |
| r10_crc_table | 335.64 | 0.288× | [0.274, 0.294] | 0/7 | 22.06 | 12.30 | 1.246 | 2.96 |
| r12_c99ref12 | 316.65 | 0.273× | [0.261, 0.288] | 0/7 | 23.19 | 13.12 | 1.019 | 1.45 |
| r12_nogap | 314.34 | 0.270× | [0.267, 0.281] | 0/7 | 23.19 | 13.01 | 1.019 | 2.92 |
| r14_c99ref14 | 311.89 | 0.265× | [0.259, 0.274] | 0/7 | 24.44 | 13.37 | 1.007 | 1.99 |
| r14_crc_table | 340.00 | 0.293× | [0.281, 0.304] | 0/7 | 22.46 | 12.27 | 1.007 | 2.30 |

### RGBA32 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoi | 2081.74 | 基线 | — | — | 4.33 | 2.00 | 1.596 | 9.88 |
| r09_c99ref | 613.69 | 0.295× | [0.272, 0.326] | 0/7 | 17.46 | 6.87 | 1.280 | 3.62 |
| r10_c99ref10 | 535.08 | 0.254× | [0.253, 0.275] | 0/7 | 19.89 | 7.88 | 1.246 | 6.16 |
| r10_crc_table | 638.29 | 0.307× | [0.289, 0.349] | 0/7 | 17.43 | 6.41 | 1.246 | 3.55 |
| r12_c99ref12 | 586.35 | 0.282× | [0.273, 0.316] | 0/7 | 19.17 | 7.04 | 1.019 | 5.12 |
| r12_nogap | 579.71 | 0.280× | [0.268, 0.307] | 0/7 | 19.17 | 7.09 | 1.019 | 2.65 |
| r14_c99ref14 | 619.92 | 0.298× | [0.284, 0.318] | 0/7 | 17.28 | 6.76 | 1.007 | 4.10 |
| r14_crc_table | 681.43 | 0.324× | [0.314, 0.358] | 0/7 | 15.30 | 5.90 | 1.007 | 5.83 |

### I420 — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 467.81 | 基线 | — | — | 19.72 | 8.98 | 3.299 | 2.76 |
| r09_c99ref | 66.67 | 0.141× | [0.140, 0.143] | 0/7 | 143.57 | 63.07 | 2.683 | 3.36 |
| r10_c99ref10 | 62.55 | 0.137× | [0.132, 0.139] | 0/7 | 160.39 | 65.61 | 2.683 | 2.65 |
| r10_crc_table | 69.36 | 0.147× | [0.142, 0.156] | 0/7 | 146.24 | 60.73 | 2.683 | 3.23 |
| r12_c99ref12 | 61.46 | 0.131× | [0.129, 0.139] | 0/7 | 154.19 | 68.10 | 2.683 | 5.11 |
| r12_nogap | 60.55 | 0.130× | [0.128, 0.134] | 0/7 | 154.67 | 67.53 | 2.683 | 2.46 |
| r14_c99ref14 | 60.18 | 0.130× | [0.127, 0.133] | 0/7 | 154.46 | 69.35 | 2.683 | 1.49 |
| r14_crc_table | 67.40 | 0.148× | [0.141, 0.150] | 0/7 | 140.51 | 61.96 | 2.683 | 3.47 |

### I420 — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 583.78 | 基线 | — | — | 15.75 | 7.11 | 3.299 | 1.56 |
| r09_c99ref | 70.23 | 0.120× | [0.117, 0.123] | 0/7 | 129.70 | 59.59 | 2.683 | 3.83 |
| r10_c99ref10 | 64.01 | 0.109× | [0.109, 0.114] | 0/7 | 124.30 | 63.69 | 2.683 | 2.72 |
| r10_crc_table | 72.88 | 0.125× | [0.123, 0.126] | 0/7 | 110.22 | 57.12 | 2.683 | 1.47 |
| r12_c99ref12 | 73.53 | 0.126× | [0.126, 0.130] | 0/7 | 124.61 | 56.71 | 2.683 | 3.09 |
| r12_nogap | 73.31 | 0.126× | [0.125, 0.127] | 0/7 | 124.61 | 56.36 | 2.683 | 0.95 |
| r14_c99ref14 | 99.19 | 0.170× | [0.167, 0.173] | 0/7 | 67.06 | 41.84 | 2.683 | 1.46 |
| r14_crc_table | 117.24 | 0.201× | [0.195, 0.203] | 0/7 | 52.98 | 35.70 | 2.683 | 2.85 |

### YUVA420P — encode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 922.14 | 基线 | — | — | 12.26 | 4.51 | 0.695 | 6.38 |
| r09_c99ref | 296.89 | 0.333× | [0.315, 0.351] | 0/7 | 34.21 | 14.14 | 0.806 | 3.25 |
| r10_c99ref10 | 332.85 | 0.373× | [0.338, 0.396] | 0/7 | 34.90 | 12.45 | 0.643 | 6.04 |
| r10_crc_table | 349.95 | 0.390× | [0.377, 0.419] | 0/7 | 32.94 | 11.83 | 0.643 | 3.85 |
| r12_c99ref12 | 273.41 | 0.311× | [0.289, 0.313] | 0/7 | 37.13 | 15.16 | 0.613 | 4.77 |
| r12_nogap | 341.94 | 0.383× | [0.363, 0.387] | 0/7 | 34.29 | 12.14 | 0.643 | 4.42 |
| r14_c99ref14 | 274.06 | 0.300× | [0.287, 0.340] | 0/7 | 37.25 | 15.16 | 0.613 | 6.74 |
| r14_crc_table | 298.24 | 0.323× | [0.313, 0.361] | 0/7 | 35.39 | 13.86 | 0.613 | 3.16 |

### YUVA420P — decode

| 插件 | median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| upstream_qoy | 923.49 | 基线 | — | — | 8.12 | 4.52 | 0.695 | 5.04 |
| r09_c99ref | 471.91 | 0.512× | [0.495, 0.522] | 0/7 | 21.53 | 8.94 | 0.806 | 3.46 |
| r10_c99ref10 | 524.70 | 0.566× | [0.551, 0.579] | 0/7 | 17.88 | 7.80 | 0.643 | 3.16 |
| r10_crc_table | 576.29 | 0.631× | [0.621, 0.661] | 0/7 | 15.86 | 7.27 | 0.643 | 4.96 |
| r12_c99ref12 | 615.84 | 0.668× | [0.637, 0.675] | 0/7 | 15.79 | 6.66 | 0.613 | 6.46 |
| r12_nogap | 569.73 | 0.629× | [0.604, 0.650] | 0/7 | 17.93 | 7.31 | 0.643 | 2.95 |
| r14_c99ref14 | 832.95 | 0.902× | [0.876, 0.959] | 0/7 | 9.38 | 4.97 | 0.613 | 4.59 |
| r14_crc_table | 977.87 | 1.092× | [1.011, 1.109] | 6/7 | 7.45 | 4.21 | 0.613 | 5.05 |

### 码流大小（按布局汇总）

| 布局 | 插件 | 项数 | raw bytes | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 7 | 25176552 | 6440631 | 6.140 |
| RGB24 | r09_c99ref | 7 | 25176552 | 5636865 | 5.373 |
| RGB24 | r10_c99ref10 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r10_crc_table | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r12_c99ref12 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r12_nogap | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r14_c99ref14 | 7 | 25176552 | 5636732 | 5.373 |
| RGB24 | r14_crc_table | 7 | 25176552 | 5636732 | 5.373 |
| RGBA32 | upstream_qoi | 7 | 10335248 | 515474 | 1.596 |
| RGBA32 | r09_c99ref | 7 | 10335248 | 413307 | 1.280 |
| RGBA32 | r10_c99ref10 | 7 | 10335248 | 402285 | 1.246 |
| RGBA32 | r10_crc_table | 7 | 10335248 | 402285 | 1.246 |
| RGBA32 | r12_c99ref12 | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r12_nogap | 7 | 10335248 | 329255 | 1.019 |
| RGBA32 | r14_c99ref14 | 7 | 10335248 | 325177 | 1.007 |
| RGBA32 | r14_crc_table | 7 | 10335248 | 325177 | 1.007 |
| I420 | upstream_qoy | 8 | 17011956 | 4676288 | 3.299 |
| I420 | r09_c99ref | 8 | 17011956 | 3803319 | 2.683 |
| I420 | r10_c99ref10 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r10_crc_table | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r12_c99ref12 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r12_nogap | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r14_c99ref14 | 8 | 17011956 | 3803167 | 2.683 |
| I420 | r14_crc_table | 8 | 17011956 | 3803167 | 2.683 |
| YUVA420P | upstream_qoy | 7 | 11979530 | 416389 | 0.695 |
| YUVA420P | r09_c99ref | 7 | 11979530 | 483053 | 0.806 |
| YUVA420P | r10_c99ref10 | 7 | 11979530 | 385226 | 0.643 |
| YUVA420P | r10_crc_table | 7 | 11979530 | 385226 | 0.643 |
| YUVA420P | r12_c99ref12 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r12_nogap | 7 | 11979530 | 385226 | 0.643 |
| YUVA420P | r14_c99ref14 | 7 | 11979530 | 367118 | 0.613 |
| YUVA420P | r14_crc_table | 7 | 11979530 | 367118 | 0.613 |

## 与上游差距

- RGB24 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.257×（95% CI 0.244–0.268；0/7 轮中插件更快，整体更慢）；插件 median 126.97 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.219×（95% CI 0.197–0.221；0/7 轮中插件更快，整体更慢）；插件 median 103.17 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r10_crc_table 相对 upstream_qoi 中位倍率 0.259×（95% CI 0.240–0.269；0/7 轮中插件更快，整体更慢）；插件 median 126.54 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.202×（95% CI 0.199–0.207；0/7 轮中插件更快，整体更慢）；插件 median 99.14 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r12_nogap 相对 upstream_qoi 中位倍率 0.200×（95% CI 0.199–0.210；0/7 轮中插件更快，整体更慢）；插件 median 99.16 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.209×（95% CI 0.195–0.214；0/7 轮中插件更快，整体更慢）；插件 median 98.89 MB/s，upstream median 487.36 MB/s。
- RGB24 encode：r14_crc_table 相对 upstream_qoi 中位倍率 0.244×（95% CI 0.230–0.253；0/7 轮中插件更快，整体更慢）；插件 median 115.38 MB/s，upstream median 487.36 MB/s。
- RGB24 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.232×（95% CI 0.216–0.239；0/7 轮中插件更快，整体更慢）；插件 median 156.56 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.202×（95% CI 0.194–0.206；0/7 轮中插件更快，整体更慢）；插件 median 135.51 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r10_crc_table 相对 upstream_qoi 中位倍率 0.264×（95% CI 0.247–0.274；0/7 轮中插件更快，整体更慢）；插件 median 177.10 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.213×（95% CI 0.192–0.216；0/7 轮中插件更快，整体更慢）；插件 median 139.63 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r12_nogap 相对 upstream_qoi 中位倍率 0.212×（95% CI 0.206–0.215；0/7 轮中插件更快，整体更慢）；插件 median 140.87 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.234×（95% CI 0.228–0.235；0/7 轮中插件更快，整体更慢）；插件 median 159.00 MB/s，upstream median 683.75 MB/s。
- RGB24 decode：r14_crc_table 相对 upstream_qoi 中位倍率 0.297×（95% CI 0.286–0.302；0/7 轮中插件更快，整体更慢）；插件 median 203.03 MB/s，upstream median 683.75 MB/s。
- RGBA32 encode：r09_c99ref 相对 upstream_qoi 中位倍率 0.247×（95% CI 0.242–0.252；0/7 轮中插件更快，整体更慢）；插件 median 285.57 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.266×（95% CI 0.256–0.276；0/7 轮中插件更快，整体更慢）；插件 median 307.99 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r10_crc_table 相对 upstream_qoi 中位倍率 0.288×（95% CI 0.274–0.294；0/7 轮中插件更快，整体更慢）；插件 median 335.64 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.273×（95% CI 0.261–0.288；0/7 轮中插件更快，整体更慢）；插件 median 316.65 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r12_nogap 相对 upstream_qoi 中位倍率 0.270×（95% CI 0.267–0.281；0/7 轮中插件更快，整体更慢）；插件 median 314.34 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.265×（95% CI 0.259–0.274；0/7 轮中插件更快，整体更慢）；插件 median 311.89 MB/s，upstream median 1168.06 MB/s。
- RGBA32 encode：r14_crc_table 相对 upstream_qoi 中位倍率 0.293×（95% CI 0.281–0.304；0/7 轮中插件更快，整体更慢）；插件 median 340.00 MB/s，upstream median 1168.06 MB/s。
- RGBA32 decode：r09_c99ref 相对 upstream_qoi 中位倍率 0.295×（95% CI 0.272–0.326；0/7 轮中插件更快，整体更慢）；插件 median 613.69 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r10_c99ref10 相对 upstream_qoi 中位倍率 0.254×（95% CI 0.253–0.275；0/7 轮中插件更快，整体更慢）；插件 median 535.08 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r10_crc_table 相对 upstream_qoi 中位倍率 0.307×（95% CI 0.289–0.349；0/7 轮中插件更快，整体更慢）；插件 median 638.29 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r12_c99ref12 相对 upstream_qoi 中位倍率 0.282×（95% CI 0.273–0.316；0/7 轮中插件更快，整体更慢）；插件 median 586.35 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r12_nogap 相对 upstream_qoi 中位倍率 0.280×（95% CI 0.268–0.307；0/7 轮中插件更快，整体更慢）；插件 median 579.71 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r14_c99ref14 相对 upstream_qoi 中位倍率 0.298×（95% CI 0.284–0.318；0/7 轮中插件更快，整体更慢）；插件 median 619.92 MB/s，upstream median 2081.74 MB/s。
- RGBA32 decode：r14_crc_table 相对 upstream_qoi 中位倍率 0.324×（95% CI 0.314–0.358；0/7 轮中插件更快，整体更慢）；插件 median 681.43 MB/s，upstream median 2081.74 MB/s。
- I420 encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.141×（95% CI 0.140–0.143；0/7 轮中插件更快，整体更慢）；插件 median 66.67 MB/s，upstream median 467.81 MB/s。
- I420 encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.137×（95% CI 0.132–0.139；0/7 轮中插件更快，整体更慢）；插件 median 62.55 MB/s，upstream median 467.81 MB/s。
- I420 encode：r10_crc_table 相对 upstream_qoy 中位倍率 0.147×（95% CI 0.142–0.156；0/7 轮中插件更快，整体更慢）；插件 median 69.36 MB/s，upstream median 467.81 MB/s。
- I420 encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.131×（95% CI 0.129–0.139；0/7 轮中插件更快，整体更慢）；插件 median 61.46 MB/s，upstream median 467.81 MB/s。
- I420 encode：r12_nogap 相对 upstream_qoy 中位倍率 0.130×（95% CI 0.128–0.134；0/7 轮中插件更快，整体更慢）；插件 median 60.55 MB/s，upstream median 467.81 MB/s。
- I420 encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.130×（95% CI 0.127–0.133；0/7 轮中插件更快，整体更慢）；插件 median 60.18 MB/s，upstream median 467.81 MB/s。
- I420 encode：r14_crc_table 相对 upstream_qoy 中位倍率 0.148×（95% CI 0.141–0.150；0/7 轮中插件更快，整体更慢）；插件 median 67.40 MB/s，upstream median 467.81 MB/s。
- I420 decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.120×（95% CI 0.117–0.123；0/7 轮中插件更快，整体更慢）；插件 median 70.23 MB/s，upstream median 583.78 MB/s。
- I420 decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.109×（95% CI 0.109–0.114；0/7 轮中插件更快，整体更慢）；插件 median 64.01 MB/s，upstream median 583.78 MB/s。
- I420 decode：r10_crc_table 相对 upstream_qoy 中位倍率 0.125×（95% CI 0.123–0.126；0/7 轮中插件更快，整体更慢）；插件 median 72.88 MB/s，upstream median 583.78 MB/s。
- I420 decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.126×（95% CI 0.126–0.130；0/7 轮中插件更快，整体更慢）；插件 median 73.53 MB/s，upstream median 583.78 MB/s。
- I420 decode：r12_nogap 相对 upstream_qoy 中位倍率 0.126×（95% CI 0.125–0.127；0/7 轮中插件更快，整体更慢）；插件 median 73.31 MB/s，upstream median 583.78 MB/s。
- I420 decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.170×（95% CI 0.167–0.173；0/7 轮中插件更快，整体更慢）；插件 median 99.19 MB/s，upstream median 583.78 MB/s。
- I420 decode：r14_crc_table 相对 upstream_qoy 中位倍率 0.201×（95% CI 0.195–0.203；0/7 轮中插件更快，整体更慢）；插件 median 117.24 MB/s，upstream median 583.78 MB/s。
- YUVA420P encode：r09_c99ref 相对 upstream_qoy 中位倍率 0.333×（95% CI 0.315–0.351；0/7 轮中插件更快，整体更慢）；插件 median 296.89 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.373×（95% CI 0.338–0.396；0/7 轮中插件更快，整体更慢）；插件 median 332.85 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r10_crc_table 相对 upstream_qoy 中位倍率 0.390×（95% CI 0.377–0.419；0/7 轮中插件更快，整体更慢）；插件 median 349.95 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.311×（95% CI 0.289–0.313；0/7 轮中插件更快，整体更慢）；插件 median 273.41 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r12_nogap 相对 upstream_qoy 中位倍率 0.383×（95% CI 0.363–0.387；0/7 轮中插件更快，整体更慢）；插件 median 341.94 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.300×（95% CI 0.287–0.340；0/7 轮中插件更快，整体更慢）；插件 median 274.06 MB/s，upstream median 922.14 MB/s。
- YUVA420P encode：r14_crc_table 相对 upstream_qoy 中位倍率 0.323×（95% CI 0.313–0.361；0/7 轮中插件更快，整体更慢）；插件 median 298.24 MB/s，upstream median 922.14 MB/s。
- YUVA420P decode：r09_c99ref 相对 upstream_qoy 中位倍率 0.512×（95% CI 0.495–0.522；0/7 轮中插件更快，整体更慢）；插件 median 471.91 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r10_c99ref10 相对 upstream_qoy 中位倍率 0.566×（95% CI 0.551–0.579；0/7 轮中插件更快，整体更慢）；插件 median 524.70 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r10_crc_table 相对 upstream_qoy 中位倍率 0.631×（95% CI 0.621–0.661；0/7 轮中插件更快，整体更慢）；插件 median 576.29 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r12_c99ref12 相对 upstream_qoy 中位倍率 0.668×（95% CI 0.637–0.675；0/7 轮中插件更快，整体更慢）；插件 median 615.84 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r12_nogap 相对 upstream_qoy 中位倍率 0.629×（95% CI 0.604–0.650；0/7 轮中插件更快，整体更慢）；插件 median 569.73 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r14_c99ref14 相对 upstream_qoy 中位倍率 0.902×（95% CI 0.876–0.959；0/7 轮中插件更快，整体更慢）；插件 median 832.95 MB/s，upstream median 923.49 MB/s。
- YUVA420P decode：r14_crc_table 相对 upstream_qoy 中位倍率 1.092×（95% CI 1.011–1.109；6/7 轮中插件更快，整体更快）；插件 median 977.87 MB/s，upstream median 923.49 MB/s。

## 与上一轮对比

（未提供 `--prev-summary`；如需对比上一轮，传入上一轮结果目录的 `summary.json`。）

## 备注

# qoi-next 第 9–14 轮不必要性能回退消融实测备注

## 1. 范围与插件配置

正式结果目录 `research/qoi-next/bench-rounds/results/ablation/` 为一次同 run 实测：9 个 label 在同一 driver 进程内随机交错，按 round 配对。新增 3 个消融插件（只改 ignored 构建目录中的头文件副本），其余 6 个复用已有插件。

| label | 角色 | 实现源（头文件） | 适配器 | 配置 |
|---|---|---|---|---|
| r09_c99ref | R9 原版（复用） | `research/qoi-next/c99ref/qoi_next.h` | `adapters/round09/r09_c99ref.c` | RGB/RGBA/YUVA420P flags=0；I420 flags=QOI_NEXT_YUV9_DEFAULT(7)；decode KEEP；legacy QNRG/QNA9/QNY9 容器 |
| r10_c99ref10 | R10 原版（复用） | `research/qoi-next/c99ref10/qoi_next.h` | `adapters/round10/r10_c99ref10.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=QOI_NEXT_ROW_RUN(1)；decode KEEP；QNC2 |
| r10_crc_table | 消融：R10 + 查表 CRC | ignored `groups/ablation/include/r10_crc_table/qoi_next.h`（c99ref10 副本） | `adapters/ablation/r10_crc_table.c` | 与 r10_c99ref10 完全相同（flags/colorspace/KEEP） |
| r12_c99ref12 | R12 原版（复用） | `research/qoi-next/c99ref12/qoi_next.h` | `adapters/round12/plugin_c99ref12.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=ROW_RUN(1)（layoutflags 0x15）；decode KEEP |
| r12_nogap | 消融：R12 关闭 gap8 编码 | ignored `groups/ablation/include/r12_nogap/qoi_next.h`（c99ref12 副本） | `adapters/ablation/r12_nogap.c` | 同 r12_c99ref12；仅把 `qn_yuv_put` 中 `qn_row_put(..., rowrun)` 改为传 0（编码器不估长/不发射 gap8；行包络、0x15 flags 与解码端 gap8 解析保留） |
| r14_c99ref14 | R14 原版（复用） | `research/qoi-next/c99ref14/qoi_next.h` | `adapters/round14/r14_c99ref14.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=ROW_RUN(1)；decode KEEP |
| r14_crc_table | 消融：R14 + 查表 CRC | ignored `groups/ablation/include/r14_crc_table/qoi_next.h`（c99ref14 副本） | `adapters/ablation/r14_crc_table.c` | 与 r14_c99ref14 完全相同 |
| upstream_qoi | 固定上游（复用） | `third_party/qoi.h` | 模板插件 | RGB24/RGBA32 |
| upstream_qoy | 固定上游（复用） | `third_party/qoy.h` | 模板插件 | I420/YUVA420P，布局端到端 |

所有 qoi-next 插件均为 public 整图 API：encode/decode 在计时调用内 malloc 输出，调用方 `qnb_free`=free 释放；单线程、C99 标量；decode 均 `QOI_NEXT_KEEP` 并校验流头 w/h/format（r10 还校验 flags）。

## 2. 补丁内容与编译

- **r10_crc_table / r14_crc_table**：复制 c99ref10/c99ref14 的 `qoi_next.h` 到 ignored 目录，仅替换 `qn_crc32` 函数体：bitwise 逐位循环 → c99ref 的 256 项查表实现（首次调用懒初始化表，表生成多项式 0xEDB88320，输入输出取反方式不变）。CRC 调用位置不变：encode 仍在对 `w.p` 写入 4 字节尾前计算 `qn_crc32(w.p, w.n)`，decode 仍在对整条流除尾 4 字节计算并与尾比较。
- **r12_nogap**：复制 c99ref12 的 `qoi_next.h`，仅将 `qn_yuv_put` 内一行 `qn_row_put(w, cur, up, pw, rowrun)` 改为 `qn_row_put(w, cur, up, pw, 0)`。因此 `qn_block` 中 `gap8` 为 0：`qn_gap` 的估长（gl/gu）不执行、tag 15/15 内层候选不发射；但 `rowrun` 仍控制 ROWRUN 行包络与 `ROW_RUN` 入口（编码头仍写 0x15），解码端 `qn_row_get` 仍传 `rowrun`（可解析 gap8，也兼容无 gap8 的合法码流）。
- 被修改的只有 ignored 构建目录下的头文件副本；tracked 的 `research/qoi-next/c99ref*` 未改动。补丁脚本 `bin/qoi-next-research/build-bench-rounds/groups/ablation/scripts/patch_headers.py` 从 tracked 原头重新生成副本与 unified diff（`groups/ablation/diffs/*.diff`）；sha256 记录在 `groups/ablation/sha256.txt`。

补丁要点（完整 diff 见 ignored `groups/ablation/diffs/`）：

```diff
 static uint32_t qn_crc32(const uint8_t *p, size_t n) {
+    static uint32_t tab[256];
+    static int have;
+    if (!have) {
+        for (uint32_t i = 0; i < 256; i++) {
+            uint32_t c = i;
+            for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
+            tab[i] = c;
+        }
+        have = 1;
+    }
     uint32_t c = 0xFFFFFFFFu;
-    while (n--) {
-        c ^= *p++;
-        for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
-    }
+    while (n--) c = tab[(c ^ *p++) & 255u] ^ (c >> 8);
     return c ^ 0xFFFFFFFFu;
 }
 ```

```diff
-            qn_row_put(w, cur, up, pw, rowrun);
+            qn_row_put(w, cur, up, pw, 0); /* ablation: disable gap8 encoding candidate (row envelope stays on) */
```

编译（GCC 16.2.1；统一 `-O2 -std=c99 -fPIC -shared`，附加 `-Wall -Wextra`；**无 `-march=native`、无任何 ISA/SIMD 开关**）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
G=bin/qoi-next-research/build-bench-rounds/groups/ablation
python3 "$G/scripts/patch_headers.py"
CFLAGS="-O2 -std=c99 -fPIC -shared -Wall -Wextra"
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r10_crc_table" \
  -o "$G/plugins/r10_crc_table.so" research/qoi-next/bench-rounds/adapters/ablation/r10_crc_table.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r14_crc_table" \
  -o "$G/plugins/r14_crc_table.so" research/qoi-next/bench-rounds/adapters/ablation/r14_crc_table.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r12_nogap" \
  -o "$G/plugins/r12_nogap.so" research/qoi-next/bench-rounds/adapters/ablation/r12_nogap.c
```

（构建脚本：ignored `groups/ablation/build.sh`；插件产物：`groups/ablation/plugins/*.so`）。复用的 r09/r10/r12/r14 插件均为此前同口径 `gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra` 构建产物，未重新编译。

## 3. 验证与输出码流

### 3.1 Smoke

`ROUNDS=1 TARGET_MS=10 WARMUP_MS=10 SEED=20261229` 跑 9 个 label 到 ignored `groups/ablation/smoke/`：
- `verify.csv` 232 行全部 `status=ok` 且 encode_ok=decode_ok=roundtrip_ok=1（7 个四布局插件 × 29 项 + upstream_qoi 14 + upstream_qoy 15）。
- `raw_samples.csv` 64 行（64 job × 1 round），`hw_ok=1` 64/64、`cpu=6`、seed=20261229。

### 3.2 码流等价性/合法性（ctypes 逐项对拍）

脚本 ignored `groups/ablation/scripts/check_ablation_streams.py`（结果 `streams_check.txt` / `streams_check.csv`），对固定 29 项全部 4 布局逐项 encode 并比较：

- 共 174 条插件的编码流（6 个插件 × 29 项）：每条尾部 4 字节 CRC 均等于 `zlib.crc32(stream[:-4])`（little-endian），174/174 通过。
- **r10_crc_table vs r10_c99ref10**：4 布局 29/29 逐字节完全相同（每布局 sha256 相同：rgb24 `b96ea4de…`、rgba32 `711d4c49…`、i420 `53f6fa81…`、yuva420p `c0d9172a…`）；说明查表 CRC 不改码流且 CRC 位置未变。
- **r14_crc_table vs r14_c99ref14**：4 布局 29/29 逐字节完全相同（rgb24 同 r10 `b96ea4de…`、rgba32 `5acc187e…`、i420 `53f6fa81…`、yuva420p `f85f4b43…`）。
- **r12_nogap vs r12_c99ref12**：RGB24/RGBA32/I420 均逐字节完全相同（7/7、7/7、8/8）；仅 YUVA420P 不同（0/7 相同，7/7 项 nogap 更大，无一项更小）。双向交叉解码（r12 解 nogap 流、nogap 解 r12 流）29 项全部回环成功，且各自自有解码回环也全部成功，证明 nogap 码流是合法 0x15 语法。

### 3.3 码流字节/bpp 变化（来自 `stream_sizes.csv`）

| 布局 | r12 字节 | r12 bpp | nogap 字节 | nogap bpp | 字节差 | 差% |
|---|---:|---:|---:|---:|---:|---:|
| RGB24 | 5,636,732 | 5.3733 | 5,636,732 | 5.3733 | 0 | 0.000% |
| RGBA32 | 329,255 | 1.0194 | 329,255 | 1.0194 | 0 | 0.000% |
| I420 | 3,803,167 | 2.6827 | 3,803,167 | 2.6827 | 0 | 0.000% |
| YUVA420P | 367,118 | 0.6129 | 385,226 | 0.6431 | +18,108 | +4.932% |

- 即本消融只影响 YUVA420P 编码码流：关闭 gap8 后码流增加 18,108 B（相对 r12 输出 +4.932%；等价于 gap8 在 nogap 基线上节省 18,108/385,226 = 4.70% 字节），bpp 从 0.6129 增至 0.6431（+0.0302）。
- r10/r14 的查表 CRC 消融码流字节与 bpp 均完全不变（r10：RGB24 5,636,732/5.3733、RGBA32 402,285/1.2456、I420 3,803,167/2.6827、YUVA420P 385,226/0.6431；r14：RGBA32 325,177/1.0068、其余同 r10 的 RGB24/I420，YUVA420P 367,118/0.6129）。
- 说明：I420 的 gap8 路径本来就未启用（I420 的 desc.flags=0 → qn_yuv_put rowrun=0，qn_row_put 已接收 0），故 I420 码流相同；实测中仅 YUVA420P 的码流受此消融影响，RGB24/RGBA32/I420 均作为字节相同的对照。

### 3.4 正式 run

- 结果目录：`research/qoi-next/bench-rounds/results/ablation/`；运行时间 2026-12-29 02:59:04–03:00:41 +08:00（UTC 2026-12-28 18:59:04Z–19:00:41Z），hostname Desktop-ZgblKylin，WSL2 kernel 6.18.58.1-microsoft-standard-WSL2 x86_64，CPU Intel(R) Core(TM) i9-9900K @ 3.60GHz，nproc=16。
- 命令：`ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh research/qoi-next/bench-rounds/results/ablation <9 个 label=so>`（脚本 ignored `groups/ablation/final_run.sh`）；`flock -x bench.lock` 串行 + `taskset -c 6` / driver `sched_setaffinity` 固定 CPU6。
- 校验：`check_manifest.py` 通过（items=29，raw_bytes=64,503,286，7/7/8/7）；`env.txt`：rounds=7、target_ms=120、warmup_ms=150、seed=20261229、cpu_pinned=6、hw_available=1、plugin_count=9。
- 负载快照：run_before loadavg=0.41 0.23 0.47；run_after=0.89 0.45 0.53（本次 run 耗时约 97 s；计时锁内只有本 run 在 CPU6 计时）。
- `verify.csv` 232 行全部通过（status=ok、encode_ok=decode_ok=roundtrip_ok=1）；`stream_sizes.csv` 232 行；`raw_samples.csv` 448 行 = 64 个 plugin×layout×op job × 7 round，全部 `hw_ok=1`、`cpu=6`、seed=20261229、target_ms=120、round 0..6 完整。
- 覆盖：9 个固定 label（upstream_qoi、upstream_qoy、r09_c99ref、r10_c99ref10、r10_crc_table、r12_c99ref12、r12_nogap、r14_c99ref14、r14_crc_table）；7 个 qoi-next 插件每个 29 项，upstream_qoi 14 项（RGB24 7+RGBA32 7），upstream_qoy 15 项（I420 8+YUVA420P 7）；4 布局 7/7/8/7 共 29 项。

## 4. 同 run 配对结果摘要（实测）

完整逐项倍率、CI、更快轮数与 instr/B/cycles/B 见 `reports/ablation-deltas.md` 与 `results/ablation/pairwise.csv`。以下为本次同 run 实测要点（A/B > 1 表示 A 更快；95% CI 为按 round 配对中位比值的 2000 次 bootstrap，seed=20261229）：

- **R10 恢复查表 CRC（r10_crc_table / r10_c99ref10）**：8/8 个布局×操作单元格显著提速（CI 下界 > 1），配对中位倍率 1.057×（YUVA420P encode）–1.281×（RGB24 decode），几何平均 1.140×；码流逐字节不变。按 1−1/ratio 计，bitwise CRC 占 R10 原版运行时间约 5.4%–21.9%（单元格中位约 10.0%）。
- **R10 相对 R9 的回退解释**：R10 原版（r10_c99ref10 / r09_c99ref）在 5/8 个单元格更慢：RGB24 encode 0.807×、RGB24 decode 0.866×、RGBA32 decode 0.857×、I420 encode 0.959×、I420 decode 0.912×；恢复查表 CRC 后，这 5 个单元格相对 R9 的倍率升至 1.007×、1.131×、1.064×、1.026×、1.024×，缺口闭合比例（(fixed−base)/(1−base)）103.5%–197.6%（中位 144.7%），修复后 8/8 单元格 ratio_median ≥ 1.000（其中 RGB24 encode 1.007× CI [0.893, 1.060] 与 I420 decode 1.024× CI [0.987, 1.070] 包含 1，为持平；其余 6 项显著快于 R9）。即本次实测中 R10 相对 R9 的回退可由“CRC 查表丢失”解释，恢复后无布局仍慢于 R9。
- **R14 恢复查表 CRC（r14_crc_table / r14_c99ref14）**：8/8 个单元格显著提速，配对中位倍率 1.077×（YUVA420P encode）–1.262×（RGB24 decode），几何平均 1.154×；按 1−1/ratio 计，bitwise CRC 占 R14 当前运行时间约 7.2%–20.8%（中位约 13.0%）。码流逐字节不变。
- **gap8 的压缩/速度性价比（r12_nogap / r12_c99ref12，仅 YUVA420P 码流不同）**：关闭 gap8 后 YUVA420P 编码吞吐 1.258×（CI [1.149, 1.318]，7/7 轮更快），即启用 gap8 的编码吞吐约为 nogap 的 0.795×（单位数据编码时间 +25.8%）；YUVA420P 解码吞吐比 0.925×（CI [0.905, 0.988]，r12 的 gap8 流 6/7 轮更快），即 gap8 码流解码吞吐约为 nogap 的 1.081×（+8.1%）。压缩侧：gap8 使 YUVA420P 码流从 nogap 的 385,226 B 降到 367,118 B（−18,108 B = −4.70%；bpp 0.6431→0.6129，−0.0302），折合每节省 1% 码流字节约增加 5.48% 编码时间。RGB24/RGBA32/I420 码流逐字节相同，倍率 0.978×–0.998× 属噪声/代码布局对照（其中 RGB24 encode 0.996× CI [0.968, 0.998] 仅略低于 1）。

## 5. 统计口径与限制

- **同 run 配对**：A/B 为同一 `round` 内 A 的 mbps 除以 B 的 mbps（mbps = raw_bytes×passes×1000/elapsed_ns，按布局全部 item 的 raw 字节计）；7 个 round 的比值取中位数；95% CI 为对 7 个配对比值做 2000 次有放回重采样（固定 seed 20261229）后取中位数 2.5%/97.5% percentile（线性插值，与 template/analyze.py 相同口径）。A 更快轮数指同一 round 内 A 的 mbps 严格大于 B 的轮数。逐项倍率/CI 见 `reports/ablation-deltas.md` 与 `results/ablation/pairwise.csv`；相对 upstream 的完整表见 `reports/ablation.md`。
- 7 个 round 的 bootstrap CI 只反映本次 run 内的抽样波动，不包含跨 run 方差；单次 run 的小幅差异（尤其 <约 10–20%）不宜过度解读。本 run loadavg 较低（0.41→0.89），但其他进程/内存带宽/频率噪声仍在。
- **r10_crc_table vs r10_c99ref10 / r14_crc_table vs r14_c99ref14**：只替换 CRC 函数，头文件其余部分与适配器配置相同、输出码流逐字节相同，因此配对倍率可直接归因于 CRC 查表实现（含 encode 与 decode 两处 CRC 调用；decode 只有校验 CRC，encode 只有计算 CRC）。
- **r10_crc_table / r09_c99ref**：R9 与 R10 容器、flags 与实现均不同（R9 legacy QNRG/QNA9/QNY9、I420 flags=7；R10 QNC2、I420 flags=0），该对比回答“改回查表 CRC 后 R10 相对 R9 是否仍慢/哪些布局仍慢”，不是纯 CRC 单变量对照；纯 CRC 归因以第一条配对为准。
- **r12_nogap vs r12_c99ref12**：只关闭 YUVA420P 编码的 gap8 候选；解码器代码未改，但输入码流字节数/内容在 YUVA420P 上不同，因此 YUVA420P decode 的任何差异反映的是“解码不同码流”而非解码器实现差异；RGB24/RGBA32/I420 码流逐字节相同，其 enc/dec 倍率可作为同代码路径的噪声/代码布局对照。I420 未受 gap8 影响（实测码流相同）。
- **bpp**：由 `stream_sizes.csv` 按插件×布局汇总：`stream_bytes×8/该布局全部 item 像素数`；包含头部与 CRC 尾。
- **硬件计数**：`perf_event_open` PERF_TYPE_HARDWARE instructions/cycles，exclude_kernel=1、exclude_hv=1，无 time_enabled/time_running 缩放；本 run hw_ok=448/448。instr/B、cycles/B 取 hw_ok=1 样本中位，包含计时窗口内 free/时钟/harness 开销，仅近似参考。
- **API 口径**：仅整图 public API；encode/decode 输出 buffer 在计时调用内 malloc/realloc，调用方 `qnb_free` 释放；不测预分配/流式/workspace 模式。上游插件为模板固定实现（upstream_qoy 含布局转换），与直接平面 raw 的 qoi-next 插件口径不同。
- 本报告全部性能与码流数字来自本次同 run 实测（`results/ablation/`）与 ignored 消融构建产物验证；未引用任何历史报告中的性能数字。无历史性能数字对照。
- 未改动 template/manifests/已有源码/其他组文件；未执行 git add/commit。新增文件仅位于 `research/qoi-next/bench-rounds/results/ablation/`、`reports/ablation*`、`adapters/ablation/` 与 ignored `bin/.../groups/ablation/`。
