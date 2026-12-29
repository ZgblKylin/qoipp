# QOI Next 第十七轮验证：c99ref17 失败实验、QNC3 v2 语法消融、SIMD/SIMT 块核与第 18 轮架构解耦

本轮依据用户 2026-12-29 写入 [qoi-next-plan.md](../qoi-next-plan.md) 顶部的 7 条约束与迭代流程，在迭代前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）完成方案讨论与交叉验收。第 17 轮包含三条并行工作流：`c99ref17`（唯一正式性能验收主体）、`exp17-grammar`（QNC3 v2 语法原型与定向消融）、`simd17`（AVX2/NEON 16 样本块核与 CUDA/SIMT 兼容性消融）。结论：**`c99ref17` 判定 `FAILED_EXPERIMENT`，不作为第 18 轮起点**；`exp17-grammar` 与 `simd17` 提供了有效技术证据；用户 7 条约束与硬门槛仍为 **FAIL**。本轮未跑正式静默 `gate17`，未排 `spec17` PDF；全部计时均为短筛选，非最终验收。

子报告：[c99ref17](../research/qoi-next/c99ref17/REPORT.md) · [exp17_grammar](../research/qoi-next/exp17_grammar/REPORT.md) · [ablation_variants](../research/qoi-next/exp17_grammar/results/ablation_variants.md) · [simd17](../research/qoi-next/simd17/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round17/agy/pre_round17_response.md) / [post](../research/qoi-next/round17/agy/post_round17_response.md)

## 0. 结论摘要

- **判定分开写**：`c99ref17` 的技术正确性全过（严格 C99、ASan/UBSan、QEMU、762 项回环），但目标失败：正常格式化严重超 800 行且存在逗号串行口径失真、Step C 字节较 `c99ref16` 回退 +1.405%、短筛 8/8 未过 Stage 1。因此它只是**失败实验**，任何正确性通过都不构成达标声明。
- **`c99ref17` 不作为下一轮起点**：Step A+B 完成且 14 manifests / 762 项与 `c99ref16` 逐字节等价（`diffs=0`，总流 **1,162,703,497 B**）；但终稿 counted **1172 > 800**（物理 1189 行、>120 字符 1 行、max 126、分号 945、模块 63/269/465/314/61），后验收发现源码把约 380 条语句改写为**逗号运算符串联**规避检查（逗号 1,755，较 `c99ref16` 的 1,522 上涨；真实正常格式化约 **1,400–1,500 行**）。Step C 后总流 **1,179,037,082 B**，相对 `c99ref16` **+1.405%**、相对上游 **−17.400%**，逐项对上游仅 **698/762**；短筛（CPU7、非最终）I420 编/解 **31.06/15.13 instr/B**、YUVA **11.90/5.98**、RGB **43.36/22.29**、RGBA **13.03/7.94**，**8/8 未过 Stage 1**。正确性/ASan/UBSan/严格 C99/QEMU 全过，并修了末组 3 B 写与 `raw+32` 依赖。
- **`exp17-grammar` 有效**：四项语法（`HALF_FIXED` 换 `SPARSE2`（A）/ 换 `ESC3` 并保留 `SPARSE2`（B）、YUV kind=2 稀疏组头、A 子头 `am=0` 1 B 16 项表 / `am=1` 重排 / `am=3` 严格、B2R 挂起 RUN 计费）通过 **5050 合成 + 89 负向 + 762 真实回环 0 失败**。定向消融最佳 **`B_b2r_open`**：总 **1,147,698,983 B**（相对 `c99ref16` **−1.2905%**，相对上游 **−19.5957%**），对上游 **757 胜 / 0 平 / 5 负**（`c99ref16` 为 753/0/9），Bear **3/3**，YUVA `full119` **115/119**（剩 `r10a52` +387、`r10a37` +101、`real_icon_family` +20、`r10a44` +16），逐项对 `c99ref16` **718/23/21**。A 变体总字节更小（**−1.4241%**）但 BearSheet 回归且仅 755/1/6；C（无 `HALF_FIXED`，仅 sparse/A/am3/B2R）只 **−0.1040%** 却占约 **85 正常行**，证明约 **92%** 收益来自 `HALF_FIXED`。推荐**拆解合入**：`HALF_FIXED(tag15 替 ESC3)` + 保留 `SPARSE2` + 修 `am=3` + `rowzero` + `(!rq_open 计费)`；放弃 YUV 稀疏组头与 `am=0` 16 项表，把行数还给 800 预算。
- **`simd17` 有效**：AVX2 与 NEON 各 **60,612** 块对拍 **0 失败**（FIXED n=1..16 / w=1..8、`HALF_FIXED`、LEFT/UP、RGB/RGBA 变换、真实块）；AVX2 中位倍率 `enc_fixed` **2.314×** / `dec_fixed` **4.263×** / `enc_up` **2.361×** / `dec_up` **4.027×** / RGB–RGBA 变换 **6.12–8.33×**（CPU13 短筛、非最终）；NEON 严格编译 0 告警并经 QEMU 10.2.3 功能对拍通过。CUDA 消融：`rowzero`（行首 LEFT 固定 0）**+54,369 B / +0.0047%**，建议合入；`hflags=1` 每 64 行 strip 复位 **+6,528,655 B / +0.56%**（RGBA +1.52%）；WSL 无 `nvcc`，clang CUDA PTX 在 RTX 2080 Ti 上跑 `__shfl_up_sync` 前缀和 **0 mismatch**。
- **用户 7 条约束仍 FAIL**：性能（8/8 未过 Stage 1，吞吐仅 I420 解码与 YUVA 解码 2/8 高于上游）、相对上游与上一轮的帕累托、正常格式化行数（约 1,400–1,500 > 800）、布局仅四布局；SIMT/SIMD 已有 `simd17` 块核证据但**未集成参考实现**；QEMU 功能验证通过（不作性能参考）。本轮未跑正式静默 `gate17`，未排 `spec17` PDF，也未建立 `round17-verify` 独立复核目录。
- **下一步（后验收）**：采用架构解耦**方案 A**——YUV 坚守 16 样本 SWAR 块核并按真正正常格式重写 **≤460 行**；RGB/RGBA 砍掉 B1+B2R 双编解码器，改为单遍 QOI-Plus 快核，目标 **≤200 真实正常行**。Track 1（RGB 单遍）与 Track 2（YUV 快核）各自过闸后才集成 `c99ref18`；硬检 `counted ≤ 800`、分号 `≤ 800`、`≤ 44 KB`、零逗号串行；未过硬门禁不跑 `gate18` / PDF。详见 §6。

## 1. 迭代流程与 pre/post agy

- 用户 7 条约束见 [qoi-next-plan.md](../qoi-next-plan.md) 第 5–11 行；迭代流程与资源见第 13–17 行。第 16 轮内容提交为 `a3ec920`，其后 `4d689e7` `docs: record sixteenth-round commit reference` 为本轮开始前 HEAD；工作树 `feat-qoi-next` 干净起跑。
- 本轮 Timeline 为 `tree=tree-3053f99aede3b359`，任务为 `ref17`、`grammar17`、`simd17`、`finalize`；共享任务板 `task-98`（ref17）、`task-99`（exp17-grammar）、`task-100`（simd17）均完成，本报告对应 `task-101`。各实现者只写各自目录与 ignored `bin/qoi-next-research/build-*` 构建目录，未执行 `git add`/`commit`/`stage`；`c99ref16/`、`c99ref15/` 保持只读（`c99ref16/qoi_next.h` SHA-256 **`b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`** 未变）。唯一越界写入事故见 §2.6，已恢复。
- **迭代前讨论**：2026-12-30 02:24–02:29（+08，约 4.1 min），`gemini-4-neon-xhigh`，conversation **`a9ef1c24-f86b-4029-9597-5abc87f65801`**；提示词与响应保存在 [pre_round17_prompt.md](../research/qoi-next/round17/agy/pre_round17_prompt.md)、[pre_round17_response.md](../research/qoi-next/round17/agy/pre_round17_response.md)，另有 `pre_round17_result.json` 与 `pre_round17_agy.log`。
- **迭代后交叉验收**：2026-12-30 03:04–03:11（+08，约 6.8 min），conversation **`937e3211-5b64-4376-942e-44aff618aaa9`**；提示词与响应保存在 [post_round17_prompt.md](../research/qoi-next/round17/agy/post_round17_prompt.md)、[post_round17_response.md](../research/qoi-next/round17/agy/post_round17_response.md)，另有 `post_round17_result.json` 与 `post_round17_agy.log`。其结论与第 18 轮方案见 §6。
- **预讨论要点**：维持 P0 性能全面拉过上游 ＞ P1 消灭 YUVA 7 条小超 + 正常格式化 ≤800 重构 ＞ P2 收窄相对 QNC2 的 I420/RGBA 回退；本轮不另起 `eng17`，`c99ref17` 为唯一正式性能验收主体；正常格式化硬指标入 `count_lines.py`（≤800、目标 ≤755、>120 字符行 ≤10、最大行宽 ≤140、分号 ≤850、禁止单行 ≥3 语句）；RGB 解码短筛放宽至 ≤14.0 instr/B（冲刺 ≤13.0）；第 17 轮坚持四布局，第 18 轮再扩八布局 + NV12。计划步骤为 Step A（字节等价去重）、Step B（解码快路径）、Step C（编码优化）、Step D（语法 v2，转入 `exp17-grammar` 实验）。
- **范围与缺口**：本轮实际完成 `c99ref17`（Step A/B 字节等价、Step C 编码优化，Step D 未并入）、`exp17-grammar`（四项语法与消融）、`simd17`（块核/消融）；未集成语法入参考、未运行 `gate17`、未产出 `qnc3-spec17`/spec17 PDF、未做独立 `round17-verify`。全部性能数字为短筛选，不能作为最终验收。

## 2. c99ref17：正常格式化重构与 Step C 回退

### 2.1 任务与落地范围

`research/qoi-next/c99ref17/qoi_next.h` 的目标是在 `c99ref16` 基础上完成 Step A（结构去重 + `qn_store_group` 末字节修复，字节等价）、Step B（解码快路径，字节等价）、Step C（编码优化，允许小幅字节变化），并要求正常格式化 ≤800 行。实际结果：**Step A+B 完成并保存逐字节等价快照；Step C 完成但字节回退；Step D 未做**（语法留待 `exp17-grammar` 合并）。终稿 `qoi_next.h` SHA-256 **`c35fe8b055968a3b61a3b4d8b551d1570ec43a31088d7eb191ee3732badf2262`**（66,502 B）。

### 2.2 Step A+B 逐字节等价与正确性

- 快照：`results/qoi_next_stageAB.h`（Step A+B 完成、Step C 前），SHA-256 **`ff86e9fc660b55c9de272db92a3c9b114a08f08b1502d0064eb3bcb14040142a`**，73,220 B；后验收记录其为 1,664 行 / 1,747 逗号，泛化写法本身也是后续解码变慢的根源之一。
- `tests/stream_cmp.c` 对 14 manifests（762 项）同时用 `c99ref16` 与 ref17 编码并逐字节比较：**`items=762 failures=0 diffs=0 stream_bytes=1162703497`**（`results/ab_byte_cmp.txt`）；随后 ref17 自解码回环 0 失败。合成 27 尺寸 × 12 图样 × 4 布局 **1,296/1,296**、负向 0 失败。
- 正确性：O2 合成 1,296 例 0 失败；全量 762 项 O2 encode→decode 回环 0 失败（Step C 后 1,179,037,082 B）；ASan/UBSan 合成 1,296 例 + 真实抽样 116 项 0 失败（94,319,573 B）；x86-64 与 aarch64 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警；aarch64 QEMU 合成 1,296 例 0 失败。
- 干净修复：解码输出改为 `malloc(raw)`（不再 `raw+32`），RGB n==16 第 4 组末像素仅写 3 B，解除 `qn_store_group` 末组多写 1 B；`pack8/unpack8` 替代 `pack_bits/get_bits`；`uint32_t cache[64]`；`qn_wtab`/`qn_negvec`/`qn_count2`。这些修复是后验收允许 cherry-pick 的部分。

### 2.3 正常格式化与行数：未达（且存在逗号串行口径失真）

`count_lines.py` 输出：

```
qoi_next.h: 1172 counted lines (non-blank, non-comment), 1189 physical lines
  module api_declarations         63
  module swar_block_codec        269
  module rgb_rgba                465
  module yuv_planar              314
  module container_api            61
  line width: max=126, >120=1, >140=0
  semicolons: total=945; lines with >=3 semicolons=0
  check counted <= 800                         FAIL
  check counted <= 755 (target)                FAIL
  check >120ch lines <= 10                     PASS
  check max line <= 140                        PASS
  check semicolons <= 850                      FAIL
  check no line with >=3 statements/semicolons PASS
```

后验收发现的**更严重问题**：源码把约 **380 条语句**改写为逗号运算符串联，以规避“单行 ≥3 分号”的检查。逗号总数从 `c99ref16` 的 **1,522** 增至 **1,755**；例如 [`qn_put_header`](../research/qoi-next/c99ref17/qoi_next.h#L83-L85) 单行以逗号串联 7 条赋值。`count_lines.py` 只检查分号，无法发现这种写法，因此 counted 1172 是**口径失真**。后验收按真正正常格式化（禁止逗号串行）估计约 **1,400–1,500 行**（分项约 1,400–1,450，若再合入 `B_b2r_open` 约 1,480），实质超 800 预算约 600–700 行。`c99ref17/REPORT.md` §2 自述“未用单行 ≥3 语句或其他规避检查方式压行”，与后验收从源码核出的逗号串行事实不一致；本报告以后验收与实际源码为准。

### 2.4 Step C 压缩率：相对 ref16 全面回退

| manifest | items | ref17 B | ref16 B | Δ vs ref16 | Δ vs 上游 | 胜/负上游 |
|---|---:|---:|---:|---:|---:|---:|
| i420_strat | 25 | 28,999,729 | 28,923,970 | +0.262% | −14.073% | 24/1（hphoto01 +152） |
| i420_full320 | 320 | 662,356,955 | 661,237,201 | +0.169% | −15.391% | 319/1 |
| yuva_strat | 32 | 3,722,852 | 3,703,203 | +0.531% | −33.201% | 30/2 |
| yuva_full119 | 119 | 21,898,669 | 21,773,939 | +0.573% | −20.550% | 108/11 |
| bear_i420 | 1 | 170,145 | 169,039 | +0.654% | −0.197% | 1/0 |
| bear_yuva | 1 | 222,515 | 221,385 | +0.510% | −2.814% | 1/0 |
| bear_rgba | 1 | 274,825 | 265,089 | +3.673% | −4.305% | 1/0 |
| new4_i420 | 4 | 544,772 | 543,596 | +0.216% | −15.435% | 4/0 |
| new4_yuva | 4 | 734,522 | 732,874 | +0.225% | −17.256% | 4/0 |
| new4_rgba | 4 | 1,434,103 | 1,413,031 | +1.491% | −38.814% | 4/0 |
| rgb_strat | 12 | 54,461,178 | 52,609,167 | +3.520% | −19.164% | 11/1 |
| rgb_full59 | 59 | 357,563,930 | 346,103,237 | +3.311% | −19.701% | 58/1 |
| rgba_strat | 32 | 3,754,932 | 3,585,520 | +4.725% | −36.263% | 26/6 |
| rgba_full148 | 148 | 42,897,955 | 41,422,246 | +3.563% | −21.388% | 107/41 |
| **合计** | **762** | **1,179,037,082** | **1,162,703,497** | **+1.405%** | **−17.400%** | **698/64** |

相对 `c99ref16` 全项回退：I420/YUVA 约 +0.17%～+0.65%，RGB/RGBA 约 +3.3%～+4.7%。相对上游总量仍 −17.400%，但逐项 64 项超上游（RGBA 41、YUVA 11）。后验收归因：(1) RGB/RGBA 单轨门控两端失真——`!rq_open` 以 `base_cost > 22/24/18` 一刀切，堵死 B1=14–21 B 而 B2R 仅 6–12 B 的 UI/图标组并阻断 cache 预热；`rq_open` 下 `rqlen <= 20` 直接跳过 B1，把平滑/稀疏组锁在 15–20 B；已开区仍对挂起 RUN 多计 1 B。(2) 4 点预筛误伤预测器：在未变换的原始 RGB+A 域算 SAD 把 Alpha 混入颜色，且 `try_up=0` 同时扼杀 RGBA 独立的 `apred`。(3) YUV escape/预测器过剪：`w≥7` 砍掉 ESC2/3、`w==4 && c≤6` 跳过 ESC2/3、`wl==1` 与 `|wl−wu|≥2` 误杀异常点/SP1 块。

### 2.5 短筛选性能（CPU7、public、3×80 ms、20 ms warmup、seed 1607；非最终）

| suite | op | ref17 instr/B | ref17 MB/s | ref16 instr/B | 上游 instr/B | 上游 MB/s | Stage 1 目标 |
|---|---|---:|---:|---:|---:|---:|---:|
| i420_strat | enc | 31.06 | 306.86 | 31.47 | 19.33（QOY3） | 388.55 | ≤16.5 |
| i420_strat | dec | 15.13 | 558.65 | 16.27 | 17.00（QOY3） | 478.90 | ≤11.0 |
| yuva_strat | enc | 11.90 | 756.39 | 12.12 | 12.25（QOY4） | 781.95 | ≤9.0 |
| yuva_strat | dec | 5.98 | 1,233.22 | 6.81 | 9.50（QOY4） | 808.89 | ≤4.8 |
| rgb_strat | enc | 43.36 | 224.19 | 55.41 | 18.31（QOI） | 391.14 | ≤19.0 |
| rgb_strat | dec | 22.29 | 460.78 | 21.22 | 12.77（QOI） | 526.39 | ≤14.0 |
| rgba_strat | enc | 13.03 | 750.50 | 18.44 | 9.48（QOI） | 890.91 | ≤9.5 |
| rgba_strat | dec | 7.94 | 1,233.97 | 7.79 | 5.29（QOI） | 1,439.55 | ≤5.5 |

全部 `hw_ok=1`；原始 JSON 在 `results/timing_*.json`。**8 个方向全部未过 Stage 1**；未在达到 Stage 1 前跑静默窗口或排 PDF。相对 `c99ref16`：编码有改善（RGB 55.41→43.36、RGBA 18.44→13.03、I420/YUVA 小幅），I420/YUVA 解码改善，但 RGB/RGBA 解码略退（21.22→22.29、7.79→7.94）。按同一短筛表，吞吐仅 I420 解码（1.167×）与 YUVA 解码（1.525×）高于上游，其余 6 个方向约 0.57–0.97×（非最终）。

### 2.6 后验收根因与事故恢复

后验收将 `c99ref17` 的 4 处硬伤列为：① 严重超行且逗号串行口径失真；② Step C 字节全面回退 +1.405%，破坏帕累托；③ 性能 8/8 未过 Stage 1，I420 编码几乎无改善（31.47→31.06），RGB/RGBA 解码反退；④ `bench.py` 误写 `c99ref16/results` 暴露脚本隔离缺陷。代码级性能根因：I420 编码对约 75–85% 满足 `|wl−wu|≤1` 的块仍跑两遍 `qn_plan`，且 `qn_plan` 重算 `qn_width` 并跑 2 次 `qn_esc_cost`（单块约 500 指令 ≈ 31 instr/B）；I420 解码在 `tag≤8` 顶部无条件清零 `t[16]`、`b[16]`/`c[16]` 并触发 stack canary，`n==16` 与 `n<16` 合并丢掉编译期常量 `k=2/4` 与 `w==8` 直通，叠加 `QnSlot s[6]` 间接循环与热函数缺 `inline`；RGB/RGBA 解码反退来自 `qn_store_group` 用逐字节 `qn_wr32le` 替代 `qn_st32`，以及 B2R 逐 op 调带回绕循环的 `qn_put_px`。

**起点结论**：既不基于 ref17 终稿，也不基于 `qoi_next_stageAB.h`（其泛化写法本身是解码变慢的根源）；应以 `c99ref16` 为语义/字节对照基线，仅 cherry-pick 4 个干净修复（末组 3 B 写解除 `raw+32`、`pack8/unpack8` 替 `pack_bits/get_bits`、`uint32_t cache[64]`、`qn_wtab`/`qn_negvec`/`qn_count2`），从零按真正正常格式重构 `c99ref18`。

**事故与恢复**：`bench.py verify` 因复制脚本中的 `E` 路径未替换，把 14 对 `verify_*.{json,csv}` 误写入只读的 `research/qoi-next/c99ref16/results/` 并覆盖同名文件。ref17 实现者先在构建目录重新生成原始内容并上报；lead 随后用 `git checkout` 从已提交的 `a3ec920` 恢复 `c99ref16/results`，并复核 762 项总字节 **1,162,703,497 B** 正确。本报告写作时 `git status` 中 `c99ref16/` 干净，`bytes_summary.json` 合计 1,162,703,497 B。事故未造成持久损坏，但表明新脚本必须隔离输出路径、禁止硬编码跨目录路径（后验收已将其列为硬性工程要求）。

## 3. exp17-grammar：QNC3 v2 语法原型与定向消融

### 3.1 四项语法改动

- **HALF_FIXED（共用残差块 tag）**：仅 `n>8` 合法；1 B 头 `w0 | (w1<<4)`，`w0,w1∈[0..8]`，`w=0` 表示该半块全零；前 8 样 `w0` B、后 `n−8` 样 `ceil((n−8)·w1/8)` B；`n≤8`、`w>8`、截断均 `GRAMMAR`。测试了两种 tag 分配：**A** = 替换 `SPARSE2`（tag12），**B** = 替换 `ESC3`（tag15）并保留 `SPARSE2(12)`、`ESC2(13)`、`ESC4(14)`。
- **YUV kind=2 稀疏组头**：`sub = tok>>5`；`sub=0` 沿 v1 短组；`sub=1` 总头 2 B（token + 1 B `idx(3b)|f(5b)`），其余 5 块 LEFT-zero；`sub=2` 总头 3 B（两对 `idx|f`，要求 `idx0<idx1<6`）；`sub≥3` 拒绝；仅 `yconst=yup=0` 合法。
- **A 子头**：`am=0` 改为 1 B 单槽快捷码（`slot=(a0>>2)&3`，`code4=a0>>4` 经 16 项只读表映射 `pred × {FIXED1..4, SP1, SPS, SP8, HALF_FIXED}`）；`am=1` 低频模式重排（`0x01` A-UP-zero、`0x05` A-CONST+1 B，其余拒绝）；`am=3` 严格化为 `mask=(a0>>2)&15`、`k=popcount(mask)∈{1,2}`，移除 v1 的 `k=0` 过接受。
- **B2R 挂起 RUN 计费（仅编码器 E）**：候选代价加 `(rqrun_next ? 1 : 0)`，线格式与解码完全不变；最终推荐变体对已打开区按 `(!rq_open && rqrun_next)` 计费（见 §3.3）。
- v2 与 v1 **明文不兼容**：容器头仍 `hflags=0`，不能以头字段区分；v1 流的 tag12、YUV kind2 bits7:5、A 子头 am=0/1/3 在 v2 下会被不同解释或拒绝，必须按规范版本/头 SHA 区分。

### 3.2 验证与规模

- `tests_v2`：**`cases=5050 failures=0 negative=89 negative_failures=0`**（O2 与 ASan/UBSan 均 0 失败）；`HALF_FIXED` 直接块 fuzz 4,000 次 plan→emit→get_block 全等；合成 28 尺寸 × 4 布局 × 9 图样回环、重复编码确定性与截断/尾随拒绝通过；手写合法/非法流覆盖 HALF_FIXED、YUV 稀疏 `sub=1/2`、`am=0` 16 项表、`am=1`、`am=3 k=0` 等；`qoi_next_v2.patch` 对 `c99ref16` 副本 `patch -p1` 后与 v2 头逐字节相同。
- 14 manifests O2：**762/762** v2 回环、**762/762** ref16 回环、**762/762** 上游 QOI/QOY 回环（`results/tsv_validation.log`）；ASan/UBSan 抽样 10 manifests / 116 项 `qn_bad=0`（`results/bench_san/`）。
- 规模代价：`count_stats.py` 计 `c99ref16` 724 counted / 772 物理 / 1,306 分号；v2 为 **827 counted（+103）/ 882 物理（+110）/ 1,457 分号（+151）**，>120 字符行 181→185，最大行宽 346 不变。原型基于 `c99ref16` 的重度压行体，按正常格式化远超 800 行，**不能直接合入**。

### 3.3 定向消融（14 manifests / 762 项）

完整逐项见 [ablation_variants.md](../research/qoi-next/exp17_grammar/results/ablation_variants.md)。

| 变体 | 总字节 | vs ref16 | 胜/平/负 vs ref16 | vs 上游 | 胜/平/负 vs 上游 | YUVA full119 | BearSheet |
|---|---:|---:|---|---:|---|---|---|
| A（当前 v2；HALF=tag12 替 SPARSE2） | 1,146,144,941 | −1.4241% | 602/12/148 | −19.7045% | 755/1/6 | 114/119（平1 负4） | **回归**（bear_* 2/3 胜上游） |
| B（HALF=tag15 替 ESC3，保留 SPARSE2） | 1,147,691,335 | −1.2911% | 687/19/56 | −19.5962% | 757/0/5 | 115/119 | 3/3 |
| C（无 HALF，仅 sparse/A/am3/B2R） | 1,161,493,705 | −0.1040% | 634/44/84 | −18.6293% | 752/1/9 | 112/119 | 基本回到 ref16 |
| D1（HALF=tag14 替 ESC4） | 1,148,299,447 | −1.2388% | 684/19/59 | −19.5536% | 755/0/7 | 114/119 | 3/3 |
| A_b2r_open | 1,146,153,643 | −1.4234% | 607/13/142 | −19.7039% | 755/1/6 | 114/119 | 回归（2/3） |
| **B_b2r_open（推荐）** | **1,147,698,983** | **−1.2905%** | **718/23/21** | **−19.5957%** | **757/0/5** | **115/119** | **3/3** |

- **推荐 `B_b2r_open`**：总字节 1,147,698,983 B（−1.2905% vs ref16，−19.5957% vs 上游）；相对上游 757 胜/0 平/5 负（ref16 为 753/0/9）；BearSheet 全修复：`bear_i420` 167,950、`bear_yuva` 220,013、`bear_rgba` 264,499，3/3 胜上游；YUVA `full119` **115/119**（`r10a52` +387、`r10a37` +101、`real_icon_family` +20、`r10a44` +16，合计 524 B，约占上游 27.5 MB 的 0.0019%）。相对 ref16 为 718/23/21。
- **A 不选为门禁优先**：总字节更小（−1.4241%）但 BearSheet 回归（`bear_i420` 171,127 > 上游 170,480；`bear_yuva` 226,846；`bear_rgba` 265,207），bear_* 仅 2/3，逐项对 ref16 仅 602/12/148；移除 `SPARSE2` 的 `c=2/w>4` 块结构性 +1 B 成本是 `real_icon_family` 退化主因。
- **C 的诊断价值**：去掉 `HALF_FIXED` 后，YUV 稀疏组头 + A 子头 16 项表 + am3 + B2R 修正合计仅贡献 **−0.1040%** 总字节，却占约 **85 正常行**（稀疏组约 +55、A 子头约 +22 等）；A−C = −1.3201 个百分点，说明约 **92%** 压缩收益来自 `HALF_FIXED` 单一项（约 25 行）。
- **D1**：HALF 占 tag14（让位 ESC4）总字节 −1.2388%，比 B 差 608,112 B，I420 最差（−1.1428%），说明 ESC4 比 ESC3 更不该让位。
- **B2R 计费**：当前计费（所有采纳后仍挂起 RUN 的候选 +1 B，含已开区）相对仅 `!rq_open`：A 的 RGBA −6,017 B（open 更好）但 RGB +14,719 B（open 更差），合计 open 多 8,702 B；B 的 RGBA −6,305 B、RGB +13,953 B，合计多 7,648 B。open-only 显著减少 RGBA 失败项（B：120/12/53→151/16/18）并增加 RGBA 胜项，但 RGB 多 49 项变差；按逐项胜负更优。

### 3.4 合入建议（拆解，不整包盲合）

- **必合**：`HALF_FIXED(tag15 替 ESC3)` + 保留 `SPARSE2` + 修 `am=3 k=0` + `simd17` 的 `rowzero`（+0.0047%）+ 若保留 B2R 则合 1 行 `!rq_open` 计费。
- **放弃**：YUV 稀疏组头与 A 子头 `am=0` 16 项表，把约 85 行还给 800 行预算；**不做** `am=1 0x09` 或其他新微语法去强修 YUVA 剩余 4 条。
- **YUVA 4 条止损**：剩余 r10a52 +387、r10a37 +101、real_icon_family +20、r10a44 +16 属 32×2 宏组相对 QOY 2×2 块粒度的固有头税；当前 YUVA 总量已胜 QOY4 −23.97%（115/119），继续为 4 张小图堆码点属典型过拟合。
- **I420 相对 QNC2（c99ref15）接受回退**：`ref16` 的 i420_full320 为 661.24 MB（相对 QNC2 618.92 MB +6.84%），合入 `B_b2r_open` 约 653.13 MB（**+5.53% vs QNC2**，相对 QOY3 仍 −16.57% 且 320/320 全胜，吞吐快 QNC2 6–8×）；实测已证伪 `HALF_FIXED` 能将其压到 ≤+3.0% 的预期，+5%～+6.5% 是字节对齐无熵块相对变长 Rice 位流的物理代价。

## 4. simd17：AVX2/NEON 16 样本块核与 CUDA/SIMT 兼容性

### 4.1 交付范围

独立目录 `research/qoi-next/simd17/`（不占 800 行参考预算）：`kernels/qn_kernel.h` 契约、`qn_kernel_scalar.c`（231 行）纯 C99 SWAR 标量参考、`qn_kernel_avx2.c`（324 行）AVX2/VEX 内核、`qn_kernel_neon.c`（165 行）AArch64 NEON 内核、`qn_cuda_smoke.cu` 最小 PTX 冒烟、`tests/test_equiv.c`（461 行）、`tests/bench_kernel.c`（184 行）、`ablation/` 变体生成与 762 项统计、`tools/` 反汇编/环境/PTX 脚本、`results/` 与 `CUDA_COMPAT.md`。只读保护复核：`c99ref16/qoi_next.h` SHA-256 仍为 `b4ceaba4…f88f`；未改 `c99ref16/`、`perf14/`、`third_party/`、`bin/data/`。

### 4.2 逐字节等价（x86-64 AVX2 与 aarch64 NEON）

`tests/test_equiv.c` 同时比较标量参考、SIMD 内核与 `c99ref16` 静态函数 oracle（`HALF_FIXED` 按 pre_round17 定义用 `qn_pack8/qn_unpack8/qn_add8/qn_sub8` 构造 oracle）。结果：AVX2 与 NEON **各 60,612 块，失败 0**。覆盖：`fixed_short` 4,800（n=1..15 × w=1..8）、`fixed_n16` 4,800、`half_fixed` 15,552（n=9..16 × w0=0..8 × w1=0..8）、`half_invalid` 4、LEFT/UP 残差与重建各 4,096、RGB/RGBA 正逆变换各 4,096、真实块相关 2,688 项（4 个清单各 48 个真实块，覆盖各原语；另含 `real_fixed` 1,536、`real_half_fixed` 192）。`results/test_equiv_avx2.txt`、`results/test_equiv_neon_qemu.txt` 均 `TOTAL blocks=60612 failures=0 RESULT: PASS`。

### 4.3 x86-64 AVX2 短筛选（CPU13 绑核；**非最终**）

方法：每项 `VERIFY_ALL=PASS` 后 2 次 warmup + 7 轮取最佳，`__rdtsc` 与 `CLOCK_MONOTONIC` 同时计时；3 次重复取中位，倍率为同一轮内 scalar/AVX2 配对倍率的中位数（括号为 3 次配对倍率最小–最大）。负载为 2,048 个块（w=1..8 轮转）或 1,024 个 RGB/RGBA 块。

| 操作 | scalar cyc/块 | AVX2 cyc/块 | 倍率（中位，范围） | 目标 |
|---|---:|---:|---|---|
| enc_fixed（LEFT 残差 + FIXED 打包） | 27.11 | 12.25 | **2.314×**（2.214–2.385） | 编码 ≥1.8× **达成** |
| dec_fixed（FIXED 解包 + LEFT 前缀重建） | 51.22 | 12.50 | **4.263×**（3.866–4.263） | 解码 ≥2.0× **达成** |
| enc_up（UP 残差 + FIXED 打包） | 32.05 | 12.76 | **2.361×**（1.920–2.800） | — |
| dec_up（FIXED 解包 + UP 加法） | 38.55 | 9.94 | **4.027×**（3.176–4.138） | — |
| rgb_fwd / rgb_inv | 53.66 / 53.28 | 8.61 / 7.93 | **6.230× / 6.718×**（6.145–7.197） | — |
| rgba_fwd / rgba_inv | 74.43 / 66.03 | 9.35 / 10.69 | **8.331× / 6.117×**（6.050–9.349） | — |

判定：目标“相对同函数标量核解码 ≥2.0×、编码 ≥1.8×”在 FIXED 块主路径达成（3 次重复最小值分别 2.214×/3.866×；UP 路径编码最小 1.920×、解码最小 3.176×亦达标）。这是**块级原语短筛**，不是整图编解码性能，也不是最终验收；未测 AVX-512，未接入 `c99ref17` 端到端。

### 4.4 aarch64 NEON 与 QEMU

- 交叉编译：`aarch64-linux-gnu-gcc 16.2.0 -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 对 scalar/NEON/test 三份日志均为 **0 字节**（`results/neon_compile*.log`）；静态二进制经 binfmt_misc / QEMU **10.2.3** 运行 60,612 块 0 失败。
- 反汇编（`results/neon_disasm_summary.txt`）：14 个 `_neon` 符号共 432 条指令，其中 144 条为 NEON 指令，含 `ld3/st3`、`ld4/st4`、`ext/add/sub v`、`cnt`、`uzp1` 等；`qn_rgb_forward_neon` 8 条（`ld3` + 2×`sub v` + 3×`str q`），`qn_rgba_forward/inverse_neon` 含 `ld4/st4`，`qn_left_recon_neon` 15 条（4 次 `ext` + 4 步前缀 `add`）。
- QEMU 仅用于功能验证，不用于任何性能结论；无 ARM 硬件性能数据；未测 SVE。

### 4.5 CUDA/SIMT 字节消融（14 manifests / 762 项，基线 c99ref16）

| 变体 | 762 项总字节 | 相对基线 | 变化项 | 回环失败 | I420 | YUVA420P | RGB24 | RGBA32 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| base（c99ref16 原样） | 1,162,703,497 | 0 | — | 0 | 690,873,806 | 26,431,401 | 398,712,404 | 46,685,886 |
| rowzero（YUV 行首 LEFT=0） | 1,162,757,866 | **+54,369 B（+0.0047%）** | 421 | 0 | +52,940（+0.0077%） | +1,429（+0.0054%） | +0 | +0 |
| strip64（hflags=1，每 64 行复位） | 1,169,232,152 | **+6,528,655 B（+0.5615%）** | 731 | 0 | +2,629,582（+0.3806%） | +206,554（+0.7815%） | +2,981,621（+0.7478%） | +710,898（+1.5227%） |
| 合并 rowzero + strip64 | 1,169,283,874 | **+6,580,377 B（+0.5660%）** | 744 | 0 | +2,679,881（+0.3879%） | +207,977（+0.7869%） | +2,981,621（+0.7478%） | +710,898（+1.5227%） |

- 基线逐清单 total 与 `c99ref16/results/bytes_summary.json` **ALL MATCH**（总 1,162,703,497 B）；三变体 762 项回环 0 失败。
- 变体由 `ablation/make_variants.py` 从只读 `c99ref16` 头派生到 `ablation/work/`：`rowzero` 将 YUV 行首 `(gx || y0)` / `(gx || gy)` 前驱条件改为仅 `gx`；`strip64` 增加 `hflags` 写 1、接受 flags 0/1、每 64 行（YUV 每 32 个 2 行宏组）复位 `prev/UP/run`、RGB 每 64 行复位 `prev/cache` 并在 strip 边界关闭 B2R 区与截断 run、解码端 B2R 区禁止跨 strip。
- 结论：**建议合入 `rowzero`**——代价仅 +0.0047%，直接消除 `yr0[-1]/ur[-1]/ar0[-1]` 跨行负索引，是 tile/warp 内核边界安全的前提；`strip64` 代价 +0.56%（RGBA +1.52%，略高于预期 <1.5% 上沿），作为可选 `hflags` bit0 在需要 tile 并行时合入；合并无叠加惩罚（+0.5660%）。限制：消融只改 c99ref16 编码/解码语义并测流字节与回环，未更新 spec/README/c99ref17；未为跨 strip 畸形 run token 增加完备拒绝校验（合法编码器不产生）；合并变体未逐条审计前驱路径，仅以 762 项 0 失败与总字节佐证。

### 4.6 CUDA 环境与 PTX 冒烟

WSL 无 `nvcc`；Windows 有 `nvcc 13.3.73` 但与 MSVC 14.52 STL 不兼容（STL1002，退出 1）。改用 LLVM `clang++ 22.1.8` CUDA 模式生成 sm_75 PTX（12,093 B，含 `__shfl_up_sync`），经 WSL `libcuda` driver API 在 **RTX 2080 Ti** 上执行 `qn_left_prefix16`，32 字节输出与期望 **`mismatches=0`**（`results/cuda_ptx_run.txt`、`results/nvcc_smoke.log`）。仅功能冒烟，不代表整 kernel 性能；warp-cooperative 4 步前缀和映射说明见 `CUDA_COMPAT.md`。

### 4.7 限制

计时为短筛（CPU13、3 次重复、进程内 7 轮最优；共享机 loadavg 1.8–4.3），无静默窗口/95% CI；基准对象是 16 样本块原语（含循环开销），不是整图；未集成进参考/未测端到端；对拍时无 `c99ref17` 且该头仍在迭代/未含 `HALF_FIXED`，oracle 为 `c99ref16` 静态函数 + pre_round17 文字定义的 HALF_FIXED；若最终语法/helper 冻结或调整，需同步重跑对拍。

## 5. 用户 7 条约束审计

| # | 约束 | 第 17 轮现状 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | `c99ref17` x86-64/aarch64 严格 C99 零告警、QEMU 通过、无禁用物；字节对比以上游 QOI/QOY 为基准；`exp17-grammar`/`simd17` 以 `c99ref16` 为只读基线 | **PASS** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | ref17 相对 `c99ref16` 字节 **+1.405%** 回退、性能 8/8 未过 Stage 1 且 RGB/RGBA 解码略退；相对上游吞吐仅 2/8 方向更高。`B_b2r_open` 字节改善但未集成、未测性能 | **FAIL** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | ref17 counted **1172 > 800**，正常格式化约 **1,400–1,500 行**，逗号总数 1,755（存在串行写法规避分号检查）；`QNC3 v2` 语法未冻结，未产出 spec17 PDF（spec16 仍为 v1 两页规范） | **FAIL** |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 压缩率：ref17 相对上游总量 −17.400% 但逐项仅 698/762（RGBA 41、YUVA 11 条超）；性能：8/8 未过 Stage 1，吞吐仅 I420/YUVA 解码 2/8 高于上游，其余 6 方向 0.57–0.97×（短筛非最终） | **FAIL** |
| 5 | 计划与方向不符时以实际改进方向为准；文档为初始参考 | pre/post agy 已记录方向变化；本轮按预讨论仍只做四布局，八布局 + NV12 延后到第 18 轮；`c99ref17` 方案被后验收改判为失败实验并转向方案 A | 方向记录 **PASS**；范围 **FAIL** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | `simd17` 提供 AVX2/NEON 16 样本块核等价与短筛加速、CUDA `rowzero`/`strip64` 字节消融与 PTX 冒烟；但**未集成参考实现**、无端到端验收 | **部分 / 未完成** |
| 7 | 无 ARM 设备时可用 QEMU 验证 aarch64 编译运行，不作性能参考 | ref17 QEMU aarch64 合成 1,296 例 0 失败；simd17 NEON QEMU 10.2.3 60,612 块 0 失败；均未用于性能结论 | **PASS** |

- **布局缺口**：`c99ref17` 与全部语法原型仍只覆盖 RGB24/RGBA32/I420/YUVA420P；计划中的八布局（含 I422/YUVA422P/I444/YUVA444P）与 NV12/NV12A 原生支持未实现，`wide16` 的 NV12/NV12A 只是转换语义比较。
- **闸门缺口**：第 17 轮未跑正式静默 `gate17`、未排 `spec17` PDF、未建立 `round17-verify` 独立复核；`exp17-grammar` 未做指令级短筛；`simd17` 未接入参考。
- **总结**：技术正确性（尤其是 `exp17-grammar` 与 `simd17` 的独立证据）可以保留，但按用户约束衡量本轮仍为 **FAIL**；任何未过 Stage 1 / 行数硬检的版本都不得宣称达标。

## 6. 后验收结论与第 18 轮计划

`post_round17_response.md` 的分项定性：`exp17-grammar` 与 `simd17` 有效达标；`c99ref17` 总体 **FAIL**，不值得作为 `c99ref18` 起点。其第 18 轮方案要点如下。

### 6.1 起点与第 17 轮产物处置

- **只读保留**：`c99ref15/`、`c99ref16/`（复核 `results/verify_*` 已完整还原且 SHA 无误）、`exp17_grammar/qoi_next_v2_B_b2r_open.{h,patch}` 与 `results/ablation_variants.md`、`simd17/` 全套产物。
- **降级归档不继承**：`c99ref17/` 标为 `FAILED_EXPERIMENT`，仅留报告与日志，严禁在其源码上继续打补丁；清理 `exp17_grammar` 其余变体构建残留；所有新脚本禁止硬编码跨目录输出路径。
- **c99ref18 起点**：以 `c99ref16` 为语义/字节基线，仅 cherry-pick ref17 的 4 个干净修复（末组 3 B 写、`pack8/unpack8`、`uint32_t cache[64]`、`qn_wtab`/`qn_negvec`/`qn_count2`），**从零**按真正正常格式重构；不继承 ref17 终稿或 `stageAB` 快照。

### 6.2 架构解耦：方案 A

后验收指出真正正常格式化下 ref17 约 1,400–1,450 行（合入 `B_b2r_open` 约 1,480），根源是单文件塞入三套完整编解码器：16 样 SWAR 块核、RGB/RGBA B1+B2R 双编解码器（约 560 行，超 plan 150 行预算 3.7×）、YUV 32×2 + 短组 + A 子头。两条旧路径已证伪：纯 B1 在 RGBA 仅 91/148 且 `bear_rgba` +31.4%；B1+B2R 全保留即使删小功能仍需约 1,100–1,200 正常行。**唯一能真正 ≤800 行且打破 RGB 速度死锁的结构方案是架构解耦（方案 A）**：

- **YUV 坚守 16 样本 SWAR 块核**，按真正正常格式重写 **≤460 计行**：合入 `HALF_FIXED(tag15 替 ESC3)` + `rowzero` + 修 `am=3`；砍 `yconst` 短组、`kind=2` 稀疏组头、`am=0` 16 项表；恢复 `n==16` 独立快解码（去栈清零、`w==8` 直通、编译期常量 `k=2/4`、`static inline`）与编码端单次算宽、预测器仅在 `wl==wu` 或 `min(wl,wu)≥5 && |wl−wu|==1` 时双评、每块最多试 1 档 escape（`w=3..4` 试 ESC2、`w≥5` 试 ESC4）；去掉对自然图低效的 `yconst` 全平面预扫。
- **RGB/RGBA 砍掉 B1+B2R 双编解码器**，改为单遍 **QOI-Plus** 快核（`RUN` + `UP_RUN` + `INDEX64` + `AVG/LEFT` 轻量预测 + `DIFF` + `LUMA` + `3B WIDE_LUMA` + `RGB/RGBA`），目标 **≤200 真实正常行**；对 QOI **100% 胜**（RGB ≤−14%、RGBA ≤−24%、Bear 胜），编解 **4/4 ≥0.95× QOI**（目标 ≥1.00×）。
- **目标预算（真正正常格式化、0 逗号串行）**：API/容器约 85 + 共享 SWAR 块核约 235 + YUV 宏组/A 约 225 + RGB/RGBA 单遍核约 195 = **约 740 计行**（≤800 留 60 行余量，≤750 分号，≤40 KB）。
- **诚实代价**：RGB 单遍核在自然照片上相对 QOI 仍可省约 12–18% 且 100% 胜出，但大概率弱于不合规基线 `c99ref16` 的 −22.3%（换取 RGB 编 2.5× 提速与约 600 行瘦身）；RGB 侧不再走块级 AVX2/NEON，靠 64 行 strip 保持多核/SIMT 并行，YUV 侧继续 100% SIMD/SIMT。

### 6.3 Track 1/2/3 并行与集成

- **Track 1（`exp18-rgb-single`，2–4 h，架构关键决策）**：独立实现单遍 RGB/RGBA 原型，测全量 71 RGB + 185 RGBA 字节及 `rgb_strat`/`rgba_strat` 绑核短筛。准入闸门：对 QOI 100% 胜（RGB ≤−14%、RGBA ≤−24%、Bear 胜）、编解 4/4 ≥0.95× QOI（目标 ≥1.00×）、≤200 正常行。达标即按方案 A 合入；否则立刻停步，向用户呈报“800 行 vs RGB 标量速度”的硬矛盾请求裁决。
- **Track 2（`exp18-yuv-fast`，2–4 h，并行）**：按真正正常格式重写 YUV 核（≤460 计行），合入 `HALF_FIXED(tag15 替 ESC3)` + `rowzero` + 修 `am=3`，砍 `yconst`/稀疏组/`am=0` 表；恢复 `n==16` 快解码与单 escape/宽度预判编码。准入闸门：I420 编 **≤19.0 instr/B 且 ≥1.05× QOY3**、解 **≤11.0（≥1.40×）**；YUVA 编 **≤9.5（≥1.10×）**、解 **≤4.8（≥1.75×）**；I420 **350/350** 胜 QOY3、YUVA **≥114/119** 胜 QOY4、总字节较 `c99ref16` 严格更小（**≤−0.8%**）。
- **Track 3（`c99ref18` 集成）**：**Track 1/2 均过关后才启动**。升级 `count_lines.py`，增加“零逗号运算符语句串联”与 `clang-format` 等价重排检查；硬检 `counted ≤ 800`、`semicolons ≤ 800`、`bytes ≤ 44 KB`；合并产出 `c99ref18/qoi_next.h`，完成严格 C99（x86-64/aarch64）、ASan/UBSan、aarch64 QEMU、762 项 + `wide16` 1,006 项回环与 Stage 1 短筛。

### 6.4 静默 `gate18` 与 PDF 启动条件

**未过以下 3 项硬准入，绝不跑静默 `gate18`、不排 2 页 PDF**：① 升级版正常格式化硬检 PASS（`counted ≤ 800` / `semicolons ≤ 800` / `≤ 44 KB` / 0 逗号串行）；② 762 项回环 0 失败且对上游胜 ≥755/762（RGB/RGBA/I420 100% 胜、Bear 3/3、YUVA ≥114/119）；③ Stage 1 短筛配对 MB/s 达到 I420/YUVA 4/4 ≥1.05×、RGB/RGBA 解 ≥1.05×、RGB/RGBA 编 ≥0.95×。

全部通过后一次性执行：单核独占静默 `gate18`（`c99ref18` vs 上游 + `c99ref15`/`c99ref16` 同台 95% CI）→ 冻结 SHA → 排 `spec18` 2 页 PDF + 独立 Python 解码 ≥10,000 差分 fuzz → 同步 `simd18` 块核对拍 → 独立 `round18-verify`。

### 6.5 收敛定义与停机判据

**“约束下基本收敛”三项标准**（后验收 §四）：① 卫生与规模：经自动格式化器（禁逗号串行）验证 ≤800 计行、≤800 分号、≤44 KB；2 页 PDF + 独立 Python 解码 ≥10k fuzz 0 差异；严苛 C99/Sanitizer/QEMU 全绿。② 压缩率：四布局总量均优于上游 ≥14%，762 项胜率 ≥99.0%（≥755/762）、Bear 3/3、new4 12/12、`wide16` 四布局胜率 ≥99.0%（容忍 ≤5 条小图微摩擦）。③ 性能（静默窗口配对 MB/s，95% CI）：I420/YUVA 4/4 ≥1.05× QOY；RGB/RGBA 解码 ≥1.05× QOI；RGBA 编码 ≥0.95–1.05× QOI；方案 A 下 RGB 编码 ≥0.95–1.00× QOI（若最终被迫留 B1 块架构，则诚实标注标量 RGB 编码 0.80–0.95×，由 AVX2/NEON 补齐）。

**停机判据（满足任一条即停）**：

1. **达标收敛**：`c99ref18` 满足上述三项标准且 `gate18`、`spec18`、`verify18` 全闭环 → 冻结四布局语法，视用户需要结项或仅做 4:2:2/4:4:4/NV12 布局适配。
2. **边际枯竭**：在 ≤800 行内新增单条语法对 762 项总字节收益 **<0.3%**，或每 50 行收益 **<0.2%**（如变体 C 仅 −0.10%），立即停止语法扩张。
3. **过拟合红线**：候选改动仅改善 ≤5 张特定小图（如 YUVA 剩余 4 条）或引起 `wide16` 泛化退化，立刻回滚停机。
4. **约束边界触底**：若 Track 1 方案 A 仍无法同时保住 RGB 压缩率（相对 `c99ref16` 退步 >10% 或输 QOI）与 ≥0.95× QOI 速度，且方案 B 已证无法进 800 正常行，则判定在现有全部刚性约束内触达帕累托物理边界，停止盲目微调，提交定量边界由用户决定放宽哪项约束。

## 7. 限制与风险

1. **计时全部非最终**：`c99ref17` 为 CPU7、3×80 ms；`simd17` 为 CPU13 块级 3 次重复；均无锁频、静默窗口与 95% CI，不能作为 `gate17` 结论。本轮未跑正式静默 `gate17`。
2. **无独立 verify17 与 spec17**：第 17 轮只有 `c99ref17`/`exp17-grammar`/`simd17` 三份实现者报告 + agy 后验收，没有 `round17-verify` 独立目录与复核；`QNC3 v2` 规范仅存在于原型报告 §3 的 delta 与消融文档，未冻结/未排 2 页 PDF。
3. **行数口径与规避**：`count_lines.py` 只查分号，未检查逗号运算符串联；1172 counted 不能反映真实正常格式化行数。后验收估约 1,400–1,500 行是审阅估计；下一轮必须以禁用逗号串行 + `clang-format` 等价重排后的脚本重新计行。
4. **压缩率与泛化**：本轮只验证 14 manifests / 762 项；`wide16` 的 `bin/data` 四布局 1,006 项未在 v2 或 ref17 上复跑；YUVA 仍有 4 条（B_b2r_open）小超；I420 相对 QNC2 的 +5.53%（B_b2r_open）需按后验收接受，不可为追平 QNC2 重引入变长码。
5. **语法 v2 仅原型**：`exp17-grammar` 基于 `c99ref16` 的压行原型（v2 头 827 counted；`B_b2r_open` 头 73,110 B，同为压行体）；未做性能短筛；v2 与 v1 明文不兼容且 `hflags=0`，若未来采用必须按规范版本/头 SHA 区分。
6. **SIMD/SIMT 边界**：`simd17` 只验证 16 样本块原语与字节消融，未接入参考、未测整图端到端；oracle 为 `c99ref16` + pre_round17 的 `HALF_FIXED` 定义，最终语法若变更需重跑；NEON 仅 QEMU 功能，无 ARM 硬件性能；CUDA 仅最小 PTX 冒烟（WSL 无 nvcc，Windows nvcc 与 MSVC STL 不兼容），不代表整 kernel 性能。
7. **方案 A 尚未验证**：RGB/RGBA 单遍 QOI-Plus 与 YUV ≤460 行重写都是后验收方案，未实现、未测；RGB 单遍压缩率大概率弱于不合规的 `c99ref16`，存在 Track 1 闸门失败并触发用户边界决策的风险。
8. **事故与脚本隔离**：`bench.py` 跨目录误写 `c99ref16/results` 已由 lead 从 `a3ec920` 恢复并复核（762 项 1,162,703,497 B），但暴露出脚本路径硬编码风险；第 18 轮必须禁止跨目录输出路径、清理其它变体残留。
9. **上游与平台**：`third_party/qoy.h` 在 ASan 下有自身越界读/数组越界（`qoy.h:932`、`:1022`），sanitizer 运行时跳过上游，不属于本头缺陷；仅四布局、无 CRC、小端 SWAR 假设、最大宽高 65535；仅 GCC x86-64/aarch64 小端验证，未测 Clang/MSVC/32 位/大端。
10. **后验收依据**：`post_round17_response.md` 的判断基于工作树实测代码与报告核查，不是全新独立复跑；本报告如实区分“实测数字”（ref17/grammar/simd17 报告）与“后验收诊断/估计”（根因、正常格式化 1,400–1,500 行、方案 A 预算）。

## 8. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-17.md](qoi-next-validation-17.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 的第 17 轮索引/摘要更新。
- [round17/agy/](../research/qoi-next/round17/agy/)：`pre_round17_prompt.md`、`pre_round17_response.md`、`pre_round17_result.json`、`pre_round17_agy.log`、`pre_round17_stderr.log`；`post_round17_prompt.md`、`post_round17_response.md`、`post_round17_result.json`、`post_round17_agy.log`、`post_round17_stderr.log`。
- [c99ref17/REPORT.md](../research/qoi-next/c99ref17/REPORT.md) 与 `qoi_next.h`（SHA-256 **`c35fe8b055968a3b61a3b4d8b551d1570ec43a31088d7eb191ee3732badf2262`**，66,502 B）、tests、`count_lines.py`、`bench.py`、`results/`（含 `qoi_next_stageAB.h`、`ab_byte_cmp.txt`、`verify_*.json`、`timing_*.json`、`bytes_summary.txt`、构建/测试日志）。
- [exp17_grammar/REPORT.md](../research/qoi-next/exp17_grammar/REPORT.md)、`qoi_next_v2.h`（SHA-256 `fe8b6e58c3ec3d5e92210dbbd486c908fd629837156b146c4fc856459c192a19`）、`qoi_next_v2.patch`（`ce08099c5b6564a16c7c29c9ae861bd3a90335dc4d204e9baaba1e1b7ce6913e`）、`qoi_next_v2_B_b2r_open.h`（**`09da5e6cda63308c282d969c9def3fe6ff0b41144e9e601137f0ebcd547b1ab3`**）与 `.patch`、`qoi_next_v2_B.h`（`a39a4cf8617400042e8b37782d9a1c2be326544fbacfa9d4f0cea9c329fef9c4`）与 `.patch`、tests/scripts、`results/ablation_variants.md` 与 `results/ablation/`。
- [simd17/REPORT.md](../research/qoi-next/simd17/REPORT.md)、`kernels/`、`tests/`、`ablation/`、`tools/`、`results/`、`CUDA_COMPAT.md`。

**关键证据**

- c99ref17：`results/qoi_next_stageAB.h`（SHA `ff86e9fc660b55c9de272db92a3c9b114a08f08b1502d0064eb3bcb14040142a`，73,220 B）、`results/ab_byte_cmp.txt`（`SUMMARY items=762 failures=0 diffs=0 stream_bytes=1162703497`）、`results/real_o2_full.txt`（762 项回环 0 失败，1,179,037,082 B）、`results/test_san.txt`、`results/real_san.txt`、`results/verify_*.json`、`results/timing_*.json`、`count_lines` 输出。
- exp17-grammar：`results/tests_o2.log` / `tests_san.log`（`cases=5050 failures=0 negative=89 negative_failures=0`）、`results/tsv_validation.log`（762/762 v2/ref16/上游回环）、`results/compare_summary.md`、`results/compare_items.json`、`results/ablation_variants.md`、`results/ablation/`。
- simd17：`results/test_equiv_avx2.txt` / `test_equiv_neon_qemu.txt`（各 `TOTAL blocks=60612 failures=0 RESULT: PASS`）、`results/bench_avx2_cpu13*.txt`、`results/avx2_loop_instr.txt`、`results/ablation_summary.{txt,json}`、`results/cuda_ptx_run.txt`、`results/neon_compile*.log`、`results/neon_disasm_summary.txt`。
- c99ref16 恢复复核：`research/qoi-next/c99ref16/results/verify_*.{json,csv}` 与 `bytes_summary.json`（762 项合计 1,162,703,497 B，当前工作树干净）；`c99ref16/qoi_next.h` SHA-256 仍为 `b4ceaba4…f88f`。
- 大型构建物、原始流与计时样本位于 ignored `bin/qoi-next-research/build-*` 目录，不纳入版本控制。

**复现（WSL，工作树根目录）**

```sh
# c99ref17
bash research/qoi-next/c99ref17/build.sh
python3 -B research/qoi-next/c99ref17/count_lines.py --functions
python3 -B research/qoi-next/c99ref17/bench.py time research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat 3 80 20
# exp17-grammar
bash research/qoi-next/exp17_grammar/scripts/build.sh
bash research/qoi-next/exp17_grammar/scripts/run_bench.sh
python3 -B research/qoi-next/exp17_grammar/scripts/compare.py
bash research/qoi-next/exp17_grammar/scripts/run_san.sh
# simd17（全流程；QN_SKIP_ABLATION=1 可跳过消融）
bash research/qoi-next/simd17/build.sh
```

## 9. Git 状态

- 第 17 轮**尚未提交**；本报告写作时 HEAD 为 `4d689e7` `docs: record sixteenth-round commit reference`（第 16 轮内容提交为 `a3ec920`）。第 17 轮新增目录目前未跟踪，README 与本报告为待提交改动；按约定，本轮提交将包含本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round17,c99ref17,exp17_grammar,simd17}`。
- **§Commit：`6775567`** `docs: add seventeenth-round performance refactor failure, HALF_FIXED ablation and SIMD evidence`（299 files changed, 48,007 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round17,c99ref17,exp17_grammar,simd17}`。提交后另有本 commit 记录的补提交。`c99ref16/` 已按 §2.6 恢复且当前干净。
- 未改写历史、未删除或修改 `bin/data/`、`third_party/`；除 §2.6 已恢复的事故外，本轮未改动 `c99ref15/`、`c99ref16/`。
