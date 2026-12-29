# 第 11–12 轮整组 notes（qoi-next bench-rounds；tree-90b8507697b30dc6 / g6）

## 标签归属
- 同一 run 的 7 个 label：upstream_qoi、upstream_qoy；第 11 轮 r11_c99ref11（主，四布局）、r11_rgba11（RGBA32 C++ 对照）、r11_yuva11（YUVA420P C++ 对照）；第 12 轮 r12_c99ref12（主，四布局）、r12_stream12（I420/YUVA420P C++14 流式对照）。
- 结果目录 research/qoi-next/bench-rounds/results/rounds11-12/；本整组报告与 round11.md、round12.md 共用同一份原始数据与同 run 配对口径（每轮报告保留全部 7 个 label 对照表）。

## 环境与口径
- 实测时间：2026-12-29 02:33:03–02:34:45 +08:00（UTC 2026-12-28T18:33:03Z–18:34:45Z）。
- 环境：WSL2，Linux 6.18.58.1-microsoft-standard-WSL2 x86_64，Desktop-ZgblKylin，Intel Core i9-9900K @ 3.60GHz，nproc=16，固定 CPU6。
- 工具链：gcc/g++ 16.2.1 20260810（driver 以 g++ -O2 -std=c++14 构建，driver_build_date=Dec 29 2026 02:27:56）；Python 3.14.10。
- 运行：ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229；template/run_bench.sh（flock bench.lock 排他 + taskset -c 6 + driver sched_setaffinity CPU6）；固定 29 项、raw 64,503,286 字节（7/7/8/7，SHA-256 校验通过）。
- 硬件计数：hw_requested=1，hw_available=1；160/160 samples hw_ok=1。loadavg before 2.07 1.07 0.68 / after 2.55 1.50 0.88。
- 编译：全部 -O2，无 -march=native、无 SIMD 开关；C99（c99ref11/c99ref12）、C++17（rgba11/yuva11）、C++14（stream12）；均为标量。

## 插件、源码、配置
| label | 轮次 | 实现源码 | 适配器 | mask/支持布局 | 配置 |
|---|---|---|---|---|---|
| r11_c99ref11 | 11 | research/qoi-next/c99ref11/qoi_next.h | adapters/round11/plugin_c99ref11.c | 0xFF；四布局编+解 | flags RGB/RGBA/I420=0、YUVA420P=QOI_NEXT_ROW_RUN(1)、colorspace=0、decode KEEP；整图 malloc；无 SIMD |
| r11_rgba11 | 11 | research/qoi-next/rgba11/qn_rgba11.hpp | adapters/round11/plugin_rgba11.cpp | 0x22；仅 RGBA32；其余 N/A | Profile B8=0x24，allow_ref17=true，decode expect=PROFILE_B8；std::vector→malloc 拷贝；无 SIMD |
| r11_yuva11 | 11 | research/qoi-next/yuva11/qn_yuva11.hpp | adapters/round11/plugin_yuva11.cpp | 0x88；仅 YUVA420P；其余 N/A | syntax=2→flags 0x15（ROW RUN+gap8）；MemoryRowSource 整图喂行；vector→malloc 拷贝；无 SIMD |
| r12_c99ref12 | 12 | research/qoi-next/c99ref12/qoi_next.h | adapters/round12/plugin_c99ref12.c | 0xFF；四布局编+解 | flags 同上；colorspace=0；decode KEEP；整图 malloc；无 SIMD |
| r12_stream12 | 12 | research/qoi-next/stream12/stream12_codec.hpp | adapters/round12/plugin_stream12.cpp | 0xCC；I420/YUVA420P；RGB/RGBA N/A | profile I420=0x01/YUVA=0x15；staged=true、outputStage=0；逐行 push_row、整图 feed+finish、DecodeWholeRaw；每次调用 malloc/free workspace；无 SIMD |

编译命令见两份分轮 notes 及 adapters/round11/build.sh、adapters/round12/build.sh；输出插件位于 bin/qoi-next-research/build-bench-rounds/groups/g6/plugins/（r11_c99ref11.so、r11_rgba11.so、r11_yuva11.so、r12_c99ref12.so、r12_stream12.so）。

## 校验
- verify.csv：116 行数据全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1），逐项 encode→decode→memcmp。分轮标签行数：第 11 轮 43（29+7+7）、第 12 轮 44（29+15）、upstream 29。
- 码流对拍（非计时，groups/g6/check_streams.py）：r11_c99ref11 与 r11_rgba11 RGBA32 7/7、与 r11_yuva11 YUVA420P 7/7 编码逐字节相同；r11_c99ref11 与 r12_c99ref12 四布局 29/29 逐字节相同；r12_c99ref12 与 r12_stream12 I420/YUVA420P 15/15 逐字节相同。

## 汇总实测（median MB/s 与相对 upstream 倍率，同 run 按 round 配对）
| 布局 | 插件 | encode MB/s（倍率） | decode MB/s（倍率） |
|---|---|---|---|
| RGB24 | upstream_qoi | 410.76（基线） | 570.83（基线） |
| RGB24 | r11_c99ref11 | 86.16（0.204×） | 108.18（0.205×） |
| RGB24 | r12_c99ref12 | 72.91（0.204×） | 106.70（0.212×） |
| RGBA32 | upstream_qoi | 848.20（基线） | 1706.57（基线） |
| RGBA32 | r11_c99ref11 | 264.40（0.292×） | 491.89（0.316×） |
| RGBA32 | r11_rgba11 | 290.78（0.381×） | 736.42（0.436×） |
| RGBA32 | r12_c99ref12 | 277.62（0.336×） | 419.86（0.264×） |
| I420 | upstream_qoy | 374.00（基线） | 416.09（基线） |
| I420 | r11_c99ref11 | 40.12（0.107×） | 55.34（0.118×） |
| I420 | r12_c99ref12 | 49.23（0.133×） | 61.05（0.137×） |
| I420 | r12_stream12 | 38.72（0.120×） | 87.74（0.189×） |
| YUVA420P | upstream_qoy | 680.35（基线） | 792.79（基线） |
| YUVA420P | r11_c99ref11 | 206.10（0.301×） | 425.26（0.516×） |
| YUVA420P | r11_yuva11 | 227.05（0.348×） | 692.74（0.879×） |
| YUVA420P | r12_c99ref12 | 174.95（0.255×） | 451.07（0.549×） |
| YUVA420P | r12_stream12 | 134.19（0.196×） | 658.22（0.826×） |

## 组内结论与差异
- 同 run 配对（r12_c99ref12 / r11_c99ref11，5 轮中位比）：RGB24 encode 0.890× / decode 1.033×；RGBA32 encode 1.117× / decode 0.877×；I420 encode 1.159× / decode 1.107×；YUVA420P encode 0.849× / decode 1.061×。互有快慢、对 upstream 的 CI 重叠，且两轮四布局码流逐字节相同，不支持“第 12 轮出现明确性能回退”的结论。
- 第 11 轮 C++ 对照相对 C99 参考（同 run 配对中位比）：rgba11 RGBA32 encode 1.258× / decode 1.497×；yuva11 YUVA420P encode 1.012× / decode 1.577×；C++ 实现（含 vector→malloc 拷贝）在 RGBA32 与 YUVA 解码上明显更快。
- 第 12 轮 stream12 相对 c99ref12（同 run 配对中位比）：I420 encode 0.868× / decode 1.381×；YUVA420P encode 0.767× / decode 1.372×；码流逐字节相同，但 stream12 是显式 workspace 的流式层（本适配器每次调用 malloc/free workspace、逐行 push_row、整图 feed），与整图 API 口径不同，仅供对照。
- 全组均慢于 upstream（I420 0.11–0.14×、RGB24 0.20–0.21×、RGBA32 0.26–0.44×、YUVA420P 0.20–0.88×，最接近的是 r11_yuva11 decode 0.879× 与 r12_stream12 decode 0.826×）；均属标量参考/原型实现与上游 QOI/QOY 的差距，verify 全通过、码流对拍一致，非适配器失败。

## 异常与限制
- 硬件计数可用（160/160 hw_ok=1），instr/B、cycles/B 为近似（含 free、时钟读取与 harness 循环，无 time_enabled/time_running 缩放）。
- 环境噪声：upstream_qoi RGB24/RGBA32 encode CV=22.60%/24.50%；r12_c99ref12 YUVA420P encode CV=21.86%；部分配对 bootstrap CI 很宽（如 r12_c99ref12 RGB24 encode [0.165, 0.316]），5 rounds 单次 run，小差异不宜过度解读。
- 只测 public 整图 ABI（输出 malloc/free 计入）；r11_rgba11 仅 RGBA32、r11_yuva11 仅 YUVA420P、r12_stream12 仅 I420/YUVA420P，其余布局 N/A；适配器 C++ 包装的 vector→malloc 拷贝、stream12 workspace 分配与逐行/整图包装均计入计时。
- 原始数据与生成报告：research/qoi-next/bench-rounds/results/rounds11-12/；分轮报告 reports/round11.md、reports/round12.md；本整组报告 reports/rounds11-12.md；notes 为 reports/round11-notes.md、reports/round12-notes.md、reports/rounds11-12-notes.md。
