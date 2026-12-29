# 第 12 轮 notes（qoi-next bench-rounds；tree-90b8507697b30dc6 / g6）

## 标签归属与同 run 设计
- 本次同一 run 包含：upstream_qoi、upstream_qoy、r11_c99ref11、r11_rgba11、r11_yuva11、r12_c99ref12、r12_stream12。结果目录：research/qoi-next/bench-rounds/results/rounds11-12/。
- **第 12 轮标签**：r12_c99ref12（主实现，四布局）；r12_stream12（可选 C++14 流式工程层，仅 I420/YUVA420P）。
- r11_c99ref11、r11_rgba11、r11_yuva11 属于第 11 轮，保留在同一 run 中作为对端轮次对照；本报告表格列出全部 7 个 label（含 upstream）。

## 环境与口径
- 实测时间：本地 2026-12-29 02:33:03–02:34:45 +08:00（UTC 2026-12-28T18:33:03Z–18:34:45Z），由 run_before.txt / run_after.txt / env.txt 记录。
- 环境：Windows WSL2，hostname=Desktop-ZgblKylin，Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz，nproc=16，计时固定 CPU6。
- 工具链：gcc/g++ 16.2.1 20260810；driver 由 g++ -O2 -std=c++14 构建（driver_build_date=Dec 29 2026 02:27:56，__VERSION__=16.2.1 20260810）；Python 3.14.10（仅用于 check_manifest.py / analyze.py）。
- 运行口径：ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229；经 template/run_bench.sh 获取 bench.lock 的 flock 排他锁后以 taskset -c 6 运行（driver 内再 sched_setaffinity 到 CPU6）；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 共 64,503,286 字节，逐项 SHA-256 校验通过后计时）。
- 硬件计数：hw_requested=1，hw_available=1；raw_samples.csv 160 行（32 job × 5 rounds），hw_ok=1 的样本 160/160。
- 环境噪声：run_before loadavg=2.07 1.07 0.68，run_after loadavg=2.55 1.50 0.88（其他 CPU 上有并行构建/任务，计时仅固定在 CPU6 且持 flock 串行）；5 轮按 round 配对的 bootstrap CI 只反映本次 run 内的波动。
- 编译口径：全部插件 -O2，无 -march=native、无显式 SIMD/ISA 编译开关；r11/r12 的 C99 参考用 -std=c99，C++ 头按自身要求用 -std=c++17（rgba11/yuva11）或 -std=c++14（stream12）。均为标量构建，未使用 SIMD 变体。

## 插件清单、源码、配置与编译命令
| label | 实现源码 | 适配器源码 | mask | 支持布局 | 配置/flags/policy/dict/unpack | SIMD |
|---|---|---|---|---|---|---|
| r12_c99ref12 | research/qoi-next/c99ref12/qoi_next.h | research/qoi-next/bench-rounds/adapters/round12/plugin_c99ref12.c | 0xFF | RGB24/RGBA32/I420/YUVA420P（编+解） | QNC2；desc.flags：RGB24/RGBA32/I420=0，YUVA420P=QOI_NEXT_ROW_RUN(1)；colorspace=0；decode out_format=QOI_NEXT_KEEP；无 dict/policy/unpack 选项；编码返回 malloc 流，解码返回 malloc raw | 否（标量 C99） |
| r12_stream12 | research/qoi-next/stream12/stream12_codec.hpp | research/qoi-next/bench-rounds/adapters/round12/plugin_stream12.cpp | 0xCC | 仅 I420/YUVA420P（编+解）；RGB24/RGBA32 N/A | RowEncoder profile：I420=0x01、YUVA420P=0x15；staged=true、outputStageBytes=0（直接写 malloc 增长 sink）；整图包装为按平面顺序逐行 push_row(Y,U,V,(A))+finish；StreamDecoder DecodeWholeRaw，单次 feed(整条码流)+finish；调用方 workspace 由适配器在每次调用内 posix_memalign 分配并 free（编码：RowEncoder 状态+65,536B history+4,608B prefix stage；解码：状态+1,024B input scratch）；无 dict/policy/unpack | 否（标量 C++14） |

编译命令（本组构建脚本 research/qoi-next/bench-rounds/adapters/round12/build.sh；输出 bin/qoi-next-research/build-bench-rounds/groups/g6/plugins/）：

```bash
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref12 -o .../r12_c99ref12.so research/qoi-next/bench-rounds/adapters/round12/plugin_c99ref12.c
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/stream12 -o .../r12_stream12.so research/qoi-next/bench-rounds/adapters/round12/plugin_stream12.cpp
```
- 每个实现单独编译为一个 .so/独立 TU，未混用同名头或同名命名空间。
- r12_c99ref12 的 qoi_next.h 以 QOI_NEXT_IMPLEMENTATION 引入适配器 TU；r12_stream12 适配器自行分配输出的 malloc 缓冲（编码 sink 初始容量 2*raw+4096 并可按需 realloc，解码直接 malloc 期望 raw 字节）并在结束时归还给调用方（qnb_free=free）。
- 口径差异：r12_stream12 是显式 workspace 的流式工程层，不是整图 API；本适配器把整图编码包装为逐行 push_row、整图解码包装为一次 feed(整条流)+finish，workspace 分配/释放计入计时调用，因此与 r12_c99ref12 的整图 API 计时不等价，只能作同 run 参考。
- 适配器对 raw 字节数、宽高（1..65536）与格式做前置校验；不支持的布局不置 mask（N/A，不硬造）。

## 校验与对拍
- verify.csv 共 116 条数据行，全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1，逐项 encode→decode→memcmp）。其中第 12 轮标签 44 行（r12_c99ref12 29 + r12_stream12 15）；upstream 29 行；第 11 轮标签 43 行。
- stream_sizes.csv：r12_c99ref12 与 r12_stream12 在 I420（8 项）与 YUVA420P（7 项）码流字节数逐项一致；r12_c99ref12 与 r11_c99ref11 四布局 29 项码流字节数逐项一致。
- 额外非计时对拍（bin/qoi-next-research/build-bench-rounds/groups/g6/check_streams.py，输出 stream_equality.txt）：r12_c99ref12 vs r12_stream12 I420/YUVA420P 15/15 编码码流逐字节相同；r12_c99ref12 vs r11_c99ref11 四布局 29/29 逐字节相同；r11_c99ref11 vs r11_rgba11 RGBA32 7/7、vs r11_yuva11 YUVA420P 7/7 逐字节相同。
- 校验命令输出：verify OK: rows=116; labels=7/7; summary rows=32。

## 实测结果（第 12 轮标签，同 run 配对 upstream；median MB/s，相对 upstream 为按 round 配对的 MB/s 比值中位数与 95% bootstrap CI）
| 插件 | 布局 | 操作 | median MB/s | 相对 upstream | 95% CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---|---|---:|---|---|---:|---:|---:|---:|---:|
| r12_c99ref12 | RGB24 | encode | 72.91 | 0.204× | [0.165, 0.316] | 0/5 | 88.16 | 51.47 | 5.373 | 9.70 |
| r12_c99ref12 | RGB24 | decode | 106.70 | 0.212× | [0.171, 0.222] | 0/5 | 84.11 | 36.43 | 5.373 | 9.28 |
| r12_c99ref12 | RGBA32 | encode | 277.62 | 0.336× | [0.278, 0.465] | 0/5 | 23.19 | 14.33 | 1.019 | 4.41 |
| r12_c99ref12 | RGBA32 | decode | 419.86 | 0.264× | [0.203, 0.297] | 0/5 | 19.17 | 9.03 | 1.019 | 12.50 |
| r12_c99ref12 | I420 | encode | 49.23 | 0.133× | [0.095, 0.198] | 0/5 | 154.19 | 81.94 | 2.683 | 17.10 |
| r12_c99ref12 | I420 | decode | 61.05 | 0.137× | [0.130, 0.150] | 0/5 | 124.62 | 65.67 | 2.683 | 5.99 |
| r12_c99ref12 | YUVA420P | encode | 174.95 | 0.255× | [0.212, 0.383] | 0/5 | 37.13 | 20.78 | 0.613 | 21.86 |
| r12_c99ref12 | YUVA420P | decode | 451.07 | 0.549× | [0.516, 0.696] | 0/5 | 15.79 | 8.16 | 0.613 | 13.85 |
| r12_stream12 | I420 | encode | 38.72 | 0.120× | [0.099, 0.156] | 0/5 | 179.74 | 93.03 | 2.683 | 13.22 |
| r12_stream12 | I420 | decode | 87.74 | 0.189× | [0.161, 0.229] | 0/5 | 67.34 | 46.00 | 2.683 | 11.71 |
| r12_stream12 | YUVA420P | encode | 134.19 | 0.196× | [0.147, 0.262] | 0/5 | 61.90 | 29.64 | 0.613 | 16.37 |
| r12_stream12 | YUVA420P | decode | 658.22 | 0.826× | [0.754, 0.926] | 0/5 | 9.36 | 6.12 | 0.613 | 11.33 |

upstream 基线 median：upstream_qoi RGB24 encode 410.76 / decode 570.83 MB/s，RGBA32 encode 848.20 / decode 1706.57 MB/s；upstream_qoy I420 encode 374.00 / decode 416.09 MB/s，YUVA420P encode 680.35 / decode 792.79 MB/s。

## 与第 11 轮（同 run）及 stream12 的差异
- 第 12 轮 r12_c99ref12 相对第 11 轮 r11_c99ref11 的同 run 按 round 配对中位倍率（r12/r11，5 轮，由 raw_samples.csv 直接计算，非 analyze.py 的 upstream 配对）：RGB24 encode 0.890× / decode 1.033×；RGBA32 encode 1.117× / decode 0.877×；I420 encode 1.159× / decode 1.107×；YUVA420P encode 0.849× / decode 1.061×。点估计（median 之比）为 RGB24 0.846×/0.986×、RGBA32 1.050×/0.854×、I420 1.227×/1.103×、YUVA420P 0.849×/1.061×。方向不一致（I420 提升、YUVA encode 与 RGB24 encode 下降）；两轮四布局 29 项编码码流逐字节相同（见上），且对 upstream 的 CI 重叠，不能据此判定明确回退，只记为同 run 内互有快慢的波动。
- r12_stream12 vs r12_c99ref12（同 run 按 round 配对中位倍率，raw_samples.csv 计算）：I420 encode 0.868×（点估计 0.787×）/ decode 1.381×（点估计 1.437×）；YUVA420P encode 0.767×（点估计 0.767×）/ decode 1.372×（点估计 1.459×）。stream12 解码明显更快，编码更慢；两者码流逐字节相同但 API/workspace 口径不同（见上），该差异仅作参考。

## 异常与限制
- **所有第 12 轮插件均慢于 upstream**：I420 约 0.12–0.14×（stream12 decode 0.19×），RGB24 约 0.20–0.21×，RGBA32 约 0.26–0.34×，YUVA420P 约 0.20–0.55×（stream12 decode 0.83× 为本组最接近上游项）；verify 全通过、码流与对应参考逐字节一致，属于标量参考/流式原型与上游 QOI/QOY 的实现差距。
- 环境噪声：upstream_qoi RGB24/RGBA32 encode CV=22.60%/24.50%；r12_c99ref12 YUVA420P encode CV=21.86%，I420 encode CV=17.10%；stream12 各样本 CV 约 11–16%。配对 bootstrap CI 在部分项很宽（如 r12_c99ref12 RGB24 encode [0.165, 0.316]、YUVA420P encode [0.212, 0.383]），小倍率差异不宜过度解读。
- 硬件计数可用（160/160 hw_ok=1），instr/B、cycles/B 只作近似（含 free、时钟读取与 harness 循环开销，无 time_enabled/time_running 缩放）。
- 限制：仅 5 rounds、单次 run；环境 loadavg 2.07–2.55；只测 public 整图 ABI（输出分配与 free 计入）；r12_stream12 的整个 workspace 分配/释放与逐行 push_row/单次 feed 包装计入计时，与 r12_c99ref12 整图 API 口径不同；r12_stream12 不支持 RGB24/RGBA32（N/A）。
- 结果原始文件：research/qoi-next/bench-rounds/results/rounds11-12/（verify.csv、stream_sizes.csv、raw_samples.csv、env.txt、run_before.txt、run_after.txt、driver.log、summary.json、summary.csv、REPORT.md）。
