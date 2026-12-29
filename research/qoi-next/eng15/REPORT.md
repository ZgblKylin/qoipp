# eng15 REPORT：保持码流逐字节等价的标量工程实现上限（冻结 c9612a5a…）

- 任务：Timeline tree-21b19fe07dab03c8，eng15，共享 task-83；分支 `feat-qoi-next`（HEAD 15b9eee）。写入仅 `research/qoi-next/eng15/` 与 ignored `bin/qoi-next-research/build-eng15/`；未改正式参考/规范，未 `git add`/`commit`/stage，未改 `bench-rounds/` 与 review-rate14/review-ablation14 只读输入。
- 口径：本文“等价/逐字节/回环/计数/SHA”为本环境实际运行；“筛选计时”为非独占短窗口（见 §4），不是 gate15 静默窗口的验收结论。

## 0 结论摘要

1. **冻结 engineering header**：`research/qoi-next/eng15/qoi_next.h`，SHA-256 `c9612a5a612ce68060e02a6bb4fe038a0e52eb3f5f05020f6fb4485f9c75e721`，64,554 B，**1362 counted / 1418 physical**（`c99ref14/count_lines.py`；`wc -l` 为 1417），不纳入 800 行 C99 参考预算。detail `results/FREEZE.json`、`results/PROVENANCE.json`。
2. **来源**：`review-rate14/combined/qoi_next.h`（1207 counted，color+exact+perf14 common+gap8 剪枝）为起点；合入 `c99ref15` 的**容器写入重构**（去 `qn_raw`、ULEB 走 `qn_put`、预留 5B 头 / 4B 尾），但 **CRC 保留 combined 的 256 项 `static const` 只读表**，未采用 c99ref15 的 32 项表；再叠加本轮 eng15 等价优化（§1）。线格式、flags、编码选择、编码输出流与 c99ref14/c99ref15 逐字节相同。
3. **输出等价（实际运行）**：strat 101 项 × 9 个 QN label（ref、ref15、pruned、packed、bitio、exact、color、combined、eng）；new4 12 项；bear 3 项；旧四 full **646/646**（RGB59/RGBA148/I420 306+video14/YUVA119）；以上全部流与 c99ref14 **逐字节相同**、own public decode 回环全部通过、ref 交叉解码全部通过；`EQUIV_OK`。最终头重编的 `plugins/eng.so` 与已验版本逐字节相同（`6e93f790…`）。
4. **C 套件（最终头、strict C99 `-Wpedantic -Werror`）**：geom13_reuse **10,592/0**、negative14 **4,498/0**（使用 review-rate14/recheck 已修 `i<32` 的测试副本）、failalloc **347/0**；O2 与 ASan+UBSan `exit=0` 同计数通过。
5. **筛选计时（非独占，CPU10，main 5 轮 / strat 3 轮，public 整图 API）**：eng 相对当前 pruned 在 main 上编码/解码为 RGB **1.679/1.528×**、RGBA **2.219/2.494×**、I420 **1.897/2.078×**、YUVA **1.204/1.382×**；但相对上游（RGB/RGBA 对 QOI C，I420/YUVA 对 QOY3/QOY4 e2e）仅 RGB **0.398/0.546**、RGBA **0.745/0.735**、I420 **0.337/0.432**、YUVA **0.625/1.548**（main 小集；YUVA 解码 1.548 与 strat 0.577 方向不一致，见 §4）。**硬门槛未达到**：等价标量优化上限仍与上游有约 1.34–3.3×（按布局/操作）差距，且按指令/B 仍有 1.2–3.7× 差距；未通过任何“≥95% 上游”的场景约束，未宣称达标。
6. **消融归因**（独立 fastpath15 2×2 筛选，已完成，§5）：I420 的唯一实质指令削减来自**块内批量位 I/O**（full 编码 −22.9% instr/B、1.738×；解码 −33.1%、1.792×；strat 编 1.58–1.72×/解 1.61–1.81× vs pruned）；**packed Rice 估长表单独**不削减指令、不影响解码，编码至多 ~0–10% 且不稳定（review-rate14 早先小集 0.906× 未复现）；exact≈bitio，没有证据支持单独采用 packed 表。fastpath15 的 fpyuv/fpyuv_c4 YUV 快路径原型（I420 strat 编 1.054×/1.124× over exact、YUVA 1.153×/1.351×）未并入冻结头，仅作参考。
7. **未做/限制**：未做 SIMD/CUDA、未增删操作码、未改正式语法；未用 c99ref15 32 项 CRC；未对 646 条/派生新四布局跑 sanitizer；未独立计时 packed/bitio/exact（引用 fastpath15 独立消融）；LZ4 未在本报告计时；筛选窗口非独占、main 集小，最终门槛以 gate15 静默验收为准。

## 1 冻结头与等价优化清单

| 层 | 优化 | 等价性依据 |
|---|---|---|
| perf14 common（经 combined） | CRC 256 项只读表；`qn_get` 小端 8B 宽读（尾端精确字节回退）；Rice 6 项和展开 + packed 估长表（`qn_cost[256]` 只读 2KiB，和/`nz` 放同一 uint64 位域）；gap8 下界剪枝 | 输出流已在 perf14/review-rate14 逐字节验证；本报告 strat/full 再验 |
| review-rate14 color | RGB/RGBA 三/四通道特化（`qn_rgb_put3/4`、`qn_rgb_get3/4`）；重复组/COPY_UP 提前判定并保持状态；GW8 字段合并；RUN 批量填充；掩码组不可用时跳过 | review-rate14 已验证；本报告 strat 101 × 9 label 再验 |
| review-rate14 exact | 块内批量位写 `qn_gh_put`（固定宽/Rice/截断 Rice，长码回退原写入）；`qn_gh_get` 宽读+`ctzll` 快速解码（剩余<200bit 或异常回退原解码）；短尾 | 同上；字节与参考相同 |
| eng15 容器 | `c99ref15` 写入路径：`qn_leb_put` 走 `qn_put`；头一次性 `qn_grow(5)`+`memcpy`，尾 `qn_grow(4)`+`wr32`；删除 `qn_raw` | 字节格式不变；本报告全量再验；CRC 仍 256 表 |
| eng15 YUV | tag<8 定宽块内批量位解包（`m=min((64-sh)/k, n-i)` 防越窗；`k=0` 直接拷贝/保持）；`up==cur` 块快路径（`uu` 全零 ⇒ `pu={tag0,bits4,nz0}`，跳过 `qn_plan` 与 gap8 up 估长，已证 10+0<best 恒假）；常量行 8B 字扫描（rowrun 提前判定） | 语义等价证明见下；strat/full 流逐字节相同 |
| eng15 RGB 编码 | 两遍：先算 `z/a/lv`、打包值和**顺序** `mask`（`pv` 从 `st.prev` 起，逐像素比较），再判 `cg <= 11 + 8*popcount(mask)`；满足则直接用**顺序 `qn_note`**更新颜色状态并写 GW（跳过 `qn_code` 的码字/颜色表查询）；否则原样调用 `qn_code` 求 `maskCost`，保留 `cg <= maskCost` 平手规则；`qn_gw_put` 一次批量写入前缀/位宽/8像素载荷 | 每个 changed 像素的 `qb ≥ 8` ⇒ `maskCost ≥ 11+8*changed`；状态更新与 `qn_code→qn_note` 等价；平手仍选 GW |
| eng15 RGB 解码 | 3-bit 模式前缀一次读（剩余≥16bit 时）；GW8 块内批量 64-bit 窗口读（一次读 8 像素，保留每像素 `qn_note` 状态更新） | 宽读窗口按 `total*8+64` 余量守卫；尾端回退原 `qn_get`；流逐字节验证 |

开发中实际发现并修正的 3 个问题（均未进入冻结头）：(a) 顺序 `mask` 不能改为“与初始 prev 比较”（参考中 `st.prev` 在每个 changed 像素后更新，mask 是顺序比较）；(b) `qn_gw_put` 在 `h+bits>64` 时需先冲刷（否则丢位）；(c) 批量 GW 解码必须逐像素 `qn_note`（否则后续 MASK/INDEX 状态错位，正是 gate15 在中间快照 51e69959/c3bd83fc 上 r8win00 首差 offset 5166 的原因；修复后 r8win00 流 1,076,600B 与 ref 相同且 own/cross decode OK）。另修 C99 `-Wpedantic` 对二维数组形参 `const` 的报错（仅形参限定符，重编 `.so` 与 v2 逐字节相同）。

行数：1362 counted（api 44 / bit+crc 98 / RGB+RGBA 579 / planar 520 / container 121），1418 physical；较来源 combined 的 1207 counted 增加 155 计行（批量解包、`qn_gw_put`、常量扫描、快路径与守卫）。补丁：`results/eng15_vs_c99ref14.patch`、`eng15_vs_combined.patch`。

## 2 等价验证（实际结果）

| 集合 | items | labels | verify rows | 流差异 | own public decode | ref cross-decode |
|---|---:|---|---:|---:|---|---|
| strat（perf14 strat manifests） | 101 | ref,ref15,pruned,packed,bitio,exact,color,combined,eng | 909 | 0 | 全 1 | 非 ref/ref15 全 1 |
| new4（round12 新素材，4 布局中 rgba/i420/yuva） | 12 | ref,ref15,eng | 36 | 0 | 全 1 | eng 全 1 |
| bear（r13n00） | 3 | ref,ref15,eng | 9 | 0 | 全 1 | eng 全 1 |
| full（rgb59/rgba148/i420_320/yuva119） | 646 | ref,ref15,eng | 1938 | 0 | 全 1 | eng 全 1 |

每项同时做：各 label 编码、own public decode 与 raw 逐字节比较、ref 交叉解码比较、dump 流与 ref 逐字节比较（driver `--samples 0 --modes public`）。合计 2892 verify rows，`equiv_summary.json` 记 `EQUIV_OK`；`results/equiv_agg.json` 汇总了各 label 的 items/bytes/own_ok/cross_ok（例如 ref/eng 流字节：RGB 373,122,995；RGBA 40,251,951；I420 618,922,107；YUVA 21,851,087）。`r8win00` 单测：流 1,076,600B，`STREAM_SAME`，own+cross OK。

**独立验证（gate15）**：gate15 用 v2 头（99c54813）编译后全量 verify：4 overall + 5 holdout 共 1995 rows；ref15/eng15 各自 own public roundtrip 665/665；ref/eng 在 665 条目上 `ref_eng_byte_differences=0`；alpha 285/285；flags 0x24/0x15 通过。逐流尺寸失败 16 项 ×2（RGBA r11a10、YUVA 13+Bear YUVA、Bear I420），与 ref15 相同、非 eng15 新增（gate15 报告）。最终冻结头重编 `.so` 与该 build 逐字节相同（`6e93f790e222ddcf9afbc4faf4ebf93bb375783c56ba50c2411d3216ddbf3768`），因此这些证据适用于冻结头。

**C 套件**（`run_tests.sh` 实跑；O2 与 ASan/UBSan 各一遍；日志 `results/*_eng15_stdout.txt`、`*_eng15_san.txt`，ignored `build-eng15/tests/`）：geom13_reuse 10,592 checks / 0 failures；negative14 4,498 / 0（含 8 flags 枚举、截断/尾随/padding/CRC/crafted）；failalloc 347 / 0。ASan/UBSan 均 `exit=0`、无报告。合成 geom13 覆盖 8 个 profile × 26 尺寸 × 多种图案（含 I422/I444/YUVA422P/YUVA444P 的语法/往返/尾块），negative14 覆盖 flags/负向；**未**跑 c99ref14 的“实际素材派生新四布局 646 条”，也未对 646 实流跑 sanitizer（限制，见 §6）。

## 3 冻结头相对来源的改动量

- `combined` → `eng`：+容器写入（c99ref15 风格）+ 4 组等价优化与守卫；`combined` 的 256 表 CRC、packed 表、gap8 剪枝、color/exact 全部保留。
- 未改：`qn_rgb_put/get` 的语法/选择规则、`qn_yuv_put/get` 的行/块语法、`qn_plan` 的 packed 选择、`qn_gh_put/get` 的位格式、flags/8 profile 表、容器头尾/CRC 覆盖范围（CRC 仍覆盖 header+payload，不含 4B 尾）。
- 头文件自包含（GCC/Clang 小端；含既有 `__builtin_ctzll`），公开 API 不变；`-DP14_NO_INTO` 仅用于 bench 插件（工程头无 `_into` API，与 review-rate14 一致）。

## 4 筛选计时（非独占，非验收）

环境/方法：WSL2 i9-9900K，GCC/G++ 16.2.1，`-O2`，标量、无 `-march=native`；perf14 `perf_driver`，`--modes public` 整图 API（每次调用 malloc/free），`--cpu 10`（lead 指定，gate 最终 GA 前窗口）；main = perf13 小集（5 samples，target 90ms，warmup 40ms，seed 1495），strat = perf14 分层集（3 samples，同 target/warmup/seed）；hw counters 可用（全部行 `hw_ok=1`）。窗口：main CSV 写于 04:09（+08:00；工具超时在写 summary 前终止，summary 由已存 CSV 重算），strat 04:11:24–04:14:11；loadavg 观测 3.25→3.04→2.76，期间其他 agent 的 driver 占用 CPU6/8/9；**非独占、短轮、main 集小**，不可作验收。证据：`results/bench_<layout>_<main|strat>.csv`、`bench_summary_all.json/.txt`、`bench_env_all_final.json`、ignored `build-eng15/logs/bench_*.log`。

### 4.1 main 小集（7/7/8/7 项；raw 25,176,552 / 10,335,248 / 17,011,956 / 11,979,530 B）

| 布局 | op | pruned MB/s | combined | eng | eng/pruned | eng/upstream | upstream | eng i/B | user i/B |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| RGB | 编 | 98.04 | 138.13 | 164.60 | 1.679 | 0.398 | qoi 417.14 | 46.42 | 16.76 |
| RGB | 解 | 206.63 | 260.78 | 322.27 | 1.528 | 0.546 | qoi 592.30 | 24.92 | 10.75 |
| RGBA | 编 | 310.02 | 724.91 | 697.19 | 2.219 | 0.745 | qoi 932.28 | 9.56 | 8.19 |
| RGBA | 解 | 556.42 | 1219.91 | 1387.63 | 2.494 | 0.735 | qoi 1888.15 | 4.60 | 4.08 |
| I420 | 编 | 73.98 | 137.27 | 137.93 | 1.897 | 0.337 | qoy 408.82 | 67.47 | 18.32 |
| I420 | 解 | 101.11 | 182.20 | 213.04 | 2.078 | 0.432 | qoy 467.34 | 28.73 | 15.75 |
| YUVA | 编 | 336.93 | 425.17 | 446.04 | 1.204 | 0.625 | qoy 706.63 | 20.51 | 11.38 |
| YUVA | 解 | 930.21 | 1172.65 | 1220.52 | 1.382 | 1.548 | qoy 857.59 | 5.48 | 8.12 |

### 4.2 strat 分层集（12/32/25/32 项；raw 203,866,488 / 51,220,004 / 95,595,682 / 52,126,010 B）

| 布局 | op | pruned MB/s | combined | eng | eng/pruned | eng/upstream | upstream | eng i/B | user i/B |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| RGB | 编 | 83.24 | 103.36 | 135.48 | 1.627 | 0.413 | qoi 326.98 | 60.29 | 18.31 |
| RGB | 解 | 167.29 | 205.29 | 240.70 | 1.439 | 0.531 | qoi 453.01 | 32.39 | 12.77 |
| RGBA | 编 | 212.96 | 351.00 | 409.97 | 1.881 | 0.483 | qoi 805.84 | 17.50 | 9.48 |
| RGBA | 解 | 373.67 | 623.21 | 747.16 | 1.915 | 0.528 | qoi 1416.01 | 9.79 | 5.29 |
| I420 | 编 | 61.29 | 113.03 | 109.95 | 1.744 | 0.306 | qoy 354.36 | 83.65 | 19.33 |
| I420 | 解 | 83.55 | 146.62 | 165.04 | 1.975 | 0.384 | qoy 429.61 | 36.82 | 17.00 |
| YUVA | 编 | 157.52 | 217.61 | 206.97 | 1.272 | 0.306 | qoy 703.51 | 42.48 | 12.25 |
| YUVA | 解 | 305.91 | 409.48 | 461.11 | 1.507 | 0.577 | qoy 797.46 | 15.58 | 9.50 |

另有 `ref`（c99ref14）与 `pruned` 对照在 CSV 中（例如 main RGB ref 编/解 86.13/121.54、I420 ref 53.37/86.63）。`eng/combined` 点估计：main RGB 编/解 1.148/1.211、RGBA 1.005/1.138、I420 1.014/1.169、YUVA 1.049/1.047；strat RGB 1.281/1.152、RGBA 1.120/1.199、I420 0.980/1.156、YUVA 0.960/1.118。即本轮新增（容器写入+批量解包/快速路径/GW 批写批读）**稳定提高解码与 RGB 编码**，I420/YUVA 编码点估计在 strat 略低于 combined（−2%~−4%，3 轮、非独占，不能判定为显著回退）；未发现等价性破坏。

### 4.3 与上游差距、剩余成本

- 相对上游（同布局同内容场景，main）：追平所需耗时削减为 RGB 编 60.2% / 解 45.4%、RGBA 编 25.5% / 解 26.5%、I420 编 66.3% / 解 56.8%、YUVA 编 37.5% / 解 **−54.8%**（main 小集解码 eng 反而更快；但 strat YUVA 解码仅 0.577×，不能据此宣称过门）。strat 上四布局编码 0.306–0.483、解码 0.384–0.577，全部低于 0.95 场景门槛。
- 指令/B 仍为上游的约：RGB 2.8×/2.3×、RGBA 1.2×/1.1×、I420 3.7×/1.8×、YUVA 1.8×/0.67×（main 编/解；YUVA 解码主集点数因小集/非独占需谨慎）。cycles/B 同向。
- 剩余成本结构（结合代码与消融）：(1) 编码侧仍逐块做 `qn_plan`/候选估长（Rice/gap8 下界/UP 比较），`qn_code`/`qn_note` 的颜色表哈希与状态维护，GW8 前必须的残差计算与状态更新；(2) 解码侧位流仍是变长符号流（tag+载荷），逐块/逐像素位提取与分支依赖，QOI 码字状态（hint/tab2/color/prev）更新；(3) 容器 CRC 对整帧两次扫描（编码一次/解码一次）与整帧内存分配（public API）；(4) 与上游 QOI/QOY 的逐像素/块内更简单状态机和更少每像素指令相比，等价标量优化只能把这套“块+预测+Rice+gap8+alpha”语法的常数降低，不能消除结构成本。
- 结论：**等价标量工程优化上限仍与上游有数倍（编）到约 1.4–2.6×（解）差距**；本轮新增后仍未接近 95% 场景门槛，更没有整体 >1。要过“每布局/每场景编解码 ≥95% 上游”的硬门槛，仅靠保持码流的标量工程优化不可行（fastpath15 的简单数据条件净上界也只有 RGB 负/ RGBA +1.4–4.2% / I420 +3.6–4.7% / YUVA +6.1–9.5%），需要新语法（批量位流/普通与异常分离/更长重复，exp15/repeat15）或 SIMD/CUDA/并行等更大改动；本报告不把筛选数据当作达标。

## 5 消融归因（引用 fastpath15 独立 2×2 筛选，已完成版）

本工作流生成并等价验证了 `pruned/packed/bitio/exact/color/combined/eng` 变体（§2）；实际计时消融由 fastpath15 在**其独立窗口**（CPU8，非独占；strat 3 轮 target 60ms/warmup 50ms；full 单轮 target 1ms）完成，结果与结论见 `research/qoi-next/fastpath15/REPORT.md` §5、`results/ablation_summary.csv`、`ablation_pairwise.csv`、`ablation_runs.json`（只读引用）。

**I420 full320 单轮**：编码 pruned 57.9 MB/s / 115.94 instr/B → bitio 100.6 / 89.37（**1.738×**，−22.9% 指令）→ exact 100.1 / 89.41（1.730×）；packed 63.5 / 115.97（1.098×，指令不变）。解码 pruned 83.2 / 67.88 → bitio 149.2 / 45.38（**1.792×**，−33.1% 指令）→ exact 151.5 / 45.38（1.819×）。

**I420 strat（3 轮，两次独立 run）** 编码：pruned 66.5/71.2 MB/s；bitio 105.2/127.3（1.582×/1.715×）；packed 69.0/72.4（1.053×/1.008×）；exact 109.2/122.6（1.640×/1.722×）；combined 113.9（1.688×，与 exact 同 I420 代码/同指令 84.4 instr/B，时序差为筛选噪声）；解码：pruned 88.3/92.2；bitio 150.8/164.8（1.728×/1.814×）；packed 82.6/90.6（0.936×/0.995×；packed 解码代码=pruned、指令同 64.33，方向不稳定 ⇒ 噪声）；exact 145.1/160.5（1.606×/1.766×）；combined 158.6（1.806×）。

**YUVA strat（3 轮）** 编码 instr/B：pruned 50.33 → bitio 45.48 → exact 45.34 → packed 50.20；解码 pruned/packed 20.00、bitio/exact 19.14。吞吐比 pruned：编 bitio 1.436×/exact 1.331×/packed 1.026×；解 bitio 1.224×/exact 1.251×/packed 0.988×。

**归因**：① **块内批量位 I/O 是唯一可复现的实质指令削减**（I420 full 编 −22.9% / 解 −33.1% instr/B；strat 1.58–1.72× 编 / 1.61–1.81× 解；YUVA 编 1.33–1.44× / 解 1.22–1.25×），必须保留；② **packed Rice 估长表单独**不削减指令（full 115.97 vs 115.94）、不影响解码（代码不使用 `qn_plan`）；编码端两次 strat 1.053×/1.008×、full 单轮 1.098×，幅度 ~0–10% 不稳定；review-rate14 的“packed 单独 0.906×”在 3 轮 strat/full 未复现，其解码对照（同代码/同指令）证明该量级为噪声；孤立 plan 微基准 packed 与 pruned base 同指令（386 vs 376）但周期略低（150 vs 170），仅编码端至多 ~5%；③ **exact≈bitio**，合并没有可证明净收益；建议保留 bit I/O，packed 表非必需（若保留需 gate 静默窗口确认 ≤5% 编码收益）；combined 的 RGB 特化收益不能外推到 I420/YUVA；④ **即使再叠加 fastpath15 的 YUV 快路径原型** `fpyuv`（exact + C3/C2-Y）与 `fpyuv_c4`（+C4 低宽度估长），I420 strat 编码 fpyuv/exact 1.054×、fpyuv_c4/exact 1.124×（instr 84.41→77.17→73.00）、YUVA strat 1.153×/1.351×（instr 45.34→35.40→31.17），仍只有 QOY 的约 0.36×/0.32×；这两个原型**未并入冻结 eng15 头**（只在 fastpath15 ignored 目录，全量等价/full 计时未完成），仅作后续工作流参考；⑤ 各筛选窗口不同（CPU8 vs 本报告 CPU10/04:09–04:14），均非独占，不能作为验收；full 单轮 n=1、full decode 仅 3 标签、YUVA full 未计时。

## 6 限制与未做

- 仅 WSL2 + GCC 16.2.1 `-O2` 标量；未测 clang/ARM/Windows；工程头用 GCC/Clang 小端内建；不保证 MSVC。
- 计时全部为非独占筛选（CPU10，其他 agent driver 同时运行，loadavg 2.8–3.5），main 小集仅 7/7/8/7 项、5 samples，strat 3 samples；不存在置信区间/多窗口复测；最终“整体/每场景 ≥95% 上游、逐流严格小、编解吞吐 > 上游”的判定由 gate15 在 lead 确认的静默窗口给出，本报告不宣称过门。
- 等价覆盖：旧四 646 + new4 + bear + strat 全部实际流；八布局合成 geom13 10,592 与 negative14 4,498；**未**跑 c99ref14 的素材派生新四布局 646 条（I422/I444/YUVA422P/YUVA444P）在本头下的实际流验证，只有合成/负向覆盖；未对 646/派生流跑 ASan/UBSan；未做随机 fuzz。
- 未采用 c99ref15 的 32 项 CRC 表（仅用其容器写入）；未做 256 vs 32 表在本头的独立计时消融；未测 prealloc/`_into` API（工程头无该 API）；未测 LZ4。
- 未改正式 c99ref/规范/C++ 工程层；本目录头为工程候选，400 行以上超出 800 参考预算、不可作为正式参考；`bench-rounds/`（用户 staged）未触碰。

## 7 复现与文件

```sh
# 在 worktree 根目录的 WSL 中；只写 ignored build-eng15 与 eng15/results
bash research/qoi-next/eng15/build.sh           # 生成 variants、driver、ref/ref15/eng/... 插件
bash research/qoi-next/eng15/run_tests.sh        # C 套件 + ASan/UBSan
python3 -B research/qoi-next/eng15/verify.py --sets strat,new4,bear,full   # 逐字节等价/回环（数分钟）
python3 -B research/qoi-next/eng15/quick_check.sh  # 轻量：strat101+new4 与 ref 对比
python3 -B research/qoi-next/eng15/bench.py --cpu 10 --tag all_final      # 筛选计时（需 lead 窗口）
python3 -B research/qoi-next/eng15/bench_summary.py                      # 从已存 CSV 重算 summary
python3 -B research/qoi-next/eng15/make_results.py                       # PROVENANCE/patch/行数
```

- 关键交付：`qoi_next.h`（冻结）、`REPORT.md`、`build.sh`、`run_tests.sh`、`verify.py`、`bench.py`、`bench_summary.py`、`make_results.py`、`quick_check.sh`、`tests/{geom13_reuse,negative14,failalloc}.c`（negative14 使用 review-rate14/recheck 已修 `i<32` 副本）、`results/{FREEZE.json,PROVENANCE.json,equiv_summary.json,equiv_agg.json,equiv_*.csv,bench_*.csv,bench_summary_all.json/.txt,bench_env_all_final.json,line_count_eng15.txt,eng15_vs_c99ref14.patch,eng15_vs_combined.patch,geom13_eng15_*.txt,negative14_eng15_*.txt,failalloc_eng15_*.txt}`。
- 编译插件命令（gate15/perf14 同口径）：`gcc -std=c99 -O2 -Wall -Wextra -Wshadow -Werror -fPIC -shared -DP14_NO_INTO -Iresearch/qoi-next/eng15 -Iresearch/qoi-next/perf14/plugins research/qoi-next/perf14/plugins/perf_qn_plugin.c -o eng.so`。
- 冻结 SHA、已验 build SHA、`.so` SHA、gate15 独立验证映射见 `results/FREEZE.json`。
