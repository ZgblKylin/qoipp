# QOI Next 第十五轮 repeat15 REPORT：Alpha 重复结构收益与代价（BearSheet + 全部 Alpha 失败项）

- 任务：Timeline 'tree-21b19fe07dab03c8' / 'repeat15' / 共享 'task-87'（lead 分配）。工作树 E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next），分支 feat-qoi-next，HEAD 15b9eee（第十四轮已提交）。
- 写入范围：仅 research/qoi-next/repeat15/ 与 ignored bin/qoi-next-research/build-repeat15/。未修改 round14-alpha/、c99ref14/、copy799/、qnc2-spec14/、已 staged 的 bench-rounds/、其他 agent scope；未 git add/commit/stage；未新增正式操作码，未改 0x15/copy799 或规范。
- 输入（只读）：round14-alpha/REPORT.md 与结果/脚本；review-rate14/REVIEW.md、review-ablation14/REVIEW.md；c99ref14/REPORT.md、qnc2-spec14/REPORT.md、perf14/REPORT.md、round14-verify/REPORT.md；bench-rounds/SUMMARY.md、reports/ablation-*.md；copy799/ 数据。实际流由 bin/qoi-next-research/build-alpha14/bin/qn14（头 SHA c514d01a…92f5）重编并逐项核对期望 bytes/SHA 与 raw 回环。
- 口径：**实际** = 实际 QNC2 0x15 流的逐位/逐块解析或实际原型码流；**模型** = 在明确写出的实验 token 成本模型下，对现有实际块 bit 的精确扣减，不是正式语法；**原型** = 独立实验格式 QNRB（新 magic/显式区域表），已验证回环，但**不是 QNC2 语法，不能与正式 0x15 直接比较**。本轮不做最终计时/吞吐/指令数结论；不涉及 SIMD/CUDA/集成；没有修改正式实现或规范。

## 0. 结论摘要

1. **方案 1（更长块级 RUN）对 BearSheet 与全部 15 个 Alpha 失败项回收 0 B。** BearSheet 每个 16-sample 全块的行块数最多 64（Y/A），U/V 32；15 项中最大行块数 155（r10u07），全部 zero-RUN 的最大计数 67（r10u07），计数 >256 的 token 在 16 条流中为 **0**。把 8-bit 计数加宽到 16-bit 只会让 BearSheet 每 token +8 bit（15,141 tokens → +15,141 B）；把计数改成 gamma 可让 BearSheet 少 25,365 bit=3,170.625 B，但在 r10u07 反而 +2,240 bit，且改变计数语法，远不足以覆盖 33,103 B。**该方案没有依据。**
2. **方案 2a（单平面跨行零残差 RUN，携带行末值）**：在 BearSheet 上精确回收 **7,934.5 B**，占 33,103 B 差额 **23.97%**、占 38,564.875 B 乐观上界 **20.57%**；全部 15 个 YUVA 失败合计 11,548.875 B。它需要行首携带值的语义和新 profile/flag；即使按 1-bit/跨行 run 成本加回也仅约 7.4 KB，**单独无法覆盖差额**。
3. **方案 2b（单平面跨行二维常量区域 RUN）是唯一接近 BearSheet 差额的单平面改动。** 对“连续编码行中相同 x 区间、相同值、水平 16-block 常量区段”按行向堆叠，使用明示 inline token 模型（5-bit escape + 2-bit 值模式 + γ(w)+γ(h)+可选 8-bit 值）：BearSheet 实际块 bit 中 2,386 个区域被采用，回收 **32,442.625 B**，占差额 **98.00%**、占 repeat 乐观上界 **84.12%**；仍差 **660.375 B**（命中 85.8% 阈值需回收 33,103 B=85.84% 上界，模型只到 84.12%）。若把 escape 压到 3-bit（lean 模型），回收 33,060.125 B（99.87%、上界 85.73%），仍差 **42.875 B**。**结果对 token 头和分解方式只有亚 KB 级余量，不是稳健的翻盘。**
4. **QNRB 实际码流原型（行向分组，显式区域表）16/16 回环通过。** BearSheet 262,061 → **231,257 B**，实际回收 **30,804 B**（差额覆盖 **93.06%**、上界 79.88%），仍比 QOY4 228,958 B 大 **2,299 B**。原型表成本 56,750 bit=7,093.75 B（23.79 bit/区域），高于 inline 模型 43,638 bit（18.29 bit/区域）；这正是“区域 token 位置/维度/值信令”的真实代价。**不能把模型 32.44 KB 当成已实现收益。**
5. **方案 3（多平面共享重复区域）**：以像素矩形完全对齐的 S2b 已用区域合并，BearSheet 全平面共享模型最大增量 **1,489.625 B**（779 个矩形；Y+A 529 个=1,127.375 B，U+V 241 个=324.875 B，其余 9 个=37.375 B）。但 Y+A 共享必须跨 Y→U→V→A 单遍输入协调：按排序区域表（显式 y0/x0/w/h/值）成本计，Y+A 净收益 **−121.125 B**（不可行）；扣除纯 Y+A 对后剩余 362.25 B（其中仅 U+V 为 324.875 B，其余为含 Y 的三平面共享；严格不含任何 Y+A 组合为 331 B），需要 U/V 区域历史/workspace，仍然让 BearSheet 差 **298.125 B**（仅 U+V 则差 335.5 B）。只有把 Y+A 共享按零协调成本计入，S2b+S3 模型才到 33,932.25 B（差额 102.51%、上界 88.0%，翻盘 829.25 B）——**该 102.5% 依赖未计入的单遍/workspace/表成本，不作为可实现结论。**
6. **对其他 Alpha 失败项**：S2b 行向模型在 15 个 YUVA 失败项中共 **9/15 项**可覆盖各自 Δ（真实原型同为 9/15），其余 6 项（real_icon_family、r10a37、r10a41、r10a44、r10a52、r13n00）仍大于 QOY4；S2b+S3 全共享模型 10/15（仅 r13n00 被“全共享”翻盘），仍有 5 项失败。15 项合计：Δ=47,689 B；S2b 模型总回收 49,065.5 B、QNRB 原型 46,681 B（聚合剩 +1,008 B）。但用户硬门槛是每条流严格小于上游，**聚合不够**；原型仍有 6 条失败，乐观全共享模型仍有 5 条失败。
7. **隐藏颜色与全分辨率 A 均保持。** 方案只在解码后的实际 Y/U/V/A 平面块上重排/省略重复块，区域值用实际值（模式 0/1/2/3，模式 3 显式 8 bit），不假设透明区固定为 Y=16/U=V=128/A=0；QNRB 原型对全部 16 条流逐字节回环（含隐藏 RGB 非零的 r10a31…r11a12 与 r13n00 隐藏 RGB=0），A 仍是全分辨率平面。未改 straight/预乘或数据生成。
8. **兼容性与实现代价**：0x15 的 tag=15 扩展空间已用满（ext=0 zero-RUN 8-bit 计数；ext=1 的 inner=0..14 为 legacy UP、inner=15 为 gap8+pred），没有免费码字可插入区域 token；正式采用必须新增 profile/flag 或重排块语法。原型使用新 magic QNRB + 显式区域表，旧 0x15 decoder 不能解；新 decoder 可继续解旧 0x15/copy799 流。参考实现 c99ref14 为 799 counted（800 预算仅余 1 行），加入区域编码器/解码器/表/workspace 远超预算；编码需要前瞻或预扫描，解码需要 pending 区域状态/覆盖表；方案 3 还要求跨平面协调/缓冲或两遍，均未在参考中实现。**本轮不建议改标准或增加任何正式操作码；也不建议把重复区域描述列为即将入规范的小改动。**
9. **固定历史/QOY 式共享区域的快速反证**：BearSheet 的 32×2 像素宏块（对应 1 个 U/V 16-block、4 个 Y-block、4 个 A-block）中 81.4% 四平面全常量、80.57% 等于上一行、74.00% 等于前一光栅宏块；但这些宏块**当前**块 bit 合计仅 28,723.2 B（equal-up，8.704 bit/宏块）、22,735.9 B（equal-prev，7.501 bit/宏块）。QOY 式每宏块共享 token 需要 token+历史索引/控制，很难低于 7–9 bit；固定历史/单遍成本未计入时也不能证明收益。详见 [tile_history.csv](results/tile_history.csv)。

## 1. 输入、复现与失败集

- 16 条流（15 个 YUVA 0x15 失败项 + 参考对比 r11a10 YUVA）由 scripts/encode_failures.py 用 qn14 重编；16/16 bytes/SHA 与 round14-alpha/results/failure_codecs.csv 期望一致，raw SHA 与 items.tsv 一致，回环 raw 相等。
- BearSheet r13n00：1024×2048，YUVA420P，实际流 262,061 B（SHA-256 f827320f…4e92），QOY4 228,958 B（af05fd78…efdd），QOY3 170,480 B，Δ=+33,103 B；与 round14-alpha §3 逐项对账一致：YUV 193,157.25 B 对 QOY3 有效载荷 170,458（+22,699.25），A 68,890.25 B 对显式 alpha 58,412（+10,478.25），头尾/补齐 −8.5，联合 RUN 66 B 只在等价式中出现；隐藏 RGB 非零像素 0，全透明色度 459,952 样本全 U=V=128。
- 解析复用 round14-alpha/scripts/alpha_ledger.py 的 0x15 位级解码器（只读导入），并核对：全部平面 bits 和 = payload bits（2,096,380），rows+blocks = payload bits，CRC/padding 通过，解码 raw == 原始 raw。BearSheet 行/零 RUN/tag0 重新得到与 round14-alpha 相同值（row 4,712；zero-RUN 196,833 bit/15,141 tokens；tag0 111,686 bit/21,424 blocks；repeat upper 38,564.875 B）。
- 15 个 YUVA 失败项合计：QNC2 438,203 B vs QOY4 390,514 B，Δ=47,689 B；其中 r13n00 33,103 B（69.4%），其余 14 项 14,586 B。r11a10 的 RGBA 失败 +37 B 属 0x24 语法（无 Alpha 平面，RUN/COPY_UP/MASK 机制），不在本轮重复结构范围；其 YUVA 路径为 −294 B 胜出（保留在表中作为参照）。

## 2. BearSheet 实时重复账

实际流逐平面：

| 平面 | coded 行 | const runs/行/bit | repeat runs/行/bit | zero tokens | zero blocks | zero bits | max c | tag0 left blocks/bit | tag0 up blocks/bit | 常量块当前 bit |
|---|---:|---|---|---:|---:|---:|---:|---|---|---:|
| Y | 1,346 | 8 / 700 / 172 | 2 / 2 / 6 | 5,408 | 63,145 | 70,304 | 56 | 4,611 / 18,444 | 2,744 / 24,696 | 109,961 |
| U | 676 | 8 / 348 / 158 | 0 | 1,713 | 12,319 | 22,269 | 28 | 2,519 / 10,076 | 894 / 8,046 | 40,506 |
| V | 676 | 8 / 348 / 158 | 0 | 1,711 | 12,310 | 22,243 | 28 | 2,523 / 10,092 | 940 / 8,460 | 40,416 |
| A | 1,348 | 8 / 700 / 172 | 0 | 6,309 | 69,050 | 82,017 | 56 | 6,573 / 26,292 | 620 / 5,580 | 116,499 |
| **合计** | **4,046** | **32 / 2,096 / 660** | **2 / 2 / 6** | **15,141** | **156,824** | **196,833** | **56** | **16,226 / 64,904** | **5,198 / 46,782** | **307,382** |

- 行 bit 合计 4,046（coded）+660（const）+6（repeat）=4,712；块 bit 合计 2,091,668；两者=2,096,380。repeat upper = zero-RUN 196,833 + tag0 111,686 = 308,519 bit = **38,564.875 B**（与 round14-alpha 一致）。
- zero-RUN token 计数范围 4–56（BearSheet 无 1–3 块 token，1–3 块由 tag0 表示），无 >256。tag0 left 4-bit/块、tag0 up 9-bit/块。
- 常量 16-block（coded 行、全 16 样本相等）当前占用 307,382 bit=**38,422.75 B**；其中 303,179 bit 落在 S2b 采用的 2,386 个区域里（另有 4,203 bit 落在 447 个“替换不划算”的小区域，保持原编码）。这意味着 S2b 的全部可回收池是 38,422.75 B，而不是 38,564.875 B（后者还包含非恒定块的 tag0 up 等，不能假定为常量区）。
- 15 个 YUVA 失败项合计 zero tokens 19,034、zero blocks 216,559、zero bits 247,442、tag0 bits 242,215；最大 zero 计数 67、最大行块数 155（均无可 >256 的计数）。

## 3. 方案 1：单平面更长块级 RUN（计数 > 256 blocks 或加宽计数）

**定义**：保留现有行内 16-block zero-RUN 语义（1111 0 + 8-bit c−1，c=1..256，填充当前左值，仅完整块、不跨行），只把允许的计数上限扩大（例如增加逃逸/16-bit/gamma 计数）。这对应“更长块级 RUN”的最小改动解释。

- 事实：BearSheet 每行最多 64 个 16-block（Y/A）或 32 个（U/V），zero 计数最大 56；15 项中最大行块数 155、最大 zero 计数 67（r10u07），**全 16 项计数 >256 的 token 数 = 0**。行内已无任何 token 会到达 256 上限，跨行则属于方案 2，不在本方案。
- 实际可回收：**0 B**（全 16 项均 0）；额外信令若采用保留原 8-bit 的逃逸：0 bit（无 token 触发）；若直接把计数域加宽到 16-bit：每 token +8 bit，BearSheet +121,128 bit=**+15,141 B**，15 项 +152,272 bit=**+19,034 B**（全是负收益）。
- 把计数改成 γ(c)（5-bit escape + gamma）的敏感度：BearSheet 25,365 bit=3,170.625 B 节省（但 c 越大越差，c=56 时 5+11=16 bit >13），r10u07 −2,240 bit，15 项合计仅 30,368 bit=3,796 B；且这是“更短计数”，不是更长 RUN，需改现有 zero-RUN 计数语法/兼容性。覆盖率：BearSheet 9.58%，仍远小于 33,103 B。
- 结论：**零收益且无泛化**；不建议把“上限 >256”作为改语法理由。

## 4. 方案 2：单平面跨行 RUN

### 4.1 2a：光栅跨行零残差 RUN（携带行末值）

**定义**：现有 zero-RUN 语义的跨行扩展：允许一个 13-bit 零残差 token 的 c 块数跨过行尾，进入下一 coded 行；下一行首块的填充值不再是 0，而是上一行末样本/当前 carry 值。仅当每个 16-block 为常量且值等于光栅前一样本时成立。仍限 256 块/token（超长按 ceil(c/256) 个 token 计）。

- 精确方法：仅对 coded 行扫描连续常量块（跨相邻 coded 行携带行末值），每个最大 run 当前块 bit 之和（zero-RUN 按 token 份额、legacy/gap8 按块、tag0 按块）；新成本 min(当前和, 13×ceil(blocks/256))，逐 run 取较优；行 envelope 不变（跨行仅发生在 coded 行之间）。
- BearSheet 结果：19,931 个候选 run（其中 3,979 个跨行），采用 3,976 个；当前块 bit 285,812，新成本 222,336，回收 **63,476 bit=7,934.5 B**；其中跨行 run 贡献 63,472 bit（几乎全部收益），行内 run 不省（现有编码已最优）。覆盖 33,103 B 的 23.97%，38,564.875 B 上界的 20.57%，15 项合计回收 11,548.875 B。
- 额外成本/兼容：需要新 profile/flag（或在 0x15 新语法中引入跨行标志），否则旧 decoder 在行尾会按旧计数解析而错位；若每个跨行 run 再付 1 bit carry 标志（3,979 个跨行 run），节省降至约 7,437 B。解码器需在行首保留 carry 填充状态（O(1)），但 row envelope 是否跳过、行首 pv 语义变化都要规范重写；不是 0x15 局部补丁。
- 15 项泛化：S2a 对每项均正收益，但除极小 Δ 项外覆盖率低；BearSheet 之外最大的是 r10u07 430.625 B（对 Δ 293 B 已覆盖），多数项只有数 B–1.4 KB。它不能单独满足每条流严格小于上游。
- 与 2b 关系：2b 的区域方案在垂直方向覆盖了常量边距，2a 的光栅右/左边距合并收益不能与 2b 简单相加；本报告把它们作为替代结构分别列报。

### 4.2 2b：跨行二维常量区域 RUN（行向堆叠；有 QNRB 原型）

**定义（S2b-row）**：以编码平面为单位，在连续 coded 行中找最大水平 16-block 常量段（同一值 v，x0..x0+w−1）；若下一 coded 行有完全相同 x0/w/v 的段，则纵向合并成高 h 的矩形。一个矩形用一个区域 token 代替其全部覆盖块（原有 zero-RUN token、tag0、legacy UP/gap8 等块 bit 整块省略；行 envelope 保留；短尾不动）。不覆盖 const/repeat 行（它们已是整行 run，另计更便宜）。

**模型 token 成本**：5 + 2 + extra + γ(w) + γ(h) bit，其中 γ(n)=2⌊log2 n⌋+1；值模式 2 bit：0=v==0；1=v==光栅前一样本（行首取上行末样本/0）；2=v==上方行同 x 首样本；3=显式 8-bit v（extra=8）。未使用的区域保留原编码（逐区域取较优）。该成本是“新 profile 可直接分配区域 escape”的乐观 inline 假设，未计全局表/计数/窗口；0x15 现有码字无法直接容纳。

- BearSheet 实际块账：2,833 个候选矩形，采用 2,386 个（Y 841/U 348/V 335/A 862）；被覆盖块的当前 bit 303,179（=37,897.375 B），模型 token 43,638 bit（18.29 bit/区域，5,454.75 B），回收 **259,541 bit=32,442.625 B**。
- 对 33,103 B 差额：覆盖 **98.00%**，余 **+660.375 B**（仍大于 QOY4）；对 repeat 上界 38,564.875 B：**84.12%**，低于覆盖差额需要的 85.84%（33,103/38,564.875）。
- 要达到 33,103 B，需 token 总成本 ≤ 303,179−264,824=**38,355 bit**（16.07 bit/区域）；模型 18.29 bit/区域，实际原型 23.79 bit/区域。lean 模型（escape 3-bit，其余不变）为 264,481 bit=33,060.125 B（对 33,103 为 99.87%，上界 85.73%），仍差 343 bit=42.875 B。**仅 token 头多 1–2 bit 就足以翻转 BearSheet 胜负。**
- 值模式分布在 2,386 个采用区域：Y mode1/2/3 = 663/32/146；U 295/23/30；V 288/20/27；A mode0/1/2/3 = 541/258/5/58（A 的 0 值最多，但 Y/U/V 大多靠前一样本/上方值推断；如果假设透明默认值而非实际值，会破坏隐藏颜色，不允许）。
- **分解敏感度**：行向模型 32,442.625 B；列向（每个 block 列纵向连续同值、同 y0/y1 横向合并）名义 33,545.7 B 看似越过差额，但覆盖 1,605 个现有 zero-RUN token 的一部分，需把未覆盖余块重新编码，最少额外 13,338 bit=1,667.25 B → **31,878.5 B**，反而低于行向模型。详见 [decomposition_sensitivity.csv](results/decomposition_sensitivity.csv)。因此“二维区域”不是一个确定数字；任何最优矩形覆盖还需同时满足 token 边界、编码器决策/回环与 decoder 语法。
- 实现/解码成本：矩形高度需要前瞻/预扫描（编码器至少需读入或缓存当前平面的行常量段；若要求严格单遍，需要缓冲/历史/延迟输出）；解码器需要 pending 区域列表或每行覆盖表（原型用 Python dict，覆盖块 ~17 万；C 可用每行 active rectangle 列表，最坏 O(bpr)=64 项/平面，但还要区域表或 inline 状态）；行首/块首 pV 语义、zero-RUN 边界和短尾不变。800 行参考只剩 1 行，无法容纳此编码器+解码器+workspace 的规范实现。

### 4.3 QNRB 实际码流原型（验证，不是正式语法）

- 格式：4-byte magic QNRB（仅用于阻止误当 QNC2）、同 QNC2 flags=0x15、W/H ULEB、同 CRC-32 尾；payload 先是每平面区域表（γ(数量+1)；每区域 γ(dy+1)、γ(x0+1)、γ(w)、γ(h)、2-bit 值模式、模式 3 时 8-bit v），随后原 0x15 行/块 bit 流——区域覆盖的完整块 token 整段省略，未覆盖的行/块/coded 行 envelope/短尾逐 bit 原样复制。解码器按表在解码到对应行/块时填入实际值，其余仍用原 0x15 块解码逻辑，最后校验 CRC、padding、raw。
- 实现：[proto_region.py](scripts/proto_region.py)。生成的 BearSheet 原型流在 ignored bin/qoi-next-research/build-repeat15/proto/r13n00.qnr（231,257 B；SHA-256 8cf7f09f…a7fd）；[proto_roundtrip.csv](results/proto_roundtrip.csv) 记录 16 项。
- 结果：16/16 roundtrip_ok=1（解码 raw == 原 raw）；BearSheet 262,061→231,257，**实际节省 30,804 B**（覆盖 33,103 的 93.06%、上界 79.88%；余 **2,299 B** 仍大于 QOY4）。表 56,750 bit=7,093.75 B（23.79 bit/区域，2,386 区域）；复制保留 1,793,201 bit；新 payload 1,849,951 bit；行/块省略 303,179 bit。表成本比 inline 模型多 13,112 bit=1,639 B（坐标/计数开销）。
- 与正式 0x15 不可直接比较：新 magic、表头、区域表顺序/字段都是实验定义；不是规范语法，未经规范/独立参考实现/全 119 YUVA 或全部语料回归；只证明“这套块省略+表填充”在 16 项上可逆/无损，以及显式表实现的实际信令成本高于 inline 模型。它不构成对 QNC2 修改的建议。

## 5. 方案 3：多平面共享重复区域描述

- **定义**：把 S2b 的区域矩形按像素坐标对齐（Y/A：16 px×1 行/块；U/V：32×2 px/块），当多个平面在同一像素矩形都有已用区域时，用 1 个共享 token 替代各平面的独立 token。共享 token 成本模型：5 + γ(width_px/16) + γ(height_px) + 2·k + Σextra bit（k 个平面，各自 2-bit 值模式+可选 8-bit 值；维度用像素单元统一，U/V 要求 width 为 32 px 倍数、height 为偶数）。真值仍是每平面实际值（mode 0/1/2/3），不丢隐藏 RGB；A 保持全分辨率，像素对齐约束更严。
- **纯模型（零协调成本）**：BearSheet 779 个像素矩形、增量 1,489.625 B（Y+A 529 个=1,127.375 B；U+V 241 个=324.875 B；AUVY 4 个=23.75 B；AUY 2 个=7.5 B；UVY 2 个=5 B；UY 1 个=1.125 B）。S2b+S3 全共享模型：259,541+11,917=271,458 bit=**33,932.25 B**，覆盖差额 **102.51%**、上界 **88.0%**，在模型上翻盘 829.25 B。
- **真实单遍/workspace 成本**：
  - Y→U→V→A 单遍输入意味着在编码 Y 时还看不到 U/V/A 的区域；要共享 Y 和 A（距离最远）或 Y 和 U/V，需要提前扫描/缓存区域描述或延迟输出/两遍输入；严格流式单遍不可做 Y+A 共享。解码器若用前置共享表，需要坐标/维度/所有平面值，不能只靠 inline 位置。
  - 对 Y+A 的 529 个矩形按排序表（γ(|Δy|+1)+γ(|Δx|+1)+γ(w)+γ(h)+每平面模式/值）计成本，增量 **−121.125 B**（表成本 9,988 bit > 独立 token 成本 9,019 bit），因此 **Y+A 共享在显式表实现下无净收益**；即使不考虑 workspace，它也不可靠。
  - 仅 U+V 共享（241 个矩形）增量 324.875 B；不含任何 Y+A 组合的矩形共 331 B（UV 324.875 + UVY 5 + UY 1.125，其中 UVY/UY 还需要 Y 的延迟/历史）。这要求保留 U（或 Y）的区域历史直到后续平面，workspace 至少 O(区域数)≈348 项（每项 y0/x0/w/h/value ~数 B），或把 U/V 行一起缓冲；若固定历史容量小，则部分共享丢失。U/V 行同时对齐需要 2 行像素高度，A 全分辨率不再放大 token 维度（共享维度用像素），但 Y/A 区域与 U/V 的 2× 几何对齐本身限制了可共享矩形数（779 个中只有 241 个 U+V）。
  - 现实可行上界：S2b + 仅 U+V 共享 = 32,442.625+324.875=**32,767.5 B**（覆盖 98.99%，仍差 **335.5 B**）；S2b + 不含 Y+A 的 331 B ≈ 32,773.6 B（98.99%，余 329.4 B）；即便把 triples 的零协调模型全算入（s3_feasible_no_YA 362.25 B）也只到 32,804.875 B（余 298.125 B），仍小于 QOY4。只有零协调全共享的 33,932.25 B 才能翻盘。
- 结论：**共享区域不能弥补单平面 S2b 的亚 KB 缺口**；它在单遍/workspace 约束下收益最多 O(0.3–0.4 KB)，而 Y+A 显式共享是负收益；0.83 KB 的模型翻盘依赖不现实的零协调假设。若未来要做 QOY 式联合块，需要全新的单遍交错块格式/固定大小历史结构，而不是在 0x15 上“共享 token”；这属于格式重设计，不在本轮门槛证据支持范围内。

## 6. 全部 Alpha 失败项的泛化

下表：Δ 为该项 YUVA 0x15 字节 − QOY4 字节（正=仍失败）；S2a/S2b 模型与 QNRB 原型均为回收字节；负余量=小于 QOY4（翻盘）。覆盖率为回收/Δ。

| 项 | Δ B | S2a B | S2b 模型 B | 模型覆盖 | QNRB 原型 B | 原型覆盖 | 原型后余量 B | S2b+S3 全共享模型 B | 全共享覆盖 | 全共享后余量 B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_ignore | 103 | 30.88 | 348.25 | 338.1% | 335 | 325.2% | -232 | 377.50 | 366.5% | -274.50 |
| real_icon_ribbon | 1982 | 682.50 | 3431.00 | 173.1% | 3332 | 168.1% | -1350 | 3607.00 | 182.0% | -1625.00 |
| real_icon_family | 3849 | 519.25 | 2390.75 | 62.1% | 2298 | 59.7% | 1551 | 2512.62 | 65.3% | 1336.38 |
| syn_icon_antialiased | 4770 | 1382.75 | 5041.88 | 105.7% | 4792 | 100.5% | -22 | 5081.12 | 106.5% | -311.12 |
| r10a31 | 13 | 9.75 | 235.75 | 1813.5% | 226 | 1738.5% | -213 | 237.00 | 1823.1% | -224.00 |
| r10a33 | 410 | 105.62 | 455.50 | 111.1% | 440 | 107.3% | -30 | 463.25 | 113.0% | -53.25 |
| r10a37 | 362 | 17.12 | 252.88 | 69.8% | 237 | 65.5% | 125 | 258.00 | 71.3% | 104.00 |
| r10a41 | 631 | 106.75 | 449.75 | 71.3% | 436 | 69.1% | 195 | 452.38 | 71.7% | 178.62 |
| r10a42 | 167 | 11.75 | 280.00 | 167.7% | 268 | 160.5% | -101 | 283.38 | 169.7% | -116.38 |
| r10a44 | 271 | 15.38 | 232.12 | 85.7% | 217 | 80.1% | 54 | 239.12 | 88.2% | 31.88 |
| r10a52 | 998 | 78.25 | 470.62 | 47.2% | 451 | 45.2% | 547 | 481.75 | 48.3% | 516.25 |
| r10a54 | 267 | 86.12 | 576.12 | 215.8% | 564 | 211.2% | -297 | 578.38 | 216.6% | -311.38 |
| r10u07 | 293 | 430.62 | 1835.25 | 626.4% | 1688 | 576.1% | -1395 | 1835.25 | 626.4% | -1542.25 |
| r11a12 | 470 | 137.62 | 623.00 | 132.5% | 593 | 126.2% | -123 | 637.25 | 135.6% | -167.25 |
| r13n00 | 33103 | 7934.50 | 32442.62 | 98.0% | 30804 | 93.1% | 2299 | 33932.25 | 102.5% | -829.25 |

- 15 行合计 Δ=47,689 B；S2b 模型回收 49,065.5 B，原型回收 46,681 B（+1,008 B 聚合余量）；S2a 11,548.875 B；S2b+S3 全共享模型 50,976.25 B。
- **逐流严格门槛**：模型 9/15 翻盘，原型 9/15；原型仍失败 6 项：real_icon_family（+1,551 B）、r10a37（+125）、r10a41（+195）、r10a44（+54）、r10a52（+547）、r13n00（+2,299）；全共享模型仍失败 5 项（r13n00 在零协调全共享下翻盘 −829.25，但上述 5 项仍大于 0）。若只看聚合，多数收益来自已经翻盘项的“超额节省”抵消，不能当作所有流过关。
- 小项中 syn_icon_antialiased/real_icon_ignore 等原型覆盖超过 100%，但这是 16-block 常量区域替换其现有重复 token 的结果；对同一语料其他非失败项（未测）是否变差、以及全 119 YUVA / 320 I420 的逐流严格小于上游，**未验证**（本轮只重编失败集 16 项，未跑全量回归）。r11a10 的 RGBA +37 B 是 0x24 的 MASK/COPY/RUN 问题，不是 Alpha 重复结构，仍留在失败集记录中。
- 隐藏 RGB != 0 的 straight 项（r10a31…r11a12）在 QNRB 原型中全部 raw 回环（proto_roundtrip.csv），说明区域值模式没有用透明默认值替换隐藏颜色；legacy15 背景压平项亦按实际像素回环。

## 7. 隐藏颜色、全分辨率 A、兼容性与实现成本

- **隐藏 RGB/全分辨率 A**：本方案不修改源数据契约，不丢弃 A=0 像素的 Y/U/V；S2b 区域只编码实际平面上的常量块，值由模式 0–3 实际推断/显式发送（模式 1/2 从已解码的前/上样本取值，模式 3 显式 8-bit），因此藏色保留；A 平面仍 W×H 全分辨率最后平面，组数 862、A 常量块当前 bit 116,499（BearSheet 最大单一平面可回收池），没有把 A 下采样或并入 chroma。r13n00 隐藏色全 0 仅是该素材事实，代码不依赖它。
- **0x15/copy799 兼容**：原型使用 QNRB magic 与新表；旧 0x15/copy799 流原样有效，新 decoder 可继续解旧流，但旧 decoder 拒绝新流（正确，非静默）。正式若采用 S2a/S2b/S3，需占用一个未用 flags 值并新增 profile 语义（或完全重排块语法），现有 8 个正式 flags 不变；0x15 的 tag=15 子码（zero-RUN 全部 256 计数、inner 0..14 legacy UP、inner15 gap8+pred）均已使用，**没有可在 0x15 内直接兼容插入的区域 token 码字**。任何“加一个新操作码”都会同时改变语法/规范/参考实现和全量回归，不适合在本轮直接做。
- **实现/解码成本（定性，非最终计时）**：
  - S1：不改解码热路径（若只扩逃逸），但无收益；加宽计数会伤害所有 token。
  - S2a：解码需跨行 carry 状态/行首语义；新 token/flag；行 envelope 与 zero-RUN 解析状态耦合，易错，需重写规范与全量测试。
  - S2b：编码需要前瞻/预扫描或延迟输出；原型表是 O(区域数) 的显式表，Decoder 需 pending 区域列表/每行覆盖；C 实现可做到 O(bpr) active 列表但区域结构、值模式推断、与 zero-RUN/tag0/legacy UP/gap8 的边界、短尾处理都要新增代码；参考 799 counted 仅余 1 行，必须大规模重排/删功能才可能容纳，当前 800 行预算下不可行。没有用最终计时验证解码吞吐；新增分支/表查找/区域状态大概率不利于正在追赶上游的性能门槛（仅判断，未测）。
  - S3：额外需要跨平面同步、Y/U/V/A 区域对齐、全分辨率 A 与 chroma 2× 采样对齐、U/V 历史/缓冲或共享表；显式表使 Y+A 净亏，单遍流式不可零成本；这已接近新的块/区域容器格式设计，不能作为 0x15 的小改。
- **与 800 行参考/规范的关系**：本轮未改 c99ref14（799 counted，SHA fb08f733…917f）、copy799、qnc2-spec14。上述 S2b/S3 均未进入参考；所有原型/模型结果只证明“若要改，成本与收益量级如何”，不构成规范建议。

## 8. 结论与建议

1. **不改标准、不增加正式操作码（本轮建议）**。S1 零收益；S2a 仅 BearSheet 坑的 24%；S2b 行向模型 98.0%/原型 93.1%，仍差 660 B/2,299 B，且对 token 头/decomposition 只有亚 KB 余量；S3 可翻盘的唯一数字（102.5%）依赖零协调假设，实际单遍/显式表下最多 O(0.3 KB)，Y+A 表为负收益。即使把三者叠加到最乐观模型，15 项中仍有 5 项（忽略 r13n00 则 6 项）严格大于 QOY4；真实原型仍 6 项失败。没有足够证据支持修改 §5/§3.4 或新增操作码。
2. **保留 0x15/copy799 与全分辨率直通 Alpha**：本方案证实保留隐藏 RGB/全分辨率 A 的重复结构并没有免费午餐；BearSheet 的 repeat upper 38,564.875 B 只有 84.12%（模型）/79.88%（原型）能被这种区域方法兑现，所需 85.84% 未达到（不提前验收）。若未来要重做块级/QOY 式 RUN，需在独立实验分支设计新的 profile/容器（如固定大小的 history/块交错），并做完整的 119 YUVA/320 I420/148 RGBA 回归、800 行参考重排与 gate15 静默窗口的最终吞吐测量；不能用本轮模型数字替代。
3. **对其他 Alpha 失败项**：S2b 在 9/15 项翻盘，能缓解多数小项，但 real_icon_family、r10a37、r10a41、r10a44、r10a52、r13n00 仍失败；将其作为“局部补丁”无法满足逐流严格小于上游。r11a10 的 RGBA +37 B 另属 0x24 语法，本轮不覆盖。
4. **LZ4/最终性能**：未做计时，不涉及 LZ4；本轮所有数字均为字节/结构，不声称吞吐/指令数结论。gate15 最终验收计时仍归 lead/gate15；本工作流未在静默窗口内运行重 CPU 基准。

## 9. 交付物、证据与复跑

- 报告：[REPORT.md](REPORT.md)
- 脚本：[encode_failures.py](scripts/encode_failures.py)、[analyze_repeats.py](scripts/analyze_repeats.py)、[proto_region.py](scripts/proto_region.py)、[decomposition_sensitivity.py](scripts/decomposition_sensitivity.py)、[tile_history.py](scripts/tile_history.py)、[summarize.py](scripts/summarize.py)、[validate.py](scripts/validate.py)。只读依赖 round14-alpha/scripts/alpha_ledger.py 的已核对 0x15 parser；未改其文件。
- 结果（tracked 小文件）：[coverage_summary.csv](results/coverage_summary.csv)、[scheme_summary.csv](results/scheme_summary.csv)、[repeat_ledger_by_plane.csv](results/repeat_ledger_by_plane.csv)、[bear_breakdown.csv](results/bear_breakdown.csv)、[proto_roundtrip.csv](results/proto_roundtrip.csv)、[decomposition_sensitivity.csv](results/decomposition_sensitivity.csv)、[tile_history.csv](results/tile_history.csv)、[r3_breakdown.csv](results/r3_breakdown.csv)、[summary.json](results/summary.json)、[audit.json](results/audit.json)、[validation.json](results/validation.json)（42 项断言 + 工件哈希）。
- ignored 产物：bin/qoi-next-research/build-repeat15/streams/（16 条重编 0x15 流）、dec/（回环 raw）、proto/r13n00.qnr（231,257 B，SHA-256 8cf7f09f47c71606d6b4bd9d3dec211a1359eb957f65b86f54353926bff8a7fd）、streams_encoded.csv。
- 复跑（WSL，worktree 根；qn14 来自 build-alpha14）：
  ```sh
  python3 research/qoi-next/repeat15/scripts/encode_failures.py
  python3 research/qoi-next/repeat15/scripts/analyze_repeats.py
  python3 research/qoi-next/repeat15/scripts/proto_region.py
  python3 research/qoi-next/repeat15/scripts/decomposition_sensitivity.py
  python3 research/qoi-next/repeat15/scripts/tile_history.py
  python3 research/qoi-next/repeat15/scripts/summarize.py
  ```
  （约 15–30 s/步量级，均为位级解析/小原型，不是性能基准；不占 gate15 计时锁，但如需与 gate15 最终静默窗口重叠请由 lead 协调。）
- 限制/未做：只测失败集 16 项（未跑全 119 YUVA/320 I420/148 RGBA 非失败项与全量回归）；模型 token 成本/区域分解是实验假设，不是规范；QNRB 原型使用自定义 decoder，未做独立第三方交叉解码/负向全量测试；S2b 只有行向分组原型，列向分解只做成本敏感度、未做原型；S3 未做码流原型（只做显式表成本模型），单遍/历史/workspace 均未实现；未做吞吐/指令/周期/最终计时；未改正式实现/规范/旧数据；未 git add/commit/stage。