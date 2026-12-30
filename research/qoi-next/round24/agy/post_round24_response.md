### 1. 交叉验收结论：完全认可 exp24 的 No-Go 与核心判断

经核对 [REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/REPORT.md) 及原始产物（[compression_summary.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/compression_summary.txt)、[timing_rgb_compare.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/timing_rgb_compare.txt)、[timing_420_side_effect.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/timing_420_side_effect.txt)、[line_count_variants.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/line_count_variants.txt)、[block_code_identity.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/block_code_identity.txt)、[old_reject.txt](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/results/old_reject.txt)），**完全认可本次 No-Go 判定与全部结论**。实验证据链完整闭合：合成 3,070 项×3 变体/San/QEMU 0 失败，449 项 K1/K0 全量回环 0 失败，16 样本块原语 29,181 B SHA-256 与 simd17（60,612 块 AVX2/NEON）一致通过，420/422 四布局 449 项逐字节零回退且 `instr/B` 退化 +0.00%，17 份严格编译日志全为 0 B，冻结 `release22` 未受改动。对照预设门禁（[design_unified_rgb_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round24/agy/design_unified_rgb_response.md)），三条硬止损线同时触发（RGBA 逐项败 QOI **46 项** >15、`BearSheet` 输 QOI +27.2%、RGBA 吞吐较 QP 跌 **−52.7%/−64.5%** >35%），叠加 RGB 逐项胜率 90.07%（<98%）、解码 1.081× QOI（<1.10×）及行数 1,951 超标，No-Go 结论稳固无争议。

**独立代码审查附注三处原型微瑕（均不翻转 No-Go，归档备忘即可）**：
1. [qoi_unified_block_exp.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/qoi_unified_block_exp.h#L1773-L1823) 解码 `run`/UP-run 仍逐组调用含 4 次 `memset`、逆变换与转置的 `qn_rgb_store`，直接推高 `rgba_strat` 解码至 12.783 `instr/B`（高于编码 11.510）；但即便补齐紧排域 run 快路径与 RGB24 SWAR 转置，仍无法消除编码侧 −52.7% 差距及 46 项 UI/透明失利。
2. [qoi_unified_block_exp.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/qoi_unified_block_exp.h#L1965) `qoi_next_encode` 的 `ngy` 漏判 `fl==0x00`（误按 `(H+1)/2` 算，因 `8/2==4` 凑巧覆盖每组 +4 B 最坏头开销未越界），且报告称 `0x00` 含 `bit5=0x20` 表述略欠精准。
3. [bench_rgb_compare.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp24_unified_block/bench_rgb_compare.py#L84-L88) 在 `rgba_strat` 文本末行误打印了 RGB 的 0.95×/1.10× 阈值标签（`REPORT.md` 判定表已按 1.0×/1.15× 正确核算）。

---

### 2. 给用户的直接答复要点与建议

- **结论先行**：架构上**可行**（RGB/RGBA 以 32×1 六块 + K1 绿相对可逆变换并入 QNC4 语法自洽、对 420/422 零副作用），但实测数据**明确否决将其作为 E+ 双核的替代方案**；**当前 E+（release22）保持冻结不动**（与第 23 轮 [qoi-next-validation-23.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-23.md) 立场一致）。
- **四组量化否决原因**：
  1. **压缩呈结构性两极分化，UI/透明失血严重**：K1 在自然内容优势明显（rgb24 聚合较 QP −13.41%，照片 −21.99%），但缺像素级 `INDEX64`/RUN 导致离散少色与透明资产大面积逐项失败——RGBA **46/157** 败给 QOI（胜率 70.70%；`new_char_expressions` 28/28 全败且较 QP 大 68.1%，`BearSheet` 365 KB vs QOI 287 KB），`ui_icon_text` 138 项较 QP 大 16.89%，rgb24 逐项胜 QOI 仅 90.07%。
  2. **纯 C99 标量转置与解码税过重**：RGB24 仅 0.93×/0.90× QP（解码 1.081× QOI 未达 1.10×）；RGBA 较 QP 跌 **−52.7% / −64.5%**（解码仅 0.529× QOI），且 UP 依赖每帧 `3W/4W` 滚动行缓冲。
  3. **代码与规范预算无法闭合**：单核原型 **1,951 counted**（较 E+ 双核 2,132 仅省 181 行 / −8.5%）；即使合并 `sx` trait 并压缩仍需 ~1,550–1,700 行，远超 ≤800 / 1,450 线，规范预计 ≥3 页。
  4. **K1 变换不可省**：无变换 K0 退至 8.2993 bpp（较 K1 大 23.17%，接近 QOI 8.3133），无法仅靠通用平面差分取代色域适配。
- **若仍考虑推进“单引擎 v2”的条件与代价**：需显式将主目标从“纯 C99 ≤800 行/2 页全能标量”切换为“SIMD/SIMT 统一管线”：① 放宽预算至 **~1,700–1,900 行、规范 ≥3 页** 并接受行缓冲开销；② 先实测组级 AVX2/NEON 转置能否消化转置税；③ 解决 UI/透明缺字典问题——推荐**帧级双模式**（帧头切换自然图块核与 UI 像素核），避免重走 exp16 块核内嵌 B2R（50+ `instr/B`、复杂度失控）的老路。

---

### 3. 是否需要补充实验或可归档提交

**无需补充实验，可直接收口归档提交。** 尽管本轮短筛属共享主机非静默、未测 U0/U2 压缩与 30 排列 `view`，且原型解码 run 路径与 RGB24 转置留有标量优化空间，但三大核心硬门槛（RGBA 46 项败 QOI + `BearSheet`、编码吞吐较 QP −52.7%、行数 ≥1,550 破预算）均属结构性瓶颈，局部优化或补测消融不可能翻转 No-Go。建议直接编写第 24 轮总结报告（附注上述三处微瑕，无需改代码重跑），随 `research/qoi-next/exp24_unified_block/` 与 `round24/` 一并归档提交，`release22` 保持一字不动。
