# 第 11 轮 notes（qoi-next bench-rounds；tree-90b8507697b30dc6 / g6）

## 标签归属与同 run 设计
- 本次同一 run 包含：upstream_qoi、upstream_qoy、r11_c99ref11、r11_rgba11、r11_yuva11、r12_c99ref12、r12_stream12。结果目录：research/qoi-next/bench-rounds/results/rounds11-12/。
- **第 11 轮标签**：r11_c99ref11（主实现，四布局）、r11_rgba11（可选 C++ 对照，RGBA32）、r11_yuva11（可选 C++ 对照，YUVA420P）。
- r12_c99ref12、r12_stream12 属于第 12 轮，保留在同一 run 中作为对端轮次对照；本报告表格列出全部 7 个 label（含 upstream）。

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
| r11_c99ref11 | research/qoi-next/c99ref11/qoi_next.h | research/qoi-next/bench-rounds/adapters/round11/plugin_c99ref11.c | 0xFF | RGB24/RGBA32/I420/YUVA420P（编+解） | QNC2；desc.flags：RGB24/RGBA32/I420=0，YUVA420P=QOI_NEXT_ROW_RUN(1)；colorspace=0；decode out_format=QOI_NEXT_KEEP；无 dict/policy/unpack 选项；编码返回 malloc 流，解码返回 malloc raw | 否（标量 C99） |
| r11_rgba11 | research/qoi-next/rgba11/qn_rgba11.hpp | research/qoi-next/bench-rounds/adapters/round11/plugin_rgba11.cpp | 0x22 | 仅 RGBA32（编+解）；RGB24/I420/YUVA420P N/A | Profile B8=0x24（256 槽第二直接表）；encode_rgba11 默认 allow_ref17=true；decode expect=PROFILE_B8；无 dict/policy/unpack | 否（标量 C++17） |
| r11_yuva11 | research/qoi-next/yuva11/qn_yuva11.hpp | research/qoi-next/bench-rounds/adapters/round11/plugin_yuva11.cpp | 0x88 | 仅 YUVA420P（编+解）；RGB24/RGBA32/I420 N/A | syntax=2 → layoutflags 0x15（ROW RUN + gap8）；qnc2::MemoryRowSource 整图喂行；解码用 qnc2::parseHeader + qnc2::decode；无 dict/policy/unpack | 否（标量 C++17） |

编译命令（本组构建脚本 research/qoi-next/bench-rounds/adapters/round11/build.sh；输出 bin/qoi-next-research/build-bench-rounds/groups/g6/plugins/）：

```bash
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref11 -o .../r11_c99ref11.so research/qoi-next/bench-rounds/adapters/round11/plugin_c99ref11.c
g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/rgba11 -o .../r11_rgba11.so research/qoi-next/bench-rounds/adapters/round11/plugin_rgba11.cpp
g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuva11 -o .../r11_yuva11.so research/qoi-next/bench-rounds/adapters/round11/plugin_yuva11.cpp
```
- 每个实现单独编译为一个 .so/独立 TU，未混用同名头或同名命名空间。
- r11_rgba11 编码通过 encode_rgba11 生成 std::vector 后拷贝到插件 malloc 缓冲；r11_yuva11 编码通过 encodeYuva(std::vector) 后拷贝到 malloc 缓冲；该拷贝计入计时调用（qnb_free=free）。r11_yuva11 解码在 parseHeader 后直接写入 malloc 缓冲；r11_rgba11 解码在适配器检查 QNC2 头（flags=0x24、宽高匹配）后直接写入 malloc 缓冲。
- 适配器对 raw 字节数、宽高（1..65536）与格式做前置校验；不支持的布局不置 mask（N/A，不硬造）。

## 校验与对拍
- verify.csv 共 116 条数据行，全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1，逐项 encode→decode→memcmp）。其中第 11 轮标签 43 行（r11_c99ref11 29 + r11_rgba11 7 + r11_yuva11 7）；upstream 29 行；第 12 轮标签 44 行。
- stream_sizes.csv：r11_c99ref11 与 r11_rgba11 在 RGBA32 的 7 项码流字节数逐项一致；r11_c99ref11 与 r11_yuva11 在 YUVA420P 的 7 项一致。
- 额外非计时对拍（bin/qoi-next-research/build-bench-rounds/groups/g6/check_streams.py，输出 stream_equality.txt）：r11_c99ref11 vs r11_rgba11 RGBA32 7/7 编码码流逐字节相同；r11_c99ref11 vs r11_yuva11 YUVA420P 7/7 逐字节相同；r11_c99ref11 vs r12_c99ref12 四布局 29/29 逐字节相同；r12_c99ref12 vs r12_stream12 I420/YUVA420P 15/15 逐字节相同。
- 校验命令输出：verify OK: rows=116; labels=7/7; summary rows=32。

## 实测结果（第 11 轮标签，同 run 配对 upstream；median MB/s，相对 upstream 为按 round 配对的 MB/s 比值中位数与 95% bootstrap CI）
| 插件 | 布局 | 操作 | median MB/s | 相对 upstream | 95% CI | 更快轮数 | instr/B | cycles/B | bpp | CV% |
|---|---|---|---:|---|---|---:|---:|---:|---:|---:|
| r11_c99ref11 | RGB24 | encode | 86.16 | 0.204× | [0.202, 0.355] | 0/5 | 87.85 | 46.97 | 5.373 | 5.99 |
| r11_c99ref11 | RGB24 | decode | 108.18 | 0.205× | [0.177, 0.238] | 0/5 | 84.74 | 36.28 | 5.373 | 5.74 |
| r11_c99ref11 | RGBA32 | encode | 264.40 | 0.292× | [0.249, 0.401] | 0/5 | 23.11 | 14.86 | 1.019 | 12.49 |
| r11_c99ref11 | RGBA32 | decode | 491.89 | 0.316× | [0.222, 0.359] | 0/5 | 19.14 | 8.02 | 1.019 | 10.52 |
| r11_c99ref11 | I420 | encode | 40.12 | 0.107× | [0.099, 0.161] | 0/5 | 185.37 | 99.94 | 2.683 | 6.91 |
| r11_c99ref11 | I420 | decode | 55.34 | 0.118× | [0.095, 0.136] | 0/5 | 124.62 | 72.26 | 2.683 | 14.54 |
| r11_c99ref11 | YUVA420P | encode | 206.10 | 0.301× | [0.237, 0.388] | 0/5 | 37.79 | 18.83 | 0.613 | 8.85 |
| r11_c99ref11 | YUVA420P | decode | 425.26 | 0.516× | [0.494, 0.696] | 0/5 | 15.79 | 8.70 | 0.613 | 10.58 |
| r11_rgba11 | RGBA32 | encode | 290.78 | 0.381× | [0.309, 0.511] | 0/5 | 26.56 | 13.92 | 1.019 | 9.25 |
| r11_rgba11 | RGBA32 | decode | 736.42 | 0.436× | [0.328, 0.568] | 0/5 | 9.89 | 5.27 | 1.019 | 18.71 |
| r11_yuva11 | YUVA420P | encode | 227.05 | 0.348× | [0.193, 0.374] | 0/5 | 33.29 | 17.94 | 0.613 | 16.59 |
| r11_yuva11 | YUVA420P | decode | 692.74 | 0.879× | [0.721, 1.005] | 1/5 | 8.84 | 5.83 | 0.613 | 9.91 |

upstream 基线 median：upstream_qoi RGB24 encode 410.76 / decode 570.83 MB/s，RGBA32 encode 848.20 / decode 1706.57 MB/s；upstream_qoy I420 encode 374.00 / decode 416.09 MB/s，YUVA420P encode 680.35 / decode 792.79 MB/s。

## 与第 12 轮（同 run）及本轮 C++ 对照的差异
- 第 12 轮 r12_c99ref12（四布局）相对第 11 轮 r11_c99ref11 的同 run 按 round 配对中位倍率（r12/r11，5 轮，由 raw_samples.csv 直接计算，非 analyze.py 的 upstream 配对）：RGB24 encode 0.890× / decode 1.033×；RGBA32 encode 1.117× / decode 0.877×；I420 encode 1.159× / decode 1.107×；YUVA420P encode 0.849× / decode 1.061×。点估计（median 之比）为 RGB24 0.846×/0.986×、RGBA32 1.050×/0.854×、I420 1.227×/1.103×、YUVA420P 0.849×/1.061×。方向不一致（I420 提升、YUVA encode 与 RGB24 encode 下降），且对 upstream 的 bootstrap CI 重叠较大；两轮四布局的 29 项编码码流逐字节相同（见上），不能据此判定明确的性能回退，只能记为同 run 内互有快慢的波动。
- 本轮 C++ 对照 vs r11_c99ref11（同 run 配对中位倍率，raw_samples.csv 计算）：r11_rgba11 RGBA32 encode 1.258×（点估计 290.78/264.40=1.100×）、decode 1.497×（点估计 1.497×）；r11_yuva11 YUVA420P encode 1.012×（点估计 1.102×）、decode 1.577×（点估计 1.629×）。r11_yuva11 decode 是第 11 轮唯一相对 upstream 接近持平的项（0.879×，1/5 轮更快，CI 上界 1.005）。

## 异常与限制
- **所有第 11 轮插件均慢于 upstream**：I420 仅约 0.11–0.12×，RGB24 约 0.20–0.21×，RGBA32 约 0.26–0.44×，YUVA420P 约 0.20–0.88×（r11_yuva11 decode 最接近）；这是标量 C99/C++ 参考实现与上游 QOI/QOY 的差距，不是本轮适配器失败（verify 全通过、码流与参考逐字节一致）。
- upstream_qoi 的样本噪声较大（RGB24 encode CV=22.60%、RGBA32 encode CV=24.50%），导致对应配对 bootstrap CI 较宽（如 r12_c99ref12 RGB24 encode CI [0.165, 0.316]）；r11 自身 CV 多在 5.7%–16.6%（r11_rgba11 decode 18.71%）。
- 硬件计数可用（160/160 hw_ok=1），instr/B、cycles/B 只作近似：perf_event_open 计数含计时窗口内的 free、时钟读取与驱动循环开销，未做 time_enabled/time_running 缩放。
- 限制：仅 5 rounds、单次 run；环境 loadavg 2.07–2.55；只测 public 整图 API（输出分配与 free 计入），不测预分配/复用缓冲；C++ 适配器的 vector→malloc 拷贝与原实现内部缓冲分配计入计时；r11_rgba11 仅 RGBA32、r11_yuva11 仅 YUVA420P，其余布局不支持（N/A）。
- 结果原始文件：research/qoi-next/bench-rounds/results/rounds11-12/（verify.csv、stream_sizes.csv、raw_samples.csv、env.txt、run_before.txt、run_after.txt、driver.log、summary.json、summary.csv、REPORT.md）。
