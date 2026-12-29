你是 QOI Next 无损图像编码项目的技术顾问。请基于下面的项目约束和当前实测状态，给出下一轮（第 16 轮）的具体方案建议。回答使用简体中文，重实测与预算意识，避免空泛。

## 用户任务约束（最高优先级，已写入 qoi-next-plan.md 开头）
- 以基于纯 C99 代码的参考实现为开发核心，以 third_party/ 中的上游代码（qoi.h、qoy.h）为对比基准。
- 每轮都要在 性能-压缩率 的权衡上取得进步；某一项进步时，另一项只允许很低程度的回退，即相对于上游版本和上一轮的版本，要保持帕累托改进。
- 新算法无需和上游算法兼容，但保持 KISS 设计，核心代码在 800 行内，spec 在 2 页 PDF 内。
- 核心约束（改进目标）：性能-压缩率在 C99 参考实现上均优于上游。
- 若 plan 和当前代码中的设计和方向不符合改进需求，以实际改进方向为准；plan 设计只作为初始参考思路。
- 算法设计需要同时兼容 SIMT（CUDA）和 SIMD（AVX2、NEON）优化。
- 无 ARM 设备时，可通过 QEMU 验证 aarch64 编译运行，但不能作为性能参考。

## 当前状态（第 15 轮结束后）
工作树根：E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL: /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next），分支 feat-qoi-next。
- 正式 C99 参考实现：research/qoi-next/c99ref15/qoi_next.h（800 counted/850 physical 行，QNC2 格式）。规范：research/qoi-next/qnc2-spec14/QNC2-spec.md 与 QNC2-spec.pdf（A4 两页）。
- 上游基准：third_party/qoi.h（RGB/RGBA）、third_party/qoy.h（YUV：I420 用 QOY3，YUVA420P 用 QOY4，布局转换 e2e 在计时内）。
- 数据集：bin/data（统一 item 数据集，474 items / 1204 raw / 107 sources；布局计数 alpha 65、i420 400、nv12 118、nv12a 15、rgb24 292、rgba32 157、yuva420p 157）。上游 QOI/QOY 数据集也在 research/qoi-next/corpus*、perf14 manifests 等。
- 基准驱动：research/qoi-next/perf14/perf_driver.cpp（public 整图 API，-O2 标量，CPU 绑定，硬件 instr/cycles）；第 15 轮最终验收报告 docs/qoi-next-validation-15.md、research/qoi-next/gate15/REPORT.md。

### 第 15 轮最终硬门槛（gate15，静默窗口 39 suites/726 samples，n=3）
吞吐比 R = 候选/上游（逐轮配对中位），MB/s：
| 候选 | 布局 | 编码 R（候选/上游） | 解码 R |
|---|---|---|---|
| ref15（C99 800行参考） | RGB24 | 0.2133 (75.05 vs 351.79) | 0.2542 (107.10 vs 446.10) |
| ref15 | RGBA32 | 0.2529 (164.44 vs 650.28) | 0.2699 (248.51 vs 962.37) |
| ref15 | I420 | 0.1306 (51.47 vs 396.36) | 0.1645 (81.43 vs 496.39) |
| ref15 | YUVA420P | 0.1214 (82.23 vs 681.38) | 0.2849 (201.34 vs 742.45) |
| eng15（1362行工程超集，等价码流） | RGB24 | 0.3699 (130.13 vs 351.79) | 0.4959 (221.24 vs 446.10) |
| eng15 | RGBA32 | 0.4108 (267.14 vs 650.28) | 0.4405 (426.14 vs 962.37) |
| eng15 | I420 | 0.3032 (121.76 vs 396.36) | 0.3450 (169.63 vs 496.39) |
| eng15 | YUVA420P | 0.2802 (195.47 vs 681.38) | 0.5256 (382.80 vs 742.45) |

- 结论：硬门槛 FAIL（整体 0/8）。等价标量优化到 eng15 仍只有上游 0.28–0.53×，需再削减约 47–72% 耗时。
- 逐流压缩率：QNC2（ref15=eng15 码流相同）在 665 条审计流中 649 条严格小于上游，16 条失败（每候选合计 +80,101 B）：RGBA r11a10 +37 B；YUVA full119 的 13 项 +14,116 B；BearSheet I420 +32,845 B；BearSheet YUVA +33,103 B。整体压缩率仍明显优于上游（如 I420 i420_strat 25 项：QNC2 27,244,649 B vs QOY3 33,749,197 B，小 19.27%）。
- alpha 285/285 通过（含 A=0 隐藏 RGB 保留）；800 行预算已用满（c99ref15 800 counted，余 0）。

### 第 15 轮独立实验格式 EX15（I420-only，私有，不计800行）的关键实测
- 结构：每行先 1bit row fast 头（0=普通块行；1=特殊行：整行复制上一行 / 整行常量）；普通行按 16 样本块；每块 1bit 预测器（LEFT/UP，首行隐含 LEFT）+ 4bit 标签（0=零块；1..8=固定宽度 1..8；9..12=escape 基宽 2/3/4/5；13=sparse（16bit 非零位图+8bit 值）；14=零 run（8bit 计数，>256 分块）；15=escape 基宽 6）；固定宽/escape 用 64bit SWAR gather/unpack，8 样本一批；残差用 SWAR ZigZag；批量位 I/O 用 unsigned __int128 滑窗；CRC32 256表。
- i420_strat 25 项（raw 95,595,682 B）：EX15 完整流 29,708,818 B，比 QOY3 e2e 33,749,197 B 小 11.97%，逐流严格小 24/25（唯一失败 hphoto01：78,012 vs 74,142，+3,870 B）；比 QNC2 combined 27,244,649 B 大 9.04%。
- 筛选吞吐（非最终验收）：EX15 289.20/423.35 MB/s vs QOY3 320.77/467.77（中位比 0.902/0.905；逐轮配对中位 0.827/0.915）。EX15 编码/解码 instr/B = 25.48/14.86，cycles/B = 14.51/9.94；QOY3 = 19.33/17.00 instr/B，12.63/8.96 cyc/B；qn_combined = 84.46/43.66 instr/B。
- 去掉全部 escape/sparse（nosplit）可使编码降到 20.35 instr/B、吞吐超 QOY3（编码 1.111×），但字节 31,036,278 B、逐流仅 14/25，解码 0.947× 仍未过上游。escape/sparse 省 1,327,460 B，但编码 +5.13 instr/B（+25%）。
- rowfast 仅 8.19% 行适用，省 17,009 B 且编/解 −0.36/−0.21 instr/B；long zero 省 416,083 B、解码 −0.56 instr/B。

## 需要你讨论并给出的第 16 轮方案
用户新增硬约束：性能与压缩率要在 C99 参考实现上均优于上游（RGB24 对 QOI RGB，RGBA32 对 QOI RGBA，I420 对 QOY3，YUVA420P 对 QOY4），同时核心 ≤800 行、spec ≤2 页 PDF、KISS、兼容 SIMD/SIMT。
请具体回答：
1. 是否应放弃 QNC2 语法、以 EX15 式“16样本块+固定宽+少量模式+SWAR/批量位I/O”为基础重构正式参考？还是保留 QNC2 的其他路径？在 800 行内同时覆盖 RGB/RGBA/I420/NV12/I422/I444/YUVA 且 alpha 全分辨率、隐藏 RGB 保留，语法最小集应保留哪些模式、哪些应删除/合并？
2. 如何把编码从 EX15 的 25.48 instr/B 压到低于 QOY3 的 19.33 instr/B，同时不能把字节涨回超过上游（尤其 hphoto01 与 BearSheet/透明平坦区）？请对模式估选成本给出具体方案（例如固定块宽选择/双候选比较、删除 sparse/escape 或改为更便宜的异常编码、用位宽直查表、按块跳过等），并估算指令预算。
3. RGB/RGBA 要跑赢 QOI C（RGB 编码 351.79、解码 446.10 MB/s；RGBA 编码 650.28、解码 962.37 MB/s）难度极高。QOI 是逐像素 4 分支结构。请评估“块式/平面式”在 RGB 上是否可能更快；若不能，是否应设计 RGB 专用语法/profile 或其它路线，并说明怎样保持 ≤800 行与 2 页规范。给出可落地的混合策略或明确的折中建议。
4. 逐流压缩率失败项（YUVA 13 项、BearSheet I420/YUVA、RGBA r11a10）应如何在新语法中修复？Alpha/全零隐藏色在 KISS 前提下如何低成本表达？
5. 建议第 16 轮的具体执行计划：应并行做哪些实验（子任务划分）、每个实验的最小验收指标、如何避免再次把预算耗在等价标量微优化上；以及第 16 轮结束时应当形成什么交付物（参考实现/规范草案/基准结果）。

你可以读取本工作树内的相关文件（qoi-next-plan.md、research/qoi-next/c99ref15/qoi_next.h、research/qoi-next/c99ref15/REPORT.md、research/qoi-next/exp15/REPORT.md、research/qoi-next/exp15/ex15.h、research/qoi-next/perf14/REPORT.md、docs/qoi-next-validation-15.md、bin/data/manifest.json 等）来支撑建议。请给出你对可行性的诚实判断：哪条路线最可能在下一轮同时把 4 类布局的 C99 参考性能和压缩率都压过上游；如果单轮无法全部完成，请按优先级排序并给出可量化的阶段目标。