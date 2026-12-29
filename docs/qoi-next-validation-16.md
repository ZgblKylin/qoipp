# QOI Next 第十六轮验证：QNC3 新架构、四布局参考候选与交叉验收

本轮依据用户 2026-12-29 写入 [qoi-next-plan.md](../qoi-next-plan.md) 顶部的 7 条约束与迭代流程，在迭代前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）完成方案讨论与交叉验收；期间放弃 QNC2，转向 EX16→QNC3 新架构（16 样本字节对齐块、宏组打包标签、Offset-Binary、跨行联合 LEFT/UP zero-run、SPARSE/ESCAPE；RGB 使用 `(R−G, G, B−G)` 与 B2R 区域）。本轮定位为**研究/原型轮**：技术证据经独立复核为 **PASS**，但用户约束与硬门槛为 **FAIL**，不能宣称达标。保留 `c99ref15`（QNC2）作稳定历史基线，`c99ref16`（QNC3）标为候选与下一轮唯一演进起点；全部计时均为短筛选，非最终验收。

子报告：[c99ref16](../research/qoi-next/c99ref16/REPORT.md) · [exp16_yuv](../research/qoi-next/exp16_yuv/REPORT.md) · [exp16_rgb](../research/qoi-next/exp16_rgb/REPORT.md) · [exp16_port](../research/qoi-next/exp16_port/REPORT.md) · [wide16](../research/qoi-next/wide16/REPORT.md) · [qnc3-spec16](../research/qoi-next/qnc3-spec16/REPORT.md) · [round16-verify](../research/qoi-next/round16-verify/REPORT.md) · 迭代前/后讨论 [agy](../research/qoi-next/round16/agy/pre_round16_response.md)

## 0. 结论摘要

- **判定分开写**：独立复核 `round16-verify` 的结论为**技术证据 PASS、用户约束/硬门槛 FAIL**；本报告采用同一判定，任何性能或压缩率数字都不构成达标声明。
- **技术证据 PASS**：strict ISO C99 在 x86-64 与 aarch64 零告警编译；QEMU aarch64 功能回环通过；14 个 perf14 manifest 共 762 项、1,162,703,497 B 码流独立复算一致；`wide16` 的 1,139 项数据与 18 个字节负项吻合；规范为 2 页 A4 PDF，独立 Python 解码器 899 个场景 `errors=[]`。
- **用户约束/硬门槛 FAIL**：8 个「布局×编/解」方向中仅 I420 解码（1.137×）与 YUVA 解码（1.532×）吞吐高于上游，其余 6 个方向低于上游（I420 编码 0.731×、YUVA 编码 0.933×、RGB 编/解 0.413×/0.893×、RGBA 编/解 0.526×/0.873×）；相对上一轮 `c99ref15`，I420 总流字节 +6.837%、RGBA +2.907%，不满足帕累托改进；YUVA `full119` 仅 112/119（7 项小超 +14 至 +608 B）；仅实现四布局而非计划中的八布局 + NV12/NV12A；未提供 AVX2/NEON/CUDA 实现或基准。
- **行数口径缺口**：`c99ref16/qoi_next.h` 的 724 counted 是**重度压行口径**（65,726 B、平均行长 84.2 字符、181 行 >120 字符、54 行 >200 字符、最长 346 字符、1,327 个分号）；按 plan 要求的「正常格式化后的纯 C 源码计数」约为 **1,250–1,400 行**，实质超过 800 行预算。`c99ref15` 对照为 36,260 B/800 counted、平均 41.7 字符、仅 4 行 >120 字符、749 个分号。
- **原型 Bug 与字节收益归因**：`exp16_yuv/ex16_yuv.h` 的 `x16_emit16` 在 `w==1 && c∈[2..6]` 时漏写 `w>=3` 与 `cs<best` 判定，误把 2 B 的固定 `w=1` 写成 3–5 B 的 `SPARSE-SMALL`；`c99ref16` 无意间修掉该 Bug，使 `i420_full320` 比原型小 7.58 MB（668,814,077→661,237,201 B）。原型速度与 `c99ref16` 字节可以同时拿回，二者不冲突。
- **下一步（后验收建议）**：第 17 轮优先级为 **P0 性能全面拉过上游 ＞ P1 消灭 YUVA 7 条小超与正常格式化 ≤800 行重构 ＞ P2 收窄相对 QNC2 的 I420/RGBA 字节回退**；坚持四布局，第 18 轮再扩八布局 + NV12；具体优化排序与可测量闸门见 §10。

## 1. 迭代流程与约束提交

- 用户 7 条约束已写入 [qoi-next-plan.md](../qoi-next-plan.md) 顶部 §任务约束（第 5–11 行）：以纯 C99 参考实现为开发核心、`third_party/` 上游为对比基准；每轮在性能-压缩率权衡上取得进步，相对上游与上一轮保持帕累托改进；无需兼容上游但保持 KISS、核心 ≤800 行、spec ≤2 页 PDF；核心目标为性能-压缩率在 C99 参考实现上均优于上游；计划与方向不符时以实际改进方向为准；算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON）；QEMU 仅验证 aarch64 编译运行，不作性能参考。同节「迭代流程与资源」（第 13–17 行）另明确统一数据集 `bin/data/`、允许 Git 与 Agent Team、每轮迭代前后均用 `/agy-headless` 与 `gemini-4-neon-xhigh` 讨论与交叉验收。
- 提交记录：`2d1991e` `docs: record qoi-next iteration constraints and workflow`（2026-12-29 23:33:08 +0800，`qoi-next-plan.md` +18 行）提交上述约束与流程；随后 `4c15dd0` `docs: add fifteenth-round CRC reference, hard performance gate and standard-design experiments`（23:33:22）提交用户此前暂存的第 15 轮资料。本轮开始前工作树干净，HEAD 为 `4c15dd0`。
- 本轮 Timeline 为 `tree-40048afbfdf1b8f5`，任务拆分 `exp-yuv`、`exp-rgb`、`exp-port`、`ref16`（含 `spec16`）、`wide16`（gate16-pre）、`verify16`、`post-consult`、`finalize`。各实现者只写各自目录与 ignored `bin/qoi-next-research/` 构建目录，未执行 `git add`/`commit`/`stage`。
- **迭代前讨论**：23:34–23:44 通过 `/agy-headless` 调用 `gemini-4-neon-xhigh`（conversation `dd145109-6f2b-4d71-88be-d2df95fc1a00`），提示词与响应保存在 [pre_round16_prompt.md](../research/qoi-next/round16/agy/pre_round16_prompt.md)、[pre_round16_response.md](../research/qoi-next/round16/agy/pre_round16_response.md)。
- **迭代后交叉验收**：01:58 发起、02:07 返回（约 8.8 min，conversation `ab386839-98e0-4059-a27d-dc4d649e356b`），提示词与响应保存在 [post_round16_prompt.md](../research/qoi-next/round16/agy/post_round16_prompt.md)、[post_round16_response.md](../research/qoi-next/round16/agy/post_round16_response.md)；其结论与第 17 轮计划见 §10。

## 2. 预讨论与架构方向切换

迭代前讨论基于第 15 轮硬门槛 FAIL 的实测：等价标量工程 `eng15`（1,362 行）整体仍只有上游 0.28–0.53×，QNC2 的逐样本 Rice/gamma、非字节对齐码字、每组双轨估选是结构性瓶颈。`pre_round16_response.md` 给出的核心判断与建议如下。

- **放弃 QNC2 语法**，仅冻结 `c99ref15` 作历史对照；以「统一宏组 + 16 样本字节对齐分量块」构建新格式（暂称 QNC3/EX16）。
- **关键结构**：16 样本块在固定位宽 `w∈[0..8]` 下载荷恒为 `2w` 字节，宏组内块标签打包到整字节头部，从而移除 `unsigned __int128` 跨块位流；残差改用 Offset-Binary（`w≤5` 时可用单次乘法前缀和）；跨行联合 LEFT/UP zero-run 吸收行末短尾；保留 SPARSE1、SPARSE-SMALL、SPARSE8 与精简 ESCAPE 档。
- **几何**：4:2:0 采用 32×2 像素宏组（4Y+U+V，YUVA 加 4A）；4:2:2 为 32×1、4:4:4 为 16×1；RGB24/RGBA32 为 16×1 宏组，颜色做 `(R−G, G, B−G)` 可逆变换，RGBA 的 alpha 默认隐含，必要时写 A 子头；NV12/NV12A 在宏组加载/写回层以 SWAR 拆合 UV。
- **容器与实现**：默认无 CRC（与 QOI/QOY 同口径）、单次紧上界 `malloc`、无 `unsigned __int128`、无 GCC builtin、无文件静态可写表；坚持直通、全分辨率 Alpha，严禁清零隐藏 RGB。
- **RGB 路线**：先做纯局部调色板 B1；若图标逐流不达标，再启用字节对齐的 B2（初始建议仅 2 B 掩码 + QOI 风格短码，cache 仅在 B2 块内更新）。
- **诚实可行性评估**：I420/YUVA 双超 QOY3/QOY4 把握约 80%+，RGB 约 70%，RGBA 最难；讨论稿预计参考实现约 670–710 counted、覆盖八布局 + NV12。

**实际落地与讨论稿的差异**：原型阶段（exp16_yuv、exp16_rgb）充分实现了 EX16 私有格式，用于验证字节与指令可行性；正式参考只落四布局（RGB24/RGBA32/I420/YUVA420P），4:2:2/4:4:4/NV12/NV12A 未实现。RGB 路线实测 B2-mask 仍不足以让 RGBA 148/148，最终由扩展的 B2R 区域（逐像素字节对齐短码、区域内 LONG_RUN/COPY_UP、跨块选择性 cache 刷新）补齐；正式 `c99ref16` 删除了调色板与 RGB escape/B2-mask，只保留 B2R 子模式。讨论稿的「约 700 counted」与「八布局」两项均未兑现，见 §4 与 §8。

## 3. 并行实验

### 3.1 exp16_yuv（I420 / YUVA420P 原型）

EX16 YUV 为私有实验码流：14 B 头（`EX16` + fmt + flags + u32le W/H），32×2 宏组，块 tag 0..15（ZERO、FIXED w=1..8、ESCAPE2/4/3、SPARSE1/SMALL/8/2），跨行联合 LEFT/UP zero-run，短组与 A 子头，行首（gx==0 且非首行）允许取上一行最后一字节的 LEFT raster wrap 基值；无 CRC，单次紧上界 `malloc`。正确性：合成 23 尺寸 × 10 图样 × 2 格式 = 460 例与 6 个负向用例在 O2 与 ASan/UBSan 下 0 失败；真实 67 项（i420_strat 25 + yuva_strat 32 + bear_i420/bear_yuva + new4_i420/new4_yuva）O2 与 ASan/UBSan 回环 0 失败，总流 34,759,292 B。

| manifest | items | EX16 字节 | QOY 字节 | Δ | 严格胜 |
|---|---:|---:|---:|---:|---:|
| i420_strat | 25 | 29,234,170 | 33,749,197 | −13.378% | 25/25 |
| i420_full320 | 320 | 668,814,077 | 782,840,259 | −14.566% | 320/320 |
| yuva_strat | 32 | 3,853,634 | 5,573,189 | −30.854% | 30/32 |
| yuva_full119 | 119 | 22,226,143 | 27,562,904 | −19.362% | 111/119 |
| bear_i420 | 1 | 169,201 | 170,480 | −0.750% | 1/1 |
| bear_yuva | 1 | 221,549 | 228,958 | −3.236% | 1/1 |
| new4_i420 | 4 | 545,502 | 644,203 | −15.321% | 4/4 |
| new4_yuva | 4 | 735,236 | 887,706 | −17.176% | 4/4 |

短筛选性能（CPU9、public 整图 API、3 轮 × 80 ms、20 ms warmup、seed 1607，**非最终验收**）：I420 编/解 **353.9 / 703.1 MB/s**（instr/B 24.11 / 10.74，cyc/B 11.86 / 5.69）对 QOY3 357.6 / 462.0（19.33 / 17.00，11.33 / 9.08），相对 0.979× / 1.467×；YUVA 编/解 **771.6 / 1,609.5 MB/s**（9.42 / 4.54，5.24 / 2.56）对 QOY4 678.1 / 761.4（12.25 / 9.50，6.06 / 5.23），相对 1.138× / 1.979×。相对任务目标：I420 编码 <16.5 instr/B 未达（24.11），I420 解码 <12.0 达成（10.74），YUVA 编 <10.5、解 <7.5 均达成。

消融与失败根因（`i420_strat` / `yuva_strat` 字节）：去掉按代价的预测器双评（oldpred）后编码指令降至 16.59 instr/B，字节回退 +1.84% / +6.48%；去 escape（noesc）降至 16.11，字节回退 +1.93% / +1.09%；去 sparse（nosparse）字节回退 +3.28% / +22.5%；去 SPARSE2 仅 +0.02% / +0.45%，去 ESC3 +0.52% / +0.22%，去 ESC4 +0.594% / +0.24%。YUVA 8 项未过集中在 120×120 reaction 与 256×256 icon，载荷本身不差于 QOY，差距来自 32×2 宏组 4 B 头、A 子头与组级 run 粒度；QOY 的 2×2 块级 run 粒度更细。

原型 `ex16_yuv.h` 为 **1,381 物理行**；按 `c99ref16` 统一计数规则为 **1,345 counted**，排除预处理指令后的代码行为 1,245（lead 复核口径；原型报告自估约 1,302 counted），均远超 800 行预算。该原型存在 §0/§9 所述的 `x16_emit16` Bug。

### 3.2 exp16_rgb（RGB24 / RGBA32 原型）

EX16 RGB 为私有实验码流：13 B 头（`EX16` + nch + LE32 W/H），16×1 宏组，颜色做 `(R−G, G, B−G)` 变换；kind 00 普通组（2 B 头，RGBA 隐含整组 alpha 等于 prev）、kind 01/10 跨行 LEFT/UP zero-run（count 最大 318）、kind 11 的 sub0 RGBA alpha 变化与 sub4 B2R 区域。B2R 区域流使用 QOI 风格字节短码（INDEX/DIFF/LUMA/RUN/FE/FF 与 LONG_RUN/COPY_UP），区域外保留 B1 块；终稿 `ex16rgb_final` 开启 B2R、UP、SPARSE，关闭调色板与 escape，仅对 RGBA sub0 组与区域流逐像素刷新 64 槽 cache。正确性：22 尺寸 × 14 图样 × 2 通道数 = 616 例与负向在 O2/ASan/UBSan 下 0 失败；真实 212 项（`rgb_full59` + `rgba_full148` + `bear_rgba` + `new4_rgba`）O2 与 ASan/UBSan 0 失败，总流 390,832,021 B。

| manifest | items | EX16 RGB 终稿字节 | QOI 字节 | Δ | 严格胜 |
|---|---:|---:|---:|---:|---:|
| rgb_full59 | 59 | 347,514,651 | 445,288,855 | −21.957% | 59/59 |
| rgba_full148 | 148 | 41,635,965 | 54,569,269 | −23.701% | 148/148 |
| bear_rgba | 1 | 264,801 | 287,187 | −7.79% | 1/1 |
| new4_rgba | 4 | 1,416,604 | 2,343,840 | −39.56% | 4/4 |
| rgb_strat | 12 | 52,871,010 | 67,372,146 | −21.52% | 12/12 |
| rgba_strat | 32 | 3,598,127 | 5,891,328 | −38.92% | 32/32 |

方案对照：仅 B1（固定/稀疏/escape 块 + LEFT/UP zero-run + 2/4 色局部调色板）为 RGB 55/59、RGBA 91/148；B2-mask 默认门控为 RGB 58/59、RGBA 101/148，门控关闭为 RGB 59/59、RGBA 110/148；只有 B2R 区域达到 RGB 59/59 且 RGBA 148/148（`bear_rgba` 与 `new4_rgba` 同时全胜）。B2R 全功能比终稿字节更小（RGB 345,082,233、RGBA 41,244,558）但更慢；终稿以约 +0.70%/+0.95% 字节换取速度。

短筛选性能（CPU11、3 轮 × 100 ms、20 ms warmup、seed 1691，**非最终验收**）：同集 QOI 为 RGB 编/解 18.31 / 12.77 instr/B（383.6 / 534.7 MB/s）、RGBA 9.48 / 5.29（934.4 / 1,380.7 MB/s）。B1 为 RGB 33.60 / 16.28 instr/B（284.8 / 638.4 MB/s，0.742× / 1.194×）、RGBA 10.88 / 5.92（858.0 / 1,361.1，0.918× / 0.953×）；终稿 B2R 为 RGB **50.10 / 18.51 instr/B**（161.5 / 510.1 MB/s，0.421× / 0.954×）、RGBA **17.01 / 9.12 instr/B**（504.1 / 1,042.1，0.583× / 0.755×）。仅 B1 的 RGBA 解码 5.92 <6.2 达到任务目标，其余均未达。根因是每个非 run 宏组完整执行双轨编码（先 B1 提取/变换/残差/宽度估计，再拷贝 256 B cache 并逐像素构建 B2R 候选），叠加 LEFT/UP 双预测器与 SPARSE/ESCAPE 试算；关闭 UP 时终稿 RGB 编码可由 50.10 降至 37.88 instr/B（RGBA 17.01→13.25），字节回退约 9.8% / 8.9% 仍 59/59 + 148/148。

原型 `ex16_rgb.h` 为 **1,475 物理行**；按统一计数规则为 **1,439 counted**，排除预处理指令后为 1,273（lead 复核口径；原型报告自估约 1,239 counted），均超 800 行。

### 3.3 exp16_port（CRC 消融、可移植性与 QEMU）

CRC 消融在只读 `exp15/ex15.h` 上仅替换校验内核，保留 4 B 尾以隔离成本。内核微基准（CPU13，300 ms）每**压缩字节**：串行 256 表 CRC32 8.000 instr、8.308 cyc（折算每 raw B 为 2.486 / 2.582）；slicing-by-4 4.000 / 2.718；slicing-by-8 3.375 / 1.828；4-lane SWAR 32-bit 校验和 0.688 / 0.406。端到端 `i420_strat` 25 项短筛选（CPU13、3×40 ms）：原 EX15 相对无 CRC 解码 +2.486 instr/raw B、+2.251 cyc/raw B（占原解码 cycles 的 **25.1%**），吞吐 460.68→593.92 MB/s（+28.9%）；编码 +2.797 instr/raw B、+2.468 cyc/raw B（**18.5%**），吞吐 297.11→368.85 MB/s（+24.1%）。三条 CRC 路径与 zlib 25/25 一致、known vector 与 27 个长度对拍通过；4-lane SWAR 输出不是 CRC 等价，仅通过有限错误模型测试，不能作为 CRC 契约。**建议默认无 CRC**；若产品需要校验，在头 flags 留可选位（默认关），精确 CRC 用 slicing-by-8 或只读 nibble 表，SWAR 仅可作为概率性完整性提示。

可移植性：`EX15` 的 `unsigned __int128` 在 x86-64 与 aarch64 的 `-std=c99 -Wall -Wextra -Wpedantic -Werror` 下各有 6 处 pedantic 错误；用 `-std=gnu99` 可编译且目标文件无 libgcc，但仍非 ISO C99。自写纯 C99、无 `__int128`/builtin/CRC 的 EX16 风格单平面原型（210 counted）在 `gcc 16.2.1` x86-64 与 `aarch64-linux-gnu-gcc 16.2.0` 上严格零告警；反汇编确认未对齐 64-bit 读写为单条指令、`w≤5` 乘法前缀和成立、块热路径无函数调用、无 libgcc。WSL `binfmt_misc` 的 QEMU 为 **10.2.3**：原型 160 个合成平面 + 2 个真实 Y 平面在 x86-64 与 QEMU aarch64 均 0 失败，ASan/UBSan x86-64 0 错误；EX15 另以 192 例 + 3 项真实流在 QEMU 通过。QEMU 仅作功能验证，不作性能参考。

行数预算实测：`ex15.h` 707 counted / 733 physical；去 CRC 为 687 / 714（−20）；`c99ref15` 800 counted，去 CRC 后 773（−27）；u128 位流相关 102 counted 被 21 counted 的 `rd64/wr64 + put16/get16` 替代，净省约 81。原型 210 counted 的组件锚点为共享原语 77、块编解码 44、容器/API 76。建议的 `c99ref16` 预算为 740–790 counted（容器 ~100、SWAR/Offset-Binary ~80–100、块编解码 ~180–220、平面/宏组 ~180–220、RGB/RGBA ~170–200）。正式实现最终以 724 counted 通过现行计数脚本，但该数字依赖压行，见 §4。

## 4. c99ref16 参考实现（QNC3 v1）

`research/qoi-next/c99ref16/qoi_next.h`：SHA-256 **`b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`**，65,726 B，**724 counted**（模块 api/swar/rgb/yuv/container = 33/162/265/213/51），`split('\n')` 计 772 物理行、`wc -l` 为 771（差异为末尾空串）。容器 14 B：`QNC3` + fmt + hflags=0 + u32le W/H；四布局 fmt flags 为 RGB24 `0x00`、RGBA32 `0x24`、I420 `0x01`、YUVA420P `0x15`。无 CRC；编码单次上界 `malloc`（RGB/RGBA 为 `14 + groups×(56/74) + 64`，YUV 为 `14 + raw_n + groups×(12/8) + 64`），解码单次 `malloc raw_n + 32`（32 B 为 RGB SWAR 读取保护）；仅使用 `static const` 表；最大宽高 65535；要求小端宿主。

**线格式要点**：共享残差块（n≤16，字节对齐）以 tag 0..15 表示 ZERO、FIXED w=1..8、SPARSE1、SPARSE-SMALL、SPARSE8、SPARSE2、ESCAPE2/4/3（YUV）或 CONST13（RGB，tag 14/15 拒绝）；残差 `d=s−pred mod 256`，定宽存 `d+2^(w−1)`，位图与位域 LSB-first，短块按 `ceil(n·w/8)` 紧打包。YUV 宏组 32×2：kind 00 普通（4 B 头；YUVA 隐含 A 不变）、01 LEFT zero-run、10 短组、11 仅 YUVA 的 A 变化组（A 子头 am=0..3）；run 跨行合并，最大 286 宏组。RGB/RGBA 宏组 16×1：kind 00 普通（2 B 头，RGBA 隐含 alpha=prev）、01/10 run（最大 318）、11 sub0 alpha 变化与 sub4 B2R 区域（`0x13` + 组数 + 逐像素 op，FC/FD 拒绝）；64 槽 cache 初值 0。编码器对 LEFT/UP 各做完整 plan 取小（平局 LEFT）；RGB 先估共享 pred/apred 再 plan；B2R 仅对非 run 组构建候选（`rqc <= base_cost+1` 时采用），区域在 up-run、B1 组或 255 组时闭合；Left-zero 平铺在区域内吸收。

### 4.1 计行与正常格式化缺口（重要）

现行 `count_lines.py` 口径下 724 ≤ 800，模块分段与独立复核一致；但这是通过压行换来的：**65,726 B / 724 counted、平均行长 84.2 字符、最长 346 字符、181 行 >120 字符、54 行 >200 字符、1,327 个分号（单行最多硬塞 10 条语句）**。`c99ref15/qoi_next.h` 为 36,260 B / 800 counted、平均 41.7 字符、仅 4 行 >120 字符、0 行 >200 字符、749 个分号。按 [qoi-next-plan.md](../qoi-next-plan.md) 第 41 行「按正常格式化后的纯 C 源码计数」要求，当前实现约为 **1,250–1,400 行**，实质超过 800 行预算；后验收将其列为**重要约束缺口**。`round16-verify` 在 02:00 按现行计数规则判约束 3 PASS，本报告按 plan 的正常格式化口径改判 **FAIL**。

### 4.2 编译与正确性

`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 在 x86-64 与本机 `aarch64-linux-gnu-gcc` 上对测试与独立 harness 均零告警；头文件无 `__int128`、`__builtin`、`typeof`、`__attribute__`、`asm`，仅 include `<stddef.h> <stdint.h> <stdlib.h> <string.h>`；仅头实现对象 `.data=0`、`.bss=0`，只读表 `static const`。合成 27 尺寸 × 12 图样 × 4 布局 = **1,296 例**在 O2 与 ASan/UBSan 下 0 失败；负向（截断、尾随、坏 magic/flags/fmt、保留位、非法 tag/位图/SP1 pos/FC 区域 op、随机变异等）0 失败；真实 **762 项** O2 回环 0 失败（总流 **1,162,703,497 B**），ASan/UBSan 抽样 116 项 0 失败（92,166,874 B）。QEMU aarch64 运行 1,296 例与独立 harness 的 quick 集均 0 失败。

### 4.3 压缩率（perf14 public encode，QOY=third_party/qoy.h e2e，QOI=third_party/qoi.h）

| manifest | items | QNC3 B | 基线 B | Δ | 严格胜 | 未过 |
|---|---:|---:|---:|---:|---:|---:|
| i420_strat | 25 | 28,923,970 | 33,749,197 | −14.297% | 25/25 | 0 |
| i420_full320 | 320 | 661,237,201 | 782,840,259 | −15.534% | 320/320 | 0 |
| yuva_strat | 32 | 3,703,203 | 5,573,189 | −33.553% | 30/32 | 2 |
| yuva_full119 | 119 | 21,773,939 | 27,562,904 | −21.003% | 112/119 | 7 |
| bear_i420 | 1 | 169,039 | 170,480 | −0.845% | 1/1 | 0 |
| bear_yuva | 1 | 221,385 | 228,958 | −3.308% | 1/1 | 0 |
| new4_i420 | 4 | 543,596 | 644,203 | −15.617% | 4/4 | 0 |
| new4_yuva | 4 | 732,874 | 887,706 | −17.442% | 4/4 | 0 |
| rgb_strat | 12 | 52,609,167 | 67,372,146 | −21.913% | 12/12 | 0 |
| rgb_full59 | 59 | 346,103,237 | 445,288,855 | −22.274% | 59/59 | 0 |
| rgba_strat | 32 | 3,585,520 | 5,891,328 | −39.139% | 32/32 | 0 |
| rgba_full148 | 148 | 41,422,246 | 54,569,269 | −24.092% | 148/148 | 0 |
| bear_rgba | 1 | 265,089 | 287,187 | −7.695% | 1/1 | 0 |
| new4_rgba | 4 | 1,413,031 | 2,343,840 | −39.713% | 4/4 | 0 |

**YUVA 未过 7 项（`yuva_full119`，QNC3 − QOY4）**：`r10a52` +608、`r10a44` +351、`r10a37` +263、`r10a41` +144、`real_icon_family` +118、`r10a42` +105、`r10a33` +14；`yuva_strat` 未过 2 项为 `real_icon_family` +118、`r10a42` +105。其余 112/119 严格胜出；相比 exp16_yuv 原型（111/119），`r10a31` 翻正，总字节 21,773,939 vs 原型 22,226,143。I420 全部全胜且比原型 668,814,077 小约 7.6 MB，其中部分来自修复 §0/§9 的原型 Bug。

### 4.4 性能（短筛选，**非最终验收**；CPU7，public，3×80 ms，20 ms warmup，seed 1607）

| suite | label | op | MB/s | instr/B | cyc/B | 相对上游吞吐 |
|---|---|---|---:|---:|---:|---:|
| i420_strat | qnc3 | enc | 273.40 | 31.47 | 14.78 | 0.731× |
| i420_strat | qoy_e2e | enc | 373.87 | 19.33 | 10.84 | — |
| i420_strat | qnc3 | dec | 550.98 | 16.27 | 7.31 | 1.137× |
| i420_strat | qoy_e2e | dec | 484.39 | 17.00 | 8.28 | — |
| yuva_strat | qnc3 | enc | 675.93 | 12.12 | 5.87 | 0.933× |
| yuva_strat | qoy_e2e | enc | 724.25 | 12.25 | 5.52 | — |
| yuva_strat | qnc3 | dec | 1,214.84 | 6.81 | 3.20 | 1.532× |
| yuva_strat | qoy_e2e | dec | 793.08 | 9.50 | 5.18 | — |
| rgb_strat | qnc3 | enc | 153.14 | 55.41 | 26.22 | 0.413× |
| rgb_strat | qoi_c | enc | 370.98 | 18.31 | 10.36 | — |
| rgb_strat | qnc3 | dec | 477.79 | 21.22 | 8.43 | 0.893× |
| rgb_strat | qoi_c | dec | 535.19 | 12.77 | 7.60 | — |
| rgba_strat | qnc3 | enc | 455.20 | 18.44 | 8.65 | 0.526× |
| rgba_strat | qoi_c | enc | 865.99 | 9.48 | 4.54 | — |
| rgba_strat | qnc3 | dec | 1,276.54 | 7.79 | 3.18 | 0.873× |
| rgba_strat | qoi_c | dec | 1,463.01 | 5.29 | 2.66 | — |

相对上游：I420 编 0.731× / 解 1.137×；YUVA 编 0.933× / 解 1.532×；RGB 编 0.413× / 解 0.893×；RGBA 编 0.526× / 解 0.873×。YUVA 编 instr/B 12.12 略优于 QOY 的 12.25，I420 解 instr/B 16.27 优于 QOY 的 17.00；其余指令与周期均高于上游。相对 exp16 原型，`c99ref16` 除 RGBA 解码外普遍更慢（I420 编 353.9→273.4 MB/s、YUVA 编 771.6→675.9、YUVA 解 1,609.5→1,214.8；I420 编 24.11→31.47 instr/B、解 10.74→16.27）。根因：YUV 取消原型 `n==16` 特化并对 LEFT/UP 做完整 plan（含 escape 估算）、`up` 二次加载、`qn_width` 条件分支；共享解码未对 `tag==0` 短路，丢失 `w≤5` 单乘法前缀和与 SPARSE1 直接填充；RGB/RGBA 每非 run 组双轨完整编码并拷贝 256 B cache（后验收 §3.1 详列）。

**相对上一轮 `c99ref15`（QNC2）**：字节 I420 `i420_full320` 618,922,107→661,237,201（**+6.837%**）、RGBA `rgba_full148` 40,251,951→41,422,246（**+2.907%**）、RGB `rgb_full59` 373,122,995→346,103,237（−7.242%）、YUVA `yuva_full119` 21,851,087→21,773,939（−0.353%）。吞吐提升约 2.0–8.2×，但为 `c99ref15` gate15 静默窗口与本轮短筛选的**跨条件**相除（verify16：RGB 2.04/4.46×、RGBA 2.77/5.14×、I420 5.31/6.77×、YUVA 8.22/6.03×），仅方向成立。

## 5. QNC3 两页规范与独立解码

`research/qoi-next/qnc3-spec16/` 交付 QNC3 v1 两页规范与独立 Python 解码器。当前哈希：`QNC3-spec.md` **20,913 B**，SHA-256 **`aeddddac7f595792ab18370ff0b969df3370d6583e5b4fb9024c8ed1eac3558a`**；`QNC3-spec.pdf` **515,459 B**、2 页 A4，SHA-256 **`5e0c58d7bd6728c248964f2acc6bf4d98b1b7e812b9315fc3e909be14962fd24`**；`QNC3-spec.print.html` 27,232 B、`51fbf541…`；`BUILD_INFO.json` 659 B、`b2f5aab3…`；`validation.json` 4,105 B、`6d92a563…`；`REPORT.md` 16,028 B、`6b32c0a8…`。

**修订说明**：`round16-verify` 在 01:33–02:00 审计时规范为 md `8930bb44…e1280`、PDF `8e63dfe7…1c25e`（511,683 B），该 PDF 哈希**不是本轮最终哈希**。verify16 指出 §1 容器错误优先级存在文字歧义：规范字面「`size<14`→TRUNCATED」，而 C 与 Python 实际在 4≤size≤13 且 magic 错误时返回 `ERR_MAGIC`。spec16 随后仅修订 §1 这一优先级措辞（`size<4`→TRUNCATED；`size≥4` 先验 magic，含 4≤size≤13；magic 正确后才 `size<14`→TRUNCATED；随后 hflags/fmt 等），新增 6 条头优先级手写非法流交叉，并重新生成 HTML/PDF/BUILD_INFO/validation；修订后仍为 2 页 A4，上述新哈希为最终值。`round16-verify/REPORT.md` 中保留的旧哈希是审计时点记录，应以 spec16 当前交付为准；`qnc3-spec16/REPORT.md` 已在修订后更新为新哈希。

规范覆盖：容器与四布局 raw 布局、共享残差块全部 tag 的真实语义（YUV 的 13/14/15 为 ESCAPE2/4/3；RGB/RGBA 的 tag13 为 CONST、14/15 拒绝）、YUV 32×2 与 RGB/RGBA 16×1 宏组的全部 token/子类/位域、跨行 run、A 子头 am=0..3 与边界宽容、B2R 全部 op、cache 初值与更新、严格校验与错误码，并区分解码规则 D 与 §6 E 编码器选择。独立 Python 解码器仅按规范编写：**826 条参考编码流**（RGB24 196、RGBA32 245、I420 162、YUVA420P 223）逐字节匹配 raw，**24 条合法手写流**与参考 C 解码器逐字节一致，**49 条非法手写流**错误码与参考 C 一致，合计 **899 个场景，`errors=[]`**。覆盖 tags 0..15/0..13、YUV/RGB kind 0..3、RGB sub 0/4、A 子头 am=0..3（含 k=0/1/2）、四种 run 方向与 ext、短组组合、B2R 六类 op、pred/apred LEFT/UP。

规范起草者同时记录 3 处注释/实现不一致与 1 处仅编码器的代价估计偏差，均未修改 `c99ref16`：cache 在游程中仅记最后一个 `prev`；`am=3` 因 bits6..7 被纳入 mask 变量而接受 k=0 的过接受边界；`reserved fields fail` 注释过强（列出实际需容忍位）；B2R 打开区域时 `rqc=rqlen+2` 少算挂起 RUN 的 1 B（只影响编码器选择）。未发现导致合法流解码不一致的 bug。

## 6. 宽数据集 `bin/data` 验证（wide16）

`wide16` 生成 6 个布局清单（i420 400、rgb24 292、rgba32 157、yuva420p 157、nv12 118、nv12a 15），共 **1,139 raw / 6,972,106,253 B**（`alpha` 65 项 / 72,645,829 B 不在本次范围；`bin/data` 总计 474 items / 1,204 raw / 7,044,752,082 B）。文件存在、大小、SHA-256、布局字节公式、路径规则、item 元数据一致性、重复 `(item,layout)` 冲突全部 0 错误；7 对重复内容（`r9a13`–`r9a19` 的 i420/nv12 同为常量色度）为数据集已记录去重组。每个 item 由 EX16 原型（YUV=`ex16`，RGB=`ex16rgb_final`）与上游（`qoi_c`/`qoy_e2e`）各做一次 encode→decode 逐字节回环，**1,139 × 2 = 2,278 次 codec 回环 0 失败**；NV12/NV12A 的 133 项布局转换可逆性全部通过。

| 布局 | items | raw B | EX16 总流 B | 上游总流 B | Δ | 胜/平/负 | 回环失败 |
|---|---:|---:|---:|---:|---:|---|---:|
| i420 | 400 | 2,197,916,237 | 691,785,591 | 808,374,815 | −14.423% | 396/0/4 | 0 |
| rgb24 | 292 | 3,313,719,636 | 928,527,488 | 1,185,624,122 | −21.684% | 289/0/3 | 0 |
| rgba32 | 157 | 489,964,980 | 70,221,808 | 89,498,784 | −21.539% | 157/0/0 | 0 |
| yuva420p | 157 | 306,238,072 | 37,858,588 | 44,247,267 | −14.439% | 149/0/8 | 0 |
| nv12* | 118 | 647,168,588 | 184,093,901 | 221,319,434 | −16.820% | 116/0/2 | 0 |
| nv12a* | 15 | 17,098,740 | 803,998 | 1,291,191 | −37.732% | 14/0/1 | 0 |
| **合计** | **1,139** | **6,972,106,253** | **1,913,291,374** | **2,350,355,613** | **−18.596%** | **1,121/0/18** | **0** |

* NV12/NV12A 为转换到 I420/YUVA420P 后的**语义口径**：runner 在编码前将 NV12 拆为 I420（NV12A 另复制 alpha 平面），解码后回转再与原始 raw 比较；EX16 原型不支持原生 NV12/NV12A 流，本结果不是原生 NV12 压缩率。

18 个字节负项（EX16 流字节 > 上游，非正确性失败）：rgb24 3 项（`real_icon_answer` +23、`real_icon_family` +11、`real_icon_ignore` +1）；i420 4 项（`r14n07` +4,825、`syn_icon_antialiased` +3,333、`r11a02` +374、`real_icon_family` +246）；yuva420p 8 项（`r10a52` +637、`r10a44` +387、`r10a37` +299、`r10a41` +179、`r10a42` +126、`real_icon_family` +118、`r10a33` +58、`r10a31` +1）；nv12* 2 项（`syn_icon_antialiased` +3,333、`real_icon_family` +246）；nv12a* 1 项（`real_icon_family` +118）。这些是 EX16 原型结果；`c99ref16` 已修掉原型 Bug，YUVA `full119` 的负项降为 7 项，I420 full320 比原型小 7.58 MB。相对 perf14 固定集并集的 wide-only 新增项：i420 71/75 胜、rgb24 230/233、rgba32 8/8、yuva420p 33/33；NV12/NV12A 无固定集基线，分别 116/118、14/15。

独立重算：用 wide 全量结果按 perf14 固定集 id 过滤，14 个固定集（含 i420_full320 320/320 668,814,077 vs 782,840,259、rgba_full148 148/148 41,635,965 vs 54,569,269、rgb_full59 59/59 347,514,651 vs 445,288,855、yuva_full119 111/119 22,226,143 vs 27,562,904）的总量、胜平负数与 `sha256_of_sizes` 与 exp16 原型记录全部一致（`all_match=true`）。非最终短筛选（CPU5、3×50 ms）i420 编/解 23.80/10.25 instr/B、yuva 8.48/3.90、rgb 59.39/19.39、rgba 20.37/9.25，吞吐波动大，不作为验收结论。

## 7. 独立复核（verify16）

`round16-verify` 在 01:33–02:00 使用自写计数、编译与 harness，不依赖实现者脚本：

- **身份与编译**：`qoi_next.h` SHA 与 724 counted（模块 33/162/265/213/51）独立确认；自写 `count_verify.py` 一致；x86-64 与 aarch64 严格 C99 均 exit 0、stderr 0 B；无禁用物；仅头实现对象 `.data=0/.bss=0`，只读表；QEMU 10.2.3 实际运行 1,296 例 0 失败，自写 harness quick 集 720 回环 + 11,253 负向 + 35,250 fuzz + 13 容忍流 0 失败（仅功能验证）。
- **正确性**：自写 harness 4 布局 × 46 尺寸 × 12 图样 = **2,208 例**（含 A=0 隐藏非零 RGB/YUV、长 run、奇宽高、65535 边界、行对常量等）O2 与 ASan/UBSan 全部通过；**11,253 例**负向全部按预期拒绝且输出保持空/描述符全零；**35,250 次**变异 fuzz 无崩溃、无泄漏、无 UB；13 条非最小编码容忍流与独立 Python 解码器一致。实现者证据（1,296 合成、762 真实 1,162,703,497 B、116 SAN 92,166,874 B）与复核一致。
- **字节与计时重算**：独立构建插件重跑 14 个 manifest / 762 项，QNC3 总流 1,162,703,497 B、上游 1,427,409,521 B，逐项/逐 manifest 与实现者一致，0 issue；manifest 762 行 raw 存在性/大小/公式/SHA 0 错误；上游四个锚点与 round15 一致；从 raw_samples 重算的 median MB/s、instr/B、cyc/B 与实现者一致。复核者 CPU10 独立短筛选方向一致且 `instr/B` 逐位相同（I420 编/解 31.47/16.27、YUVA 12.12/6.81、RGB 55.41/21.22、RGBA 18.44/7.79），吞吐非最终。
- **原型/宽集/端口/规范**：exp16_yuv 与 exp16_rgb 的 strat 集重编插件实跑字节逐字节一致，full 集由 per-item JSON 独立重算；wide16 由 6 个原始结果 TSV 全量重算（1,139 项、−18.596%、1,121/0/18，0 failures），14 固定集 14/14 一致，另抽 24 条 raw SHA 全过；exp16_port 的 CRC 数字、严格编译、QEMU 与反汇编审计一致；规范页数/文本/哈希与独立解码交叉的 240 条编码流 + 13 条容忍流、18,892 例 C-vs-Python 差分一致。

**发现的问题**：P1 性能 6/8 方向低于上游；P1 相对 `c99ref15` 的 I420 +6.837%、RGBA +2.907% 不满足帕累托；P1 仅四布局；P2 `c99ref16/REPORT.md` 的「未做独立解码器交叉验证与 fuzz」表述在 spec16/verify16 后过时（lead 已更新其 §6 指向 spec16 与 verify16）；P3 规范错误码优先级歧义（spec16 已修订）；P3 物理行口径（772 vs wc 771）；P3 工作区 4 处残留文件（lead 已清理）；P3 RGB n=16 的 `qn_store_group` 以 4×`qn_st32` 写回，末组在 raw 末尾之后多写 1 字节 0，落在解码分配的 `raw+32` guard 内，当前 API 无影响，但未来若提供调用方缓冲区解码接口需去掉该依赖。verify16 还记录了 `am=3 k=0` 过接受与 B2R 代价偏差（仅 E），均非合法流解码缺陷。

**限制**：verify16 未重跑 `c99ref15` 的 646 实流与性能（基线取自其 REPORT 与 validation-15）；未重跑 wide16 的 4 分钟全量 runner（仅重算结果）；未全量复核 6.97 GB raw SHA（抽 24 条）；未运行 spec16 的 crosscheck 脚本（用自写交叉替代）；未做 SIMD/CUDA 或非 GCC/非小端平台验证；未做形式化证明。

## 8. 用户 7 条约束审计

| # | 约束 | 第 16 轮现状 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | x86-64/aarch64 严格 C99 零告警、无 u128/builtin/可写静态；上游插件同台锚点一致；QEMU 功能验证通过 | **PASS** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | 相对上游 8 个方向仅 2 个吞吐更高；相对 `c99ref15`，I420 字节 +6.837%、RGBA +2.907%（吞吐提升数倍），不满足帕累托 | **FAIL** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | spec 2 页 A4、格式较 QNC2 简化；现行 `count_lines.py` 为 724 counted，但按 plan「正常格式化后的纯 C 源码计数」约 1,250–1,400 行，实质超 800 | **FAIL**（spec 页数 PASS） |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 压缩率四布局总量均优于上游，但 YUVA 7 项逐流未过；性能仅 I420/YUVA 解码 2/8 方向高于上游，其余 6/8 低于上游 | **FAIL** |
| 5 | 计划与方向不符时以实际改进方向为准；文档为初始参考 | QNC2→QNC3 的转向有预讨论与 PLAN 记录；本轮 PLAN 的「八布局 + NV12」目标未达成，仅四布局 | 方向记录 **PASS**；范围 **FAIL** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 字节对齐 16 样本块/宏组/SWAR 在结构上对 SIMD/SIMT 友好，但本轮无 AVX2/NEON/CUDA 实现或基准 | **未验证** |
| 7 | 无 ARM 设备时可用 QEMU 验证 aarch64 编译运行，不作性能参考 | QEMU 10.2.3 仅跑功能回环（1,296 例与独立 harness），未用于性能 | **PASS** |

- **布局缺口**：计划/ref16 目标为八布局 + NV12；`c99ref16` 实际仅 RGB24/RGBA32/I420/YUVA420P（fmt flags 仅 0x00/0x24/0x01/0x15），I422/YUVA422P/I444/YUVA444P/NV12/NV12A 未实现，其余 fmt 返回 `ERR_FLAGS`。wide16 的 NV12/NV12A 只是原型侧转换到 I420/YUVA420P 的语义比较。
- **行数重审**：verify16 按现行计数规则曾判约束 3 PASS；后验收发现压行事实后，本报告按 plan 的正常格式化口径改判 FAIL。若下一轮保留当前实现而不重构，将同时违反性能与行数两项硬约束。

## 9. 限制与风险

1. **计时非最终**：`c99ref16` 为 CPU7、3×80 ms；exp16_yuv 为 CPU9、3×80 ms；exp16_rgb 为 CPU11、3×100 ms；exp16_port 为 CPU13、3×40 ms；wide16 为 CPU5、3×50 ms；verify16 为 CPU10、3×80 ms。均无锁频、无静默窗口、无 95% CI，不能作为 gate16 最终结论。相对 `c99ref15` 的 2.0–8.2× 吞吐是跨条件对比，仅方向成立。
2. **压缩率与帕累托**：I420 +6.837%、RGBA +2.907% 相对 QNC2 回退；YUVA 7 项小超；`bear_i420` 余量仅 −0.845%（169,039 vs 170,480），后续任何字节回退都需监控。
3. **性能缺口**：6/8 方向低于上游；RGB 编码 0.413×、RGBA 编码 0.526× 最差；`c99ref16` 比原型慢的主因见 §4.4。后验收要求第 17 轮先过指令闸门再进静默窗口；未过闸门前不排 PDF、不跑长静默计时。
4. **行数实质超预算**：724 counted 依赖压行；正常格式化约 1,250–1,400 行。这是本轮最重要的约束缺口，必须通过合并短尾/16 样本路径、统一块规划与发射、删除冗余 helper 等重构解决，而不是继续压行。
5. **原型 Bug**：`exp16_yuv/ex16_yuv.h` 的 `x16_emit16` 在 `w==1 && c∈[2..6]` 时漏判 `w>=3` 与 `cs<best`，误写 3–5 B `SPARSE-SMALL` 而非 2 B 固定 `w=1`（单 `r8photo23` 多写约 125 KB）；`c99ref16` 无意修复，故 I420 full320 比原型小约 7.58 MB、`r10a31` 翻正。原型的速度与 `c99ref16` 的字节可同时拿回，不是速度-字节取舍。
6. **原型规模**：`ex16_yuv.h` 1,381 物理行（1,345 counted；不含预处理指令 1,245；报告自估约 1,302）；`ex16_rgb.h` 1,475 物理行（1,439 counted；不含预处理指令 1,273；报告自估约 1,239）。原型的实验开关/计数器未收敛，不能作为 800 行证据。
7. **格式与平台**：仅四布局；无 CRC；小端 SWAR 假设；最大宽高 65535；B2R 不支持 `0xFC`/`0xFD`（LONG_RUN/COPY_UP 在 c99ref16 中拒绝）；RGB tag 14/15 拒绝；短块末字节未用高位不强制为 0；仅 GCC x86-64/aarch64 小端验证，未测 Clang/MSVC/32 位/big-endian。
8. **接口与安全边界**：解码输出分配 `raw_n + 32`，RGB n=16 写回多写 1 字节依赖该 guard（内部 API 安全，调用方缓冲接口需修正）；`am=3 k=0` 过接受、B2R 代价估计少算 1 B 挂起 RUN 已记录，下一轮需同步收紧/修复；没有对 `c99ref16` 做形式化证明，独立解码交叉为合成/定向用例（899 场景），不是穷举。
9. **验证范围**：wide16 验证的是 EX16 原型而非 `c99ref16`；`bin/data` 的 rgb24 透明语义随 provenance 不同（round6/7/8/alpha9-round3 为合成到 RGB(32,36,43) 的诊断图，round9-alpha 丢弃 alpha，round9-video 为视频帧，round8-ui-control 为不透明 UI），仅声明逐字节无损回环；verify16 未全量复核 6.97 GB raw SHA。
10. **SIMD/SIMT 缺失**：本轮没有任何 AVX2/NEON/CUDA 实现、基准或字节等价验证；格式设计虽然为字节对齐，但 YUV 行首 raster wrap、跨行 run 与 RGB 全局 cache 仍是 SIMT 的潜在阻塞点，需在第 17 轮以最小证据与消融说明。

## 10. 后验收结论与第 17 轮计划

`post_round16_response.md` 认可本轮作为「研究/原型轮」的定性，同意不宣称达标、保留 `c99ref15` 作稳定对照、将 `c99ref16` 标为非达标候选/第 17 轮唯一演进起点；同时指出前序复核未点破的三处关键问题：① 724 counted 是压行口径，正常格式化约 1,250–1,400 行，实质超预算；② `c99ref16` I420 比原型小 7.58 MB 源于原型 `x16_emit16` Bug，不是速度换字节；③ 相对 `c99ref15` 的 2.0–8.2× 吞吐是跨条件对比，仅方向成立，同时指出 `c99ref16/REPORT.md` 的独立交叉表述与 `qnc3-spec16/REPORT.md`、`round16-verify/REPORT.md` 的旧哈希需要同步（lead 已更新 `c99ref16/REPORT.md`；spec16 已重出规范并更新 REPORT；`round16-verify/REPORT.md` 保留审计时点的旧哈希记录）。

### 10.1 优先级与目标

- **P0 性能全面拉过上游 ＞ P1 消灭 YUVA 7 条小超与正常格式化 ≤800 重构 ＞ P2 收窄相对 QNC2 的 I420/RGBA 字节回退**。核心约束要求 C99 参考在性能与压缩率上均优于上游，当前 8 个方向仅 2 个过上游是致命短板；若为追 QNC2 的 618.9M 极限压缩率而重引入 Rice/变长码，会直接毁掉新架构的性能根基。但 I420 +6.84% 超出「很低程度回退」的舒适区，必须用不毁速度的块内结构压低到 **≤+3.0%**；RGBA +2.91% 有高把握压回 **≤0.0%**。
- **现实性**：第 17 轮内同时满足「8/8 性能双超上游 + 相对 QNC2 四布局零回退 + 正常格式化 ≤800 行 + 2 页 PDF」**不现实**。最硬的瓶颈是 RGB24 编码过 QOI C（18.31 instr/B / 371 MB/s）：`c99ref16` 的 B1 块 + B2R 区域每组双算（55.41 instr/B ≈ 3.0× QOI），即便单轨门控后 RGB 编码仍在 0.95–1.10× QOI 边缘；正常格式化 ≤800 行也需要砍冗余并重构。
- **建议取舍**：第 17 轮**只保四布局**，接受 I420 相对 QNC2 保留 **≤+3.0%** 的极低回退，全力换取 **I420/YUVA 4/4 + RGB/RGBA 解码 2/2 + RGBA 编码 1/1 稳超上游，RGB 编码冲 ≥1.00×（底线 ≥0.95×）**，并相对 `c99ref16` 实现全项严格帕累托改进（更小、更快、正常格式化 ≤800）。第 18 轮再扩八布局 + NV12。

### 10.2 优化排序（按 `Δinstr/B ÷ Δcounted行` 降序，基于正常格式化口径）

| 排序 | 目标与手段 | 预计收益（instr/B） | 字节影响 | 正常行数增量 |
|---|---|---:|---:|---:|
| 1（P0） | RGB/RGBA 改为**单轨门控 + 消除 256 B cache 拷贝**：区域外先算 B1，仅当 `base_cost > 22/24 B` 才试探 B2R（照片 85%+ 块跳过）；区域内原地更新 cache（≤16 项局部 undo 日志），本组 B2R 代价 ≤20 B 时直接提交、跳过 B1；`qn_region_build` 用 `uint32_t` 像素比对替代 4 字节比较 | RGB 编 −24 至 −30；RGBA 编 −6.5 至 −8.0 | +0.2% 至 +0.5% | +15 至 +25 |
| 2（P0） | RGB **单预测器预筛**：用组内 4 个采样像素（0/5/10/15）的 `|cur−left|` 与 `|cur−up|` 绝对差和预判，仅 UP 更优或接近时才提取/变换 UP 行；精简 `qn_tr4` RGB 抽取展开 | RGB 编 −6 至 −8；RGBA 编 −1.5 至 −2.2 | +0.3% 至 +0.6% | +12 至 +16 |
| 3（P0） | YUV **预测器剪枝 + Escape 剪枝 + 单乘计数**：`w_L==1` 直接选 LEFT；`|w_L−w_U|≥2` 直接取小不双评；`count_msb2` 合并双字为 1 次乘法；按 `w` 限 1–2 次 escape；`n==16` 快路径、消 `up` 二次 load、128 B `wtab` | I420 编 −14 至 −16；YUVA 编 −3.5 至 −4.5 | +0.1% 至 +0.3% | +20 至 +28 |
| 4（P0） | **共享解码快路径**：`tag==0` 直接填 `prev*ONE` 或拷 `up`；`n==16 && w≤5` 恢复 `negvec[6]` 单乘法前缀和；`qn_put_px` 批量写 `uint32_t` 且行内免回绕判断 | I420 解 −5.5 至 −6.5；YUVA 解 −2.0 至 −2.5；RGB 解 −6.0 至 −8.0；RGBA 解 −2.0 至 −2.8 | 0 | +25 至 +32 |

压缩率定向修复（按 `(Δbytes, Δinstr/B, Δ正常行)` 排序）：① 用 **8+8 半宽固定块 HALF_FIXED** 替换低收益 SPARSE2（消融显示无 SPARSE2 对 I420 仅差 +0.02%），复用现有 `pack8/unpack8` 与 `w≤5` 乘法前缀和，预计 I420 再省 2.5%–4.0%（把对 QNC2 差距压到 ≤+3–4%）；② **YUV 稀疏组头 + A 子头 k=1 压 1 B**，专治 `r10a52/r10a44/r10a37/r10a41/real_icon_family/r10a42/r10a33` 的固定头税（合计可覆盖 1.6 KB），冲击 YUVA 119/119；③ 修 **B2R 挂起 RUN 代价 1 B 偏差**，并视字节余量选择性恢复区域 `COPY_UP` 或让 HALF_FIXED 在 RGBA 共享，收口 RGBA 至 ≤QNC2；④ **不做** 2×2 块级微语法、B2R 下局部调色板、Rice/gamma。

### 10.3 第 17 轮可测量验收闸门（来自 post `§7`）

**A. 必达指标**：

- **代码规模与规范卫生（硬闸门）**：经标准格式约束（单语句单行、>120 字符行 ≤10、无 >140 字符压行、分号 ≤850）后 `count_lines.py` **≤800 counted**（目标 ≤750）；x86-64 与 aarch64 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 0 告警、无 `__int128`/builtin/可写静态；QEMU aarch64 全量功能回环 0 失败；无未跟踪残留；修复 `am=3 k=0` 过接受与 RGB 末组越界写依赖。
- **压缩率（硬闸门，perf14 14 manifests + wide16 四布局 1,006 项）**：相对上游 `i420_full320` 320/320、`yuva_full119` 119/119（7 条全消灭）、`rgb_full59` 59/59、`rgba_full148` 148/148、`bear_*` 3/3、`new4_*` 12/12；`bin/data` 四布局全量回环 0 失败且胜率 ≥99.0%；相对 `c99ref16` 四布局总量全部严格更小；相对 `c99ref15`（QNC2）RGBA ≤0.0%（≤40.25 MB）、RGB ≤−7.0%、YUVA ≤−1.5%、I420 ≤+3.0%（≤637.5 MB）。
- **性能（两阶段硬闸门）**：Stage 1 短筛 `instr/B` 准入（未过不进静默计时、不排 PDF）：I420 编 ≤16.5 / 解 ≤11.0；YUVA 编 ≤9.0 / 解 ≤4.8；RGB 编 ≤19.0 / 解 ≤13.0；RGBA 编 ≤9.5 / 解 ≤5.5。Stage 2 静默窗口 `gate17`（CPU 独占绑定、同台配对 `third_party` + `c99ref15` + `c99ref16`，含 95% CI）：I420 编/解 ≥1.10× / ≥1.45× QOY3；YUVA 编/解 ≥1.15× / ≥1.80× QOY4；RGBA 编/解 ≥1.00× / ≥1.05× QOI；RGB 解码 ≥1.15× QOI、RGB 编码 ≥0.95× QOI（冲刺 ≥1.05× 达成 8/8 双超）。
- **规范与 SIMD/SIMT**：`QNC3 v2` 2 页 A4 PDF（三路页数=2；MD/HTML/PDF/BUILD_INFO/REPORT 哈希闭环）；独立 Python 解码器全覆盖交叉 + ≥10,000 次差分 fuzz 0 差异；`simd17` 独立目录（不占 800 行参考预算）提供约 150 行 AVX2+NEON 16 样本块核，证明与 `c99ref17` 逐字节等价且 AVX2 解码相对标量参考获得实质加速（目标 ≥2.0×）；CUDA SIMT/Tile 切分说明：点破 YUV 行首 `yr0[-1]` 跨行 wrap + 跨行 run 与 RGB 全局 `cache` 两处阻塞，做行首 LEFT 固定 0 的字节消融（预计 <0.05%），并在 14 B 头 `hflags` 定义条带/Tile 独立复位位（如每 64 行复位 `prev/cache/run`），形成 ≤1 页映射说明。

**B. 必须的独立复核（verify17）**：独立检查格式化规范（行宽分布、分号数、重格式化后行数）并重算 `count_lines.py`；独立构建重跑 14 manifest 字节、静默窗口 `raw_samples.csv` 重算、`c99ref15/16/17` 同台回归；独立 O2 + ASan/UBSan + QEMU aarch64（合成、隐藏 RGB、负向、fuzz）与独立 Python 解码差分；独立核验 PDF 页数/文本/哈希闭环及 `simd17` AVX2/NEON 对拍结果。

**C. 明确「不做」**：不做 I422/I444/YUVA422P/YUVA444P/NV12/NV12A 原生实现（推迟到第 18 轮）；不做 QNC2/`eng15` 任何维护，不另起 >800 行的工程超集；不做默认 CRC、2×2 微语法、局部调色板、Rice/变长位流、流式/多线程 API；不在 Stage 1 `instr/B` 闸门过关前撰写 2 页 PDF 或跑长静默窗口。

## 11. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-16.md](qoi-next-validation-16.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 第 16 轮索引/摘要。
- [round16/PLAN.md](../research/qoi-next/round16/PLAN.md) 与 `round16/agy/` 的迭代前/后提示词、响应、日志与 result JSON（conversation `dd145109…`、`ab386839…`）。
- [c99ref16/REPORT.md](../research/qoi-next/c99ref16/REPORT.md) 与 `qoi_next.h`（SHA `b4ceaba4…f88f`，65,726 B）及 tests/results；[qnc3-spec16/REPORT.md](../research/qoi-next/qnc3-spec16/REPORT.md) 与规范 MD/HTML/PDF、`qnc3_decode.py`、`crosscheck_ref.py`、`crosscheck_results.json`、`validation.json`。
- [exp16_yuv/REPORT.md](../research/qoi-next/exp16_yuv/REPORT.md)、[exp16_rgb/REPORT.md](../research/qoi-next/exp16_rgb/REPORT.md)、[exp16_port/REPORT.md](../research/qoi-next/exp16_port/REPORT.md)、[wide16/REPORT.md](../research/qoi-next/wide16/REPORT.md)、[round16-verify/REPORT.md](../research/qoi-next/round16-verify/REPORT.md) 及各自源码、脚本与 results。

**关键证据**

- `c99ref16`：14 manifests / 762 items 的 `results/verify_*.json`、`bytes_summary.json`、`real_bytes.csv`、`results/timing_*.json`；独立复核 `round16-verify/bytes_recompute.json`、`my_timing.json`、`verify_qnc3.c`、`line_count_verify.txt`、`FILES.sha256`。
- 规范：MD `aeddddac…`、PDF `5e0c58d7…`（2 页 A4，515,459 B）、HTML `51fbf541…`、BUILD_INFO `b2f5aab3…`、validation `6d92a563…`、REPORT `6b32c0a8…`；交叉 `crosscheck_results.json`（899 场景，`errors=[]`）。
- 原型/宽集/端口：`exp16_yuv/results/verify_*.json`、`results/mode_counts_*.json`、`timing_*_screen16.json`；`exp16_rgb/results/bytes_final2.json`、`timing_screen4.json`；`exp16_port/results/crc_ablation_summary.json`、`portability.log`、`portability_runs/`；`wide16/results/wide_summary.json`、`results/raw/verify_*.tsv`、`recompute_exp16.json`。
- 大型构建物、原始流与计时样本在 ignored `bin/qoi-next-research/build-exp16-*/`、`build-ref16/`、`build-spec16/`、`build-verify16/` 等目录，不纳入版本控制。

**复现（WSL，工作树根目录）**

```sh
bash research/qoi-next/c99ref16/build.sh    # 严格编译 + 合成 + perf14 插件/驱动
bash research/qoi-next/c99ref16/check.sh    # ASan/UBSan 合成 + 真实抽样回环
python3 -B research/qoi-next/c99ref16/count_lines.py --functions
python3 -B research/qoi-next/c99ref16/bench.py verify research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat
python3 -B research/qoi-next/c99ref16/bench.py time research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat 3 80 20
python3 -B research/qoi-next/c99ref16/summarize.py
python3 -B research/qoi-next/qnc3-spec16/crosscheck_ref.py
bash research/qoi-next/wide16/run_all.sh
bash research/qoi-next/exp16_yuv/check.sh
bash research/qoi-next/exp16_rgb/check_final.sh
bash research/qoi-next/exp16_port/portability.sh
bash research/qoi-next/round16-verify/step2_harness.sh
bash research/qoi-next/round16-verify/step5_all_verify.sh
```

规范 PDF 需 Windows Chrome（本机 WSL Chromium 缺中文字体），交付哈希以当前 `BUILD_INFO.json`/`validation.json` 为准。

## 12. Git 状态

- 本轮已按用户授权提交：**`a3ec920`** `docs: add sixteenth-round QNC3 prototype, four-layout reference and cross-acceptance`（308 files changed, 74,274 insertions(+), 2 deletions(-)）。提交内容：本报告、`research/qoi-next/README.md` 第 16 轮索引更新，以及 `research/qoi-next/{round16,exp16_yuv,exp16_rgb,exp16_port,wide16,c99ref16,qnc3-spec16,round16-verify}` 八个目录。
- 提交后工作树干净（`git status --porcelain` 为空）；小型构建物、原始流与计时样本留在 ignored `bin/qoi-next-research/build-exp16-*/`、`build-ref16/`、`build-spec16/`、`build-verify16/` 等目录，不纳入版本控制。
- 约束与流程提交：`2d1991e`；此前用户暂存的第 15 轮资料提交：`4c15dd0`；本轮基线 HEAD 为 `4c15dd0`。未使用 `git add -f`、未改写历史、未删除或修改 `bin/data/`。
