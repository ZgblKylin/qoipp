# fastpath15 REPORT：简单数据低成本路径覆盖率/预算与 bit I/O × packed Rice 2×2 消融

- 树/任务：timeline tree-21b19fe07dab03c8，fastpath15，共享 task-85。工作树 feat-qoi-next，基线 15b9eee。
- 写入范围：仅 research/qoi-next/fastpath15/ 与 ignored bin/qoi-next-research/build-fastpath15/；未改正式参考/规范/eng15 目录；未改用户已暂存 research/qoi-next/bench-rounds/；未 git add/commit/stage。
- 口径：A 部分为**静态覆盖与操作预算统计**（C 参考语义重放扫描器，无码流输出；规则一致性逐块核对），B 部分与检测微基准为**筛选计时**：CPU8 pin（按 lead 协调的筛选窗口；预注册原计划写 CPU6，实际执行与 raw CSV 均为 CPU8；正式验收仍只用 CPU6 静默窗口）、给定 rounds/样本数、WSL 非独占、未锁频；不进入 gate15 最终验收结论，正式门槛结论只看 gate15 由 lead 静默 GO 的最终计时。所有“B/s、SHA、计数”均为本环境实际运行/读取结果。
- 参考选择：c99ref14/qoi_next.h（799 计行八布局正式候选）。所有变体与规则都要求**输出位流与参考逐字节一致**，不改变参考选择、不新增操作码、不改语法。

## 0 结论摘要

- **预注册**：判定规则、平手/优先级、状态/边界口径在测量前冻结，PREREGISTRATION.md SHA-256 = `b829f3b313163628a438b9dbc723f2a5ac7a21cd833f3e30fd731bacf4fc8f47`（2026-12-28T19:39:00Z）。
- **规则正确性**：在旧四布局全部被扫描的残差/组上，C4 低宽度规则 vs 参考 qn_plan、C2-Y UP 块确定性规则、packed 估长表 vs 参考 qn_plan 的 **不一致均为 0**（覆盖 204,457,025 + 个 plan 调用、3,680,817,831 个 YUV 残差迭代；所有 plan 调用都做了对照）。全部 0 见 coverage_totals.json / coverage_summary.csv 的 mismatch 列，汇总 TOTAL_MISMATCH=0。
- **A 覆盖率（旧四布局）**：
  - RGB full59：repeat 组 17.97%、up-only 组 2.19%、合计可跳过 20.16% 组（同占比像素循环迭代）；重复与上行重叠 94.1% 的 repeat 组；qn_code 可省仅 1.09%；run==256 预冲刷命中 4,578 次。strat：跳过 35.15% 组、qn_code 省 2.47%。
  - RGBA full148：repeat 组 53.30%（字节 53.28%）、up-only 2.72%、合计 56.02% 组 / 55.99% 字节；qn_code 省 2.71%；COPY_UP run 196,650/414,640（47.4%）；run==256 预冲刷 3,989 次。strat：跳过 76.27% 组。
  - I420 full320：16 样本块 128.06M；完整零残差块 20.18%（样本 19.86%）；零块 run 6.04M，其中 49.1% ≥2（覆盖 88.1% 零块）、73.7% 零块在 ≥4 run 中；单行 pending 最大 239 块（<256，p≥256 分支真实集未命中）；块等于上一行 uu==0：full 7.48M（7.32% upptr）+ tail 0.10%；qn_plan 调用 204.46M，C4 命中 lp 36.14%/pu 39.95%，扣 C2-Y 后**有效上界 34.3% 的 plan 调用**；C2-Y 可省 15.07M plan 调用；零块检测可省 412.84M 次 ul 构造迭代（参考残差迭代的17.74%）。
  - YUVA full119：常量行 17.77%、上行 2.93%、行包络样本 25.99%；零残差完整块 51.81%（样本 38.27%）；零块 run 66.4% ≥2、86.3% 零块在 ≥4 run；uu0 full 9.77% upptr + tail 0.59%；C4 命中 lp 44.9%/pu 52.4%（有效上界 43.5% plan 调用）；gap8 选中 10.79% 块（left 4.303% + up 6.484%），pruned 下界剪枝后 gap 估算调用仅为参考的 48.9%；残差迭代可省 41.4%。strat：C4 lp 62.9%/pu 71.4%、零块 56.8% 完整块、常量行 25.0%、残差迭代省 49.7%。
- **A 预算归因（模型上界 + 微基准）**：见 §3。结论是：C1/C2（RGB/RGBA）覆盖率高但主要集中在“参考本来就不调用 qn_code”的 repeat/up 组，省下的是像素残差循环与少量 qn_code；对 I420 full 编码按 pruned 实测总指令估算上界约 2–4%（C3+C2-Y），YUVA full 约 7–12%（含 gap/plan）；C4 单独是否值得取决于检测成本（微基准见 §4），不能用覆盖率直接宣称提速。**简单数据快速路径是几个百分点的量级，远不足以单独弥合与上游 2–4× 的差距**；B 的结论（§5）显示块内位 I/O 才是 I420 的主增益，packed 单独甚至回退。
- **B 消融（I420 strat 3 轮 + full 单轮筛选，CPU8 非独占）**：bit I/O 是唯一实质指令削减（I420 full encode 115.94→89.37 instr/B，1.738×；decode 67.88→45.38，1.792×）；packed Rice 表单独指令不变（115.97），encode 1.098×（full 单轮）/1.053×、1.008×（strat），decode 0.936×/0.995×（与 pruned 同代码同指令）→ review 的 0.906× 未复现，属噪声量级；exact≈bitio（packed 叠加在 bit I/O 上无净收益证据）。A 原型在 exact 之上：I420 strat enc +5.4%（fpyuv）/再 +6.7%（fpyuv_c4），YUVA strat +15.3%/再 +17.2%；full 未计时，模型净上界 I420 +3.6~4.7%、YUVA +6.1~9.5%。即使叠加，I420/YUVA 仍只有上游约 0.32~0.36×。
- **等价性**：变体 ref/pruned/bitio/packed/exact/combined 在 i420_strat(25)、yuva_strat(32)、rgb_strat(12)、rgba_strat(32)、yuva_full119、rgb_full59、rgba_full148 全部逐字节等于参考（0 不一致；decode 回环通过），i420_full320 见 §6。

## 1 A：预注册与实现

- 规则全文：[PREREGISTRATION.md](PREREGISTRATION.md)；冻结哈希：[PREREGISTRATION.sha256](PREREGISTRATION.sha256)。冻结后未改条件/分母/平手/优先级/边界定义。
- 参考语义重放：tools/scan_fastpath.c 逐块复现 c99ref14 的组/块划分、行包络状态机、qn_plan、gap 估算与状态更新；**不产生码流**，只统计条件与预算。它同时维护 RGB QnState（qn_code 的选择状态）以精确得到 changed 组的 cw/mask 选择与 qn_code 调用数；对每个 plan 调用同时运行参考 qn_plan（原循环）、packed 表 plan 与 C4 低宽度规则并比较 tag/bits；对每个 uu==0 块核对 C2-Y 确定性规则与参考选择。
- 数据与校验：八个 manifest（perf14/manifests 的 rgb_full59/rgba_full148/i420_full320/yuva_full119 与 rgb_strat/rgba_strat/i420_strat/yuva_strat）全部 raw 字节数与 SHA-256 逐项核对通过（tools/verify_manifests.py → [results/manifest_verify.json](results/manifest_verify.json)，ALL_OK；输入合计 full=3,746,029,730 B、strat=402,548,184 B）。
- 扫描结果：[results/coverage_summary.csv](results/coverage_summary.csv)、[results/coverage_totals.json](results/coverage_totals.json)、[results/coverage_by_item.csv](results/coverage_by_item.csv)、渲染表 [results/coverage_tables.md](results/coverage_tables.md)；逐项完整 8 份 CSV 在 ignored build-fastpath15/scan_*.csv。

## 2 A：覆盖率明细

见 [results/coverage_tables.md](results/coverage_tables.md) 的三张表（RGB/RGBA、YUV、预算/核对）。补充定义与组合：
- RGB/RGBA 的“跳过组”= repeat ∪ up-only（互斥后）；repeat∩up 按 repeat 处理（参考 mask==0 优先），计入 repeat 不重复计 up-only。up-only 在 hist 行判定（row<=49152）；hist 覆盖：RGB full 99.955%、RGBA 99.894% 的组具备 up 检测资格。
- repeat 的 run 结构：RGB full run_max=256、cap256=4578（达到上限即先冲刷，之后新开 run）；RGBA full run_copyup=196650、run10=217990、cap256=3989。run==256 预冲刷、copy 标志（ch==4 && up && (!run||copy)）在真实集中确实被触发，规则必须逐次保持；strat 同样命中（RGB 2016、RGBA 784）。
- YUV 的“零块”只指 n==16 且 ml==0 的完整块（参考走 pending/zero-run，不进 qn_block）；n<16 且 ml==0 的尾块真实存在（I420 full 62,960 块、YUVA full 19,011 块），按参考走 qn_block 并由 C4 tag0 处理，不混入零块覆盖。尾块 uu0（C2-Y tail）I420 full 101,016、YUVA full 24,649。
- YUVA rowrun=1：常量行优先于上行（同一行两者兼有时按 kind=2）；常量段 74.9% ≥2 行、上行段 34.7% ≥2 行（full）；行段合并/冲刷按平面独立（rowrun_flush full 1,545 次）。I420 rowrun=0：仅 y>0 的 same 位，same 行占样本 1.51%（full）/5.85%（strat）。
- 真实集中 YUV 零块 run 的 pending 最大长度：I420 full 239、YUVA full 228（行内 pending），**均未触发 p≥256 的 13 位分支**；I420/YUVA strat 最大 152/228。该分支的真实性只能靠合成用例/现有 C 自测覆盖，本报告的规则要求保留该路径不简化。
- gap 估算预算（YUVA）：参考每 qn_block 必算 gl（+up 时 gu），pruned 下界剪枝后实际 gap 估算调用 2,058,410/4,213,029=48.9%（full）、57.0%（strat）；gap8 实际被选中 10.79%（full）/9.07%（strat）；C2-Y 命中块可再省 871,984 次 gap 估算调用（full；其中部分已被 pruned 下界跳过的要扣除，模型见 §3）。

## 3 A：可省预算、检测成本与理论收益上界

### 3.1 被跳过的参考操作（实际计数，非估计）

| 条件 | RGB full59 | RGBA full148 | I420 full320 | YUVA full119 |
|---|---:|---:|---:|---:|
| 像素循环迭代（8/组） | 78,006,720 / 387,102,382 (20.15%) | 44,531,264 / 79,532,391 (55.99%) | — | — |
| qn_code 调用（C2 跳过） | 2,877,727 / 263,560,417 (1.09%) | 680,368 / 25,113,747 (2.71%) | — | — |
| cg/maskCost 组计算（C2 跳过） | 1,058,866 (2.67% 非 repeat 组) | 269,911 (5.81%) | — | — |
| ul 构造迭代（C3 零块） | — | — | 412,839,664（占残差迭代11.2%） | 71,910,912（34.9%） |
| uu+ul 迭代（C2-Y） | — | — | 240,263,769 | 13,369,771 |
| plan 调用（C2-Y 跳过） | — | — | 15,066,322（7.37%） | 847,335（10.1%） |
| gap 估算调用（C2-Y 跳过，参考口径） | — | — | 0 | 871,984 |
| C4 命中 plan 调用（有效上界，扣 C2-Y） | — | — | 70,188,572（34.3% plan 调用） | 3,658,307（43.5%） |

- 模型说明：qn_code 调用来自扫描器对参考状态的逐步模拟；cg/maskCost 组数是 up-only 组（参考对 mask!=0 组都会算 cg，再被 up 覆盖——快路径在 up 命中时跳过它）。C4 有效上界 = c4_lp + c4_pu − uu0_full − uu0_tail（C2-Y 已跳过的 pu/部分 lp 不重复计）。
- 参考在 C2-Y 命中时仍会做 ul 构造（参考先算 ul 再算 uu 与两份 plan/gap），快路径在“非 pending + up 相同”时可跳 ul+uu+2 plan(+gap)；对 n==16 非 pending 块由 ml!=0 保证 lp.bits≥21>9，因此不需要 lp 即可确定 useup。尾块只跳 uu+pu+gap，仍需 lp（C4/普通 plan）。

### 3.2 检测成本（微基准，筛选口径）

- 工具：tools/detect_bench.c（ignored 编出 build-fastpath15/detect_bench）；每内核 CPU8 pin、rounds=7（strat）或 3（full），带 perf_event_open instructions/cycles；输出 build-fastpath15/detect_*.csv，汇总 [results/detection_cost.csv](results/detection_cost.csv) / detection_cost.json。
- 结果见 §4（表格与“检测 vs 命中节省”对比）。口径：*_loop 是仅遍历组/块索引+取末像素的基线；net = detect − loop 近似纯检测开销；不锁频、非独占，只作筛选量级。

### 3.3 理论收益上界（操作数模型，不作为实测加速）

以 perf14 同机同口径实测的 pruned 总指令/B（full：RGB 97.19、RGBA 43.09、I420 114.55、YUVA 60.17 instr/B；Window B）折算出总指令作为分母，对可跳过操作给每操作假定指令区间（模板参数，不是实测）：像素循环迭代 12–20 instr、qn_code 40–80、cg 组 20–40、ul/uu 迭代 6–10、plan 140–220（含 nz/打包表）、C2-Y 下的 gap 60–110（YUVA）。得到“上界占参考总指令比例”：

| 集 | C1/C2 像素循环 | C2 qn_code | C2 cg | C3 零块 ul | C2-Y 迭代 | C2-Y plan | C2-Y gap | C4 净上界 | 毛上界 | 检测开销(实测) | 净上界 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| rgb_full59 | 0.83–1.38% | 0.10–0.20% | 0.02–0.04% | — | — | — | — | — | **0.95–1.62%** | 1.98% | **−1.03 – −0.36%** |
| rgba_full148 | 3.90–6.50% | 0.20–0.40% | 0.04–0.08% | — | — | — | — | — | **4.14–6.97%** | 2.73% | **+1.40–4.24%** |
| i420_full320 | — | — | — | 1.04–1.73% | 0.61–1.01% | 2.38% | 0 | 1.94% | **5.96–7.06%** | 2.40% | **+3.56–4.66%** |
| yuva_full119 | — | — | — | 3.82–6.36% | 0.71–1.18% | 2.82% | 0.46–0.85% | 4.47% | **12.28–15.68%** | 6.20% | **+6.08–9.49%** |

（results/budget_model.csv / budget_model.txt。）口径与参数：总指令分母 = perf14 Window B 实测 qn_pruned public instr/B × 本集 raw 字节（RGB 97.19、RGBA 43.09、I420 114.55、YUVA 60.17 instr/B；合计 112.9G / 13.7G / 238.1G / 11.3G）。毛上界为可跳过操作的操作数×每操作指令（像素循环 12–20、qn_code 40–80、cg 20–40、ul/uu 迭代 6–10、gap 60–110；**plan 376 与 C4 检测 115 instr 为 §4 实测值**）。C2-Y plan = 跳过的 plan 调用数×376。C4 净上界 = 376×有效命中上界 − 115×未被 C2-Y 跳过的 plan 调用数（I420：376×70,188,572−115×189,389,296=4.61G；YUVA：376×3,658,307−115×7,577,438=0.50G）；其中“有效命中上界”已扣 uu0 块的必然 pu 命中。检测开销 = 微基准实测 net instr/单元 × 单元数（RGB=组、YUV=所有 row_put 块；含行包络检测摊还；I420 full 44.703×128,059,140=5.73G；YUVA full 80.466×8,707,461=0.70G）。

- 结论：仅看简单数据条件本身，**毛上界**为 RGB 1.0–1.6%、RGBA 4.1–7.0%、I420 6.0–7.1%、YUVA 12.3–15.7%；扣掉本环境 glibc memcmp 风格的检测成本后，**净上界**为 RGB **负（−0.4~−1.0%）**、RGBA +1.4~+4.2%、I420 +3.6~+4.7%、YUVA +6.1~+9.5%。这些是上界/模型值，不是实测吞吐；说明：(a) RGB 若要保持 C1/C2 必须把检测换成定长字比较/避免冗余 up 检查，否则净收益可能为负；(b) RGBA/I420 只有几个点，YUVA 最多约 10%——仍远不足以单独补齐与上游的 2–4× 差距；(c) C4 占 I420 上界约 1.9%、YUVA 约 4.5%，且已包含检测代价（对 packed/参考 plan 的 hybrid 实测见 §4），对 I420 是边际，对 YUVA 值得考虑。检测成本的“每单元”微基准偏保守（glibc memcmp 调用开销；实现的 qn_put/qn_note 等仍保留）；真实净收益以 §5 fpyuv 原型实测为准。


## 4 检测微基准结果（筛选：CPU8，非独占，rounds=7 strat / 3 full，未锁频）

- 工具与口径：tools/detect_bench.c；before/after loadavg 见 build-fastpath15/detect_env_*.txt；全部样本 hw_ok=1（perf_event_open instructions/cycles）。net = detect − loop（仅索引遍历基线）。`*_loop` 与 `*_detect` 的 units 定义不同（YUVA loop 会计入被行包络跳过的块），故 YUVA net 仅作量级；逐项原始数据 [results/detection_cost.csv](results/detection_cost.csv)，摘要 detection_cost.json / build-fastpath15/detect_summary.txt。

| 数据 | 内核 | units | ns/单元 | instr/单元 | cyc/单元 | net ns | net instr | 命中 |
|---|---|---:|---:|---:|---:|---:|---:|---|
| rgb_full59 | rgb_loop / rgb_detect | 48,454,744 / 48,378,234 组 | 3.190 / 10.747 | 20.02 / 66.27 | 12.95 / 40.59 | 7.557 | 46.25 | repeat 8,691,974；up-only 1,058,866 |
| rgba_full148 | rgb_detect | 9,937,228 组 | 10.586 | 52.78 | 42.15 | 6.786 | 37.72 | repeat 5,296,497；up-only 269,911 |
| rgb_strat | rgb_loop / rgb_detect | 8,504,643 / 8,492,979 组 | 3.060 / 9.523 | 20.02 / 65.84 | 12.89 / 39.01 | 6.463 | 45.82 | repeat 2,605,238；up-only 379,825 |
| rgba_strat | rgb_detect | 1,599,667 组 | 9.177 | 51.98 | 37.82 | 6.135 | 36.91 | repeat 1,164,412；up-only 55,588 |
| i420_full320 | yuv_loop / yuv_detect | 130,027,927 / 128,059,140 块 | 2.365 / 10.566 | 12.08 / 56.78 | 9.10 / 38.32 | 8.201 | 44.70 | 行常量 0；上行 29,602；零块 25,865,439；up等块 7,527,306 |
| i420_strat | yuv_detect | 5,634,748 块 | 7.733 | 56.74 | 32.59 | 5.919 | 44.61 | 零块 1,198,246；up等块 458,191 |
| yuva_full119 | yuv_detect | 8,707,461 块 | 12.644 | 92.68 | 52.52 | 10.671 | 80.47 | 常量行 36,641；上行 6,030；零块 4,513,443；up等块 417,102 |
| yuva_strat | yuv_detect | 2,272,147 块 | 11.592 | 94.83 | 49.42 | 9.695 | 82.65 | 常量行 12,171；上行 1,901；零块 1,292,864；up等块 163,359 |

说明：检测命中数与扫描器覆盖计数同量级/一致（RGB/RGBA repeat/up-only 完全一致；I420 零块与上行数一致；YUV up等块与扫描器 uu0 略有差 0.1–4%，因检测内核把 n<16 尾块的零检查/up 检查计入同一 hits 口径），交叉验证 detector 与扫描器语义一致。检测内核使用 glibc memcmp（7*ch、8*ch、16 B）与逐字节尾检查；未使用字级展开。YUVA 检测成本含常量行扫描（逐字节 `cur[i]!=cur[0]` 循环，参考原实现也要做）与上行 memcmp；`yuva_loop` 的 units 包含被行包络跳过的块，故其 net 只作量级参考。RGBA repeat 的 copy 标志依赖 up，实际实现需要在 (run==0 || copy) 时补 up memcmp；本微基准的 RGB/RGBA 检测按“repeat 命中即不再做 up”的乐观顺序，因此 RGBA 的 net 检测成本被低估。

### 4.1 plan/估长内核（I420/YUVA strat，residual vectors 4,436,502+4,433,272 / 979,283+978,855；verify mismatch=0）

| 内核（每 plan 调用） | I420 ul | I420 uu | YUVA ul | YUVA uu |
|---|---:|---:|---:|---:|
| 参考原始循环 qn_plan（c99ref14 源码原样） | 1,070 instr / 97.1 ns | 1,070 / 111.9 | 1,070 / 102.5 | 1,069 / 113.1 |
| pruned 基线 qn_plan（base：6 路展开求和 + nz） | 377 / 40.7 | 376 / 49.1 | 376 / 40.6 | 374 / 43.0 |
| packed Rice 表（qn_cost[256] 并行字段） | 387 / 36.2 | 386 / 36.9 | 386 / 34.8 | 384 / 36.8 |
| C4 低宽检测器（m+s+nz，无 fallback） | 115 / 13.1 | 115 / 13.5 | 117 / 13.2 | 117 / 13.8 |
| hybrid（C4 命中→规则，未命中→packed plan） | 366 / 37.7 | 350 / 38.9 | 262 / 27.3 | 228 / 26.2 |
| hybrid_base（C4 命中→规则，未命中→pruned 基线 plan） | 360 / 37.8 | 344 / 40.9 | 258 / 26.3 | 226 / 28.4 |

- 关键结论：packed 表在**孤立 plan 调用**上并不慢（与 pruned 基线 plan 指令数相近 384–387 vs 374–377，周期更低 149–158 vs 169–197），并不是“packed Rice 算法本身慢”；而参考原始循环因 16×6 次显式求和而贵 2.8×（pruned 的 base_common 已展开）。C4 hybrid 在 I420 strat（命中 35%/39%）只省 ~4–9% plan 指令（17–33 instr/调用），在 YUVA strat（命中 63%/71%）省 ~31–40%（118–148 instr/调用）；对 I420 full（有效命中 34.3%）预计每调用仅省 ~14–28 instr，对 YUVA full（43.5%）省 ~49 instr。C4 是“小分项”，且要看未命中两次遍历的代价，故 §5 用 fpyuv/fpyuv_c4 受控变体实测决定是否采用。

## 5 B：bit I/O × packed Rice 2×2 消融（**筛选**：CPU8 pin、非独占、未锁频；full 单轮、strat 3 轮）

变体（全部等价 ref，§6）：**pruned** = ref + perf14 common（查表 CRC、宽读 qn_get、展开求和、nz）+ gap8 剪枝；**bitio** = pruned + 块内批量 qn_gh_put/qn_gh_get（原 qn_plan/qn_cost 无）；**packed** = pruned + packed Rice 估长表 qn_plan（无批量位 I/O）；**exact** = bitio + packed；**combined** = exact + RGB 三/四通道特化（对 I420/YUVA 与 exact 代码路径相同）；**ref** = c99ref14/qoi_next.h；**qoy** = third_party/qoy.h layout e2e（QOY3，计时含平面↔原生转换）。I420/YUVA 消融只涉及 qn_plan/qn_gh_*，故 pruned 即 perf14 qn_pruned 同源（基线 c99ref14，旧四布局流与 perf14 记录逐字节一致）。

### 5.1 I420 full320（单轮、samples=1、target-ms=1、warmup=0、public、--no-verify；seed1518；CPU8；配对非独占筛选）

| 操作 | label | MB/s | instr/B | vs pruned | 说明 |
|---|---|---:|---:|---:|---|
| encode | pruned | 57.9 | 115.94 | 1.000 | 与 perf14 Window B 63.2 MB/s 的差来自窗口/负载（当前非独占） |
| encode | bitio | 100.6 | 89.37 | **1.738×** | −26.57 instr/B（−22.9%）；全部指令削减来自批量位 I/O |
| encode | exact | 100.1 | 89.41 | **1.730×** | 与 bitio 同指令/同吞吐（packed 叠加无额外收益） |
| encode | packed | 63.5 | 115.97 | 1.098× | 指令不变；单轮、可能来自 plan 周期收益/布局，不能作验收 |
| decode | pruned | 83.2 | 67.88 | 1.000 | |
| decode | bitio | 149.2 | 45.38 | **1.792×** | −22.50 instr/B（−33.1%） |
| decode | exact | 151.5 | 45.38 | **1.819×** | 与 bitio 同指令；差为单轮噪声/布局 |

（原始：ignored build-fastpath15/screening_i420_full_encode.csv、screening_i420_full_decode.csv，各 4 行；meta_screen_i420_full_*.json；env_before/after_screen_i420_full_*.txt；logs。full decode 因 lead 时间盒只跑 pruned/bitio/exact 三标签单轮；packed 解码代码与 pruned 相同、未计时。）

### 5.2 I420 strat（3 轮、samples=3、target-ms=60、warmup=50、public；CPU8）

| 运行 | label | enc MB/s | enc 比 pruned | enc instr/B | dec MB/s | dec 比 pruned | dec instr/B |
|---|---|---:|---:|---:|---:|---:|---:|
| seed1515（含 ref/combined） | pruned | 66.5 | 1.000 | 109.48 | 88.3 | 1.000 | 64.33 |
| | bitio | 105.2 | 1.582 [1.537,1.721] | 84.48 | 150.8 | 1.728 [1.661,1.750] | 43.66 |
| | packed | 69.0 | 1.053 [1.023,1.066] | 109.39 | 82.6 | 0.936 [0.786,1.060] | 64.33 |
| | exact | 109.2 | 1.640 [1.619,1.648] | 84.41 | 145.1 | 1.606 [1.598,1.967] | 43.66 |
| | combined | 113.9 | 1.688 [1.660,1.804] | 84.46 | 158.6 | 1.806 [1.747,1.952] | 43.66 |
| | ref | 41.0 | 0.625 | 195.81 | 67.2 | 0.775 | 83.17 |
| | qoy | 346.5 | 5.257 | 19.33 | 444.2 | 5.425 | 17.00 |
| seed1525（含 fpyuv 原型） | pruned | 71.2 | 1.000 | 109.48 | 92.2 | 1.000 | 64.33 |
| | bitio | 127.3 | 1.715 [1.594,1.970] | 84.48 | 164.8 | 1.814 [1.784,1.863] | 43.66 |
| | packed | 72.4 | 1.008 [0.976,1.038] | 109.39 | 90.6 | 0.995 [0.983,1.051] | 64.33 |
| | exact | 122.6 | 1.722 [1.602,1.857] | 84.41 | 160.5 | 1.766 [1.737,1.850] | 43.66 |
| | fpyuv | 129.2 | 1.747 [1.492,1.916] | 77.17 | 163.8 | 1.806 | 43.66 |
| | fpyuv_c4 | 137.8 | **2.010** [1.708,2.043] | 73.00 | 164.6 | 1.812 | 43.66 |
| | qoy | 382.6 | 5.296 | 19.33 | 521.7 | 5.645 | 17.00 |

### 5.3 YUVA strat（3 轮、samples=3、target-ms=60、warmup=50、public --no-verify；seed1526；CPU8；5 标签 + fpyuv 原型）

| label | enc MB/s | enc 比 pruned | enc instr/B | dec MB/s | dec 比 pruned | dec instr/B |
|---|---:|---:|---:|---:|---:|---:|
| pruned | 175.9 | 1.000 | 50.33 | 348.6 | 1.000 | 20.00 |
| bitio | 242.8 | 1.436 [1.215,1.451] | 45.48 | 426.9 | 1.224 [1.224,1.238] | 19.14 |
| packed | 180.4 | 1.026 [0.923,1.095] | 50.20 | 352.2 | 0.988 [0.943,1.036] | 20.00 |
| exact | 234.9 | 1.331 [1.331,1.404] | 45.34 | 431.2 | 1.251 [1.219,1.261] | 19.14 |
| fpyuv | 270.9 | 1.580 [1.454,1.619] | 35.40 | 453.1 | 1.314 [1.264,1.323] | 19.14 |
| fpyuv_c4 | 317.4 | **1.819** [1.724,1.823] | 31.17 | 454.2 | 1.275 [1.213,1.334] | 19.14 |
| qoy | 742.4 | 4.096 | 12.25 | 793.0 | 2.300 | 9.50 |

注：YUVA 的 packed/bitio 在 decode 上代码相同（decode 不用 qn_plan），instr/B 仅 bitio 改变（20.00→19.14）；packed decode 0.988 与 pruned 的差异是噪声。fpyuv/fpyuv_c4 是 A 的 YUV 快路径原型（§6.2），其 decode 与 exact 同代码（19.14），timing 差为噪声；encode 才是快路径作用面。

### 5.4 归因

1. **块内批量位 I/O 是决定性因素**：I420 full encode −26.6 instr/B（−22.9%）、吞吐 1.738×；decode −22.5 instr/B（−33.1%）、1.792×。strat 上与 exact 同指令（84.4/43.7）；YUVA strat encode −4.86 instr/B（1.436×）、decode −0.86 instr/B（1.224×）。批量读（宽读+ctz 解析低位零/短尾/超长回退）与批量写（本地 acc、qlow 更新、32B grow）把逐字段 qn_put/qn_get 的调用/分支/字节循环摊薄；这是唯一在 instr/B 上可复现的实质削减。
2. **packed Rice 估长表单独**：I420 full 指令不变（115.97 vs 115.94），吞吐 1.098×（单轮）；strat 两次 1.053×/1.008×；decode 因代码完全不使用 qn_plan 而与 pruned 同指令（64.33），两次时序 0.936×、0.995×——**review-rate14 的“packed 单独 0.906×”在 3 轮 strat 与 full 上均未复现，且 0.936× 的 decode 对照证明该量级是代码布局/噪声**。孤立 plan 微基准（§4.1）：packed plan 与 pruned base plan 同指令（384–387 vs 374–377）但周期更低（149–158 vs 169–197），因此 packed 单独可能带来 ~5%（至多 ~10%）的 encode-only 周期收益，但不削减指令、不影响 decode；exact vs bitio 的差在 full（100.1 vs 100.6）与两次 strat（109.2 vs 105.2、122.6 vs 127.3）方向不一致，不能证明 packed 叠加在 bit I/O 上有净收益。**建议：bit I/O 必留；packed 表不是必需（若保留需在 gate 静默窗口确认 ≤5% 收益；不保留则少 2 KiB 只读表与一次遍历分支风险）。**
3. **combined vs exact（I420）**：同一 I420/YUVA 代码路径（instr 相同 84.46 vs 84.41 / 43.66 相同），strat 两次 combined 相对 exact 的 encode 1.013–1.043×、decode 1.117×/1.001× 全是代码布局/噪声（3 轮筛选，CPU8 非独占）；不能把 combined 的 RGB 特化收益外推到 I420。
4. **exact 仍远未追平上游**：I420 strat exact/qoy 0.314×（enc）/0.337×（dec）（seed1515；full 对照 QOY 360.7/412.0 MB/s 下 exact full 100.1/151.5 ≈ 0.278/0.368×）；即使叠加 fpyuv_c4，strat 2.010× pruned 仍只有 qoy 的 0.360×/0.316×。bit I/O + 快路径合计仍留约 2.7–3× 缺口，与 review-rate14 的“约 30–55% 上游”一致，不能用这些消融宣称追平。
5. **A 的原型实际执行成本**：在 exact 之上（I420 strat）：fpyuv encode +5.4%（129.2/122.6），fpyuv_c4 再 +6.7%（137.8/129.2），合计 +12.4%、instr 84.41→73.00（−13.5%）；YUVA strat：fpyuv +15.3%（270.9/234.9），fpyuv_c4 再 +17.2%（317.4/270.9），合计 +35.1%、instr 45.34→31.17（−31.3%）。这是 strat（命中率更高：I420 C2-Y 跳过 plan 20.6% vs full 14.7%；YUVA 33.8% vs full 10.1%）的实测筛选，full 未计时；full 的模型净上界为 I420 +3.6~+4.7%、YUVA +6.1~+9.5%（§3.3）。所以 YUVA 值得做，I420 是小几个点；RGB 的 C1/C2 检测需先换字级比较再谈收益。
6. **限制**：full 为单轮（n=1，CI 退化）、strat 3 轮；CPU8 与其它工作流（CPU2/5/6 等）并行、非独占未锁频，绝对 MB/s 低于 perf14 静默窗口（如 pruned full 57.9 vs 63.2）；所有比值仅同 run 逐轮配对有效。full decode 仅 3 标签；full YUVA 与 qoy_full 按 lead 时间盒跳过（不补跑，等 gate15 最终窗口以正式口径验收）。以上均不构成 gate15 正式结论。

## 6 等价性与复跑

### 6.1 变体字节等价（对照 ref=c99ref14）

| 集 | 变体（全部等于 ref） | 项数/项 | 流总字节 | decode 回环 |
|---|---|---:|---:|---|
| i420_strat | ref,pruned,bitio,packed,exact,combined | 25/25 | 27,244,649 | 六变体各自 25/25 |
| i420_full320 | ref,pruned,bitio,packed,exact,combined | 320/320 | 618,922,107 | ref、exact 320/320 |
| synth i420 (105) | ref,fpyuv,fpyuv_c4 | 105/105 | 323,338 | 全部 105/105 |
| synth yuva (105) | ref,fpyuv,fpyuv_c4 | 105/105 | 507,565 | 全部 105/105 |
| yuva_strat | ref,pruned,bitio,packed,exact,combined | 32/32 | 3,951,939 | 六变体 32/32 |
| yuva_full119 | ref,pruned,bitio,packed,exact,combined | 119/119 | 21,851,087 | 六变体 119/119 |
| rgb_strat | ref,pruned,bitio,packed,exact,combined | 12/12 | 56,112,513 | 六变体 12/12 |
| rgb_full59 | ref,pruned,bitio,packed,exact,combined | 59/59 | 373,122,995 | —（仅 encode 比较） |
| rgba_strat | ref,pruned,bitio,packed,exact,combined | 32/32 | 3,541,551 | 六变体 32/32 |
| rgba_full148 | ref,pruned,bitio,packed,exact,combined | 148/148 | 40,251,951 | —（仅 encode 比较） |

- 汇总 [results/equivalence_summary.csv](results/equivalence_summary.csv)（62 行，0 失败）；逐项明细在 ignored build-fastpath15/equiv_*.csv，脚本 tools/check_variants.py（ctypes 调用各变体 .so 的 public encode/decode，对照 ref 流逐字节比较并 ref/自身解码回环）。i420_full320 流总字节与 perf14 记录 qn_base 618,922,107 一致；YUVA full 21,851,087 B 亦与记录一致。
- 新变体 SHA-256（原始清单曾保存在 ignored `bin/qoi-next-research/build-fastpath15/variants/variants.json`，临时构建清理后可由脚本重建）：ref fb08f733…917f、pruned b01d1dcc…b959、bitio dc59bfc7…4685、packed 2e976da3…6664、exact c0bc775a…bae7、combined 78ae9926…db5a、fpyuv 6995e5ee…6b71、fpyuv_c4 9fb47f49…0add。

### 6.2 原型 fpyuv/fpyuv_c4 正确性（A 的可执行补丁证据）

- fpyuv（exact + qn_row_put 的 C3/C2-Y 快路径）与 fpyuv_c4（再加 qn_plan C4 hybrid）在 i420_strat 25/25、yuva_strat 32/32 与 ref 逐字节一致且 decode 25/25、32/32 回环（脚本同 6.1，见 ignored equiv_proto_*.json）。
- 合成边界：tools/make_synth_manifests.py 生成 105 个 I420 + 105 个 YUVA 合成图（宽 17/18/31/32/33/48/64/2056/2064/4112/4128/4129/8192，含长零残差行、常量行、上行、仅首/尾像素变化、随机；8192 宽行覆盖 pending 跨 256 的 p≥256 分支、17 宽覆盖尾块 uu0 两种 lp.bits 分支）：ref/fpyuv/fpyuv_c4 全部 105/105、105/105 逐字节一致且 decode 回环通过（ignored build-fastpath15/equiv_synth_*.json）。
- ASan/UBSan（gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror；ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1）：geom13_reuse 10,592/0、negative14 4,498/0、failalloc 347/0，fpyuv 与 fpyuv_c4 两套均 exit=0（日志 build-fastpath15/variants/<variant>/tests/*.log）。
- C4 规则独立核对：穷举 n≤10 的 4^n 全部向量 + 400 万随机/结构化 n=11..16，共 5,398,100 例、0 不一致（results/verify_c4.txt）。
- 扫描器规则核对：旧四布局全部真实块/组，C4 vs 参考 qn_plan、C2-Y vs 参考选择、packed plan vs 参考 plan 全部 0 不一致（coverage_totals.json 的 mismatch 列；TOTAL_MISMATCH=0）。

### 6.3 复跑

见 §7；计时复跑需按 lead 协调的窗口（本次筛选为 CPU8 pin、非独占；正式验收只用 CPU6 静默窗口；本报告所有 B/检测数字为筛选口径）。

## 7 复跑命令

```sh
# 1) 输入校验 + 覆盖扫描（WSL，worktree 根；无计时）
python3 -B research/qoi-next/fastpath15/tools/verify_manifests.py
gcc -std=c99 -O2 -Wall -Wextra -o bin/qoi-next-research/build-fastpath15/scan_fastpath research/qoi-next/fastpath15/tools/scan_fastpath.c
for pair in rgb_full59:rgb rgba_full148:rgba i420_full320:i420 yuva_full119:yuva rgb_strat:rgb rgba_strat:rgba i420_strat:i420 yuva_strat:yuva; do
  set=${pair%%:*}; L=${pair##*:}
  bin/qoi-next-research/build-fastpath15/scan_fastpath --manifest research/qoi-next/perf14/manifests/$set.tsv --layout $L --out bin/qoi-next-research/build-fastpath15/scan_$set.csv
done
python3 -B research/qoi-next/fastpath15/tools/aggregate_coverage.py
python3 -B research/qoi-next/fastpath15/tools/make_report_tables.py
# 2) 变体构建与等价（无计时；build_variants 会重编 driver 与 6 个变体 .so）
python3 -B research/qoi-next/fastpath15/tools/build_variants.py
B=bin/qoi-next-research/build-fastpath15
python3 -B research/qoi-next/fastpath15/tools/check_variants.py --manifest i420_strat --layout i420 --labels ref,pruned,bitio,packed,exact,combined --decode-labels ref,pruned,bitio,packed,exact,combined --out-csv $B/equiv_i420_strat.csv --summary-json $B/equiv_i420_strat.json
python3 -B research/qoi-next/fastpath15/tools/aggregate_equiv.py
# 3) 检测微基准（筛选计时，需 lead 协调的 CPU8 空窗；非验收）与 2x2 计时（仅 lead 协调的短筛选窗口；非验收；正式验收才用 CPU6）
gcc -std=c99 -O2 -Wall -Wextra -o $B/detect_bench research/qoi-next/fastpath15/tools/detect_bench.c
bash research/qoi-next/fastpath15/tools/run_screening.sh detect
bash research/qoi-next/fastpath15/tools/run_screening.sh strat
bash research/qoi-next/fastpath15/tools/run_screening.sh full_enc
# full decode 为时间盒只跑 pruned/bitio/exact 单轮（见 §5.1；脚本的 full_dec 为 4 标签版，未在本次窗口运行）
bash research/qoi-next/fastpath15/tools/run_screening.sh qoy_full
python3 -B research/qoi-next/fastpath15/tools/summarize_detect.py
python3 -B research/qoi-next/fastpath15/tools/summarize_ablation.py
```

## 8 限制与未做

- 覆盖统计是静态语义重放，不是编码器指令级模拟；预算上界用固定每操作代价模型，未做源码级/汇编级精确归属；检测成本仅为筛选微基准（非独占、未锁频、CPU8 pin、给定 rounds），不能当作验收结论。
- 规则正确性依赖于扫描器与参考实现的选择函数一致性（已对全部实际 plan 调用逐块比对，0 不一致）；未对全部 2^128 输入做形式化证明，但 C4 有穷举的代数证明（PREREGISTRATION §3），C2-Y 依赖 n==16 且 ml!=0 时 lp.bits≥21 的界。
- 只统计旧四布局；新四布局（I422/YUVA422P/I444/YUVA444P）未统计（同源残差/行包络语义预计相近，但本报告不外推）。
- 未改正式参考/规范/eng15；未新增操作码；未做 SIMD/CUDA；未把快速路径写入正式实现——供 eng15/lead 决策。
- 256 组/块边界：RGB run==256 真实集命中（需保持）；YUV 零 run p≥256 真实集未命中，规则保留并以参考语义核对，建议合成测试。
- 所有 B 计时为筛选（CPU8 pin、非独占、未锁频；strat 3 轮、full 单轮；CPU8 与其他工作流其它核并行），不是 gate15 最终验收；正式门槛结论以 gate15 静默 GO 的最终窗口为准。按 lead 时间盒未跑：I420 full decode 的 packed 标签与 combined（decode 代码同 pruned/bitio，指令已核对）、YUVA full、qoy_full、RGB/RGBA 计时、fpyuv/fpyuv_c4 的 full 等价与 full 计时；fpyuv/fpyuv_c4 仅作为 A 的可执行原型证据（strat+210 张合成边界+3 套 sanitizer），未进入正式实现/规范。
- 本 REPORT 最终数字来自 2026-12-29 04:0x–04:17 +08:00 的筛选运行；此前 03:39 冻结的 PREREGISTRATION 规则未被修改。