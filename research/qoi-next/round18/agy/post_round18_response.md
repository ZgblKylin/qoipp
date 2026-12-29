### 一、第 18 轮分项验收结论

第 18 轮在工程卫生与问题暴露上取得决定性进展，但**整体未达标（FAIL）**：`tools18` 全绿达标，Track 1 架构突破成功但未过行数与 RGB 软目标，Track 2 性能 3/4 达标但 I420 编码、YUVA 胜率与行数三项未过。详细基线见 [pre_round18_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round18/agy/pre_round18_response.md) 与各子报告。

- **tools18（PASS）**：[count_lines18.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/tools18/count_lines18.py) 通过 24 项回归，用零逗号串行与 800 分号/44 KB 硬检彻底清除了前两轮的压行假象（[tools18/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/tools18/REPORT.md) 证实 `ref16` 藏 683 条额外语句、`ref17` 藏 169 条逗号串行/366 条语句）。本轮两轨均 0 逗号串行、0 压行，数字首次完全真实。
- **Track 1（[qoi_plus.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h)，部分达标——架构成功，软目标/行数未达）**：
  - **突破**：彻底击穿标量 RGB/RGBA 速度墙——指令数 4/4 全胜 QOI，RGBA 编/解 1.810×/1.273×、RGB 编 1.024×；压缩 255/256 严格胜 QOI（RGB 71/71 −10.803%、RGBA 184/185 −25.761%、Bear −14.357% 甚至优于 `ref16` 7.2%）。
  - **判断①（接受 AVG，不硬补短码追 −14%，集成前仅修解码热点）**：`rgb_full59` 上 `c99ref16` 达 0.894 B/px（7.15 bpp），而逐像素字节对齐码流对非 `RUN`/`INDEX` 像素存在 **≥1.00 B/px** 的信息论地板；加 2D `AVG-Edge` 也仅从 −10.80% 移至 −10.97%（−0.18%）却令 RGB 解码跌至 0.874×（[exp18_rgb/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/REPORT.md)）。若强加 2 像素 3B 短码等复杂前缀，既违背 KISS 与行数预算，又会压垮刚过线的编码速度。唯一零行数/零速度代价可顺手验证的是把 1B `DIFF` 改为绿通道相关差分（`dg ∈ [-1,2]`、`dr-dg, db-dg ∈ [-2,1]`，可抵消 `floor(AVG)` 的 +0.5 偏置），但预计也仅再省 ~1–2%，无法补足 −14% 缺口。反之，RGB 解码 0.952× 的瓶颈在源码中一目了然：[qoi_plus.h#L147-L148](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L147-L148) 与 [qoi_plus.h#L276-L277](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L276-L277) 在**每次 RUN**（哪怕长度 1）都做 64 位整数除法 `pos % w`/`pos / w`，且解码每像素乘 `pos * ch` 并含运行时 `is_a` 分支（[qoi_plus.h#L297-L307](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_rgb/qoi_plus.h#L297-L307)）。改为同行快加 `x += n; if (x >= w) ...` + 维护字节指针，即可不改语法把 RGB 解码推过 1.05×。同时必须如实记录帕累托代价：Track 1 RGB 字节比不合规基线 `ref16` 增大 **+14.69%（+58.57 MB）**，使 762 项总量较 `ref16` 回退 +4.52%（对上游仍 −14.87%）。
- **Track 2（[qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h) + [qoi_yuv_api.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv_api.h)，FAIL）**：
  - **判断②（I420 编码技术可救但恶化行数；YUVA 111/119 应止损；行数不可靠重构解决）**：I420 编 23.79 instr/B（0.941× QOY3）源于 [qn_enc_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h#L300-L376) out-of-line、未专化 `n==16`（每块 4 次 `lomask/himask` 与动态 `nb`）、所有 `w>=3` 块都试 `HALF_FIXED` 以及 `wl==wu>=3` 全部双评。拆分 `qn_enc16` 专路并收紧 `wl>=5` 双评与 `HALF_FIXED` 触发，可压入 ~17.5–19.0 instr/B（≥1.05× QOY3，字节微让 ~+0.3–0.5%，保 I420 350/350），但会**再增 ~80–100 行**。YUVA 111/119 的 8 条失败合计仅超 QOY4 1,300 B（YUVA 总量已胜 −21.4%），消融已证实源头是被删的 `yconst`/稀疏组头/`am=0` 表，严禁为 3 张小图加回 ~85 行搞过拟合（[exp18_yuv/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/REPORT.md)）。

---

### 二、800 正常格式化行硬约束：明确判定为结构性约束冲突

逐函数审计两轨源码后，必须纠正 [pre_round18_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round18/agy/pre_round18_response.md) 中“195 + 460 + 85 = 740 行”的过乐观估算：**在零逗号串行、1 语句/行的正常格式下，将双架构合入单文件 ≤800 行物理上不可行**。最硬的反证是**格式无关的分号数**：仅 `qoi_yuv.h`（742）+ `api`（86）已达 **828 分号 / 1,228 计行 / 49 KB**，尚未计入 Track 1 就全面突破 800/800/44 KB；即便仅有 6 个操作码、无 2D 预测与严格截断检查的 [qoi.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/third_party/qoi.h) 核心都约 243 计行。

#### 实测与削减预算表（零压行、0 逗号串行）

| 阶段 / 削减项 | 预计省行 | 剩余集成合计（计行 / 分号） | 性能与压缩代价 |
|---|---:|---:|---|
| 现状（`qoi_plus` 339 + `qoi_yuv` 1102 + `api` 126） | 0 | 1,567 / 1,031 | — |
| **第一档：无损集成重构** | | | |
| 1. `qoi_plus` 去独立头/API/Edge、复用 `qn_rd32/wr32`、精简 `qp_fill` | −84 | 1,483 / 983 | 无损（`qoi_plus` → ~255 行） |
| 2. `qoi_yuv` 抽取 A-slot 4 槽寻址（消去 [L745-L824](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h#L745-L824)/[L966-L1047](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h#L966-L1047) 重复） | −75 | 1,408 / 943 | 无损 |
| 3. `qn_dec_tail`（[L578-L695](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp18_yuv/qoi_yuv.h#L578-L695)）冷路径改通用逐 bit 解包 + 删未用 `qn_tagtab`/冗余分支 | −75 | **1,333 / 903** | **无损重构底线**（仍超 533 行、103 分号、~51 KB） |
| **第二档：破坏性砍语法（反证）** | | | |
| 4. 同时砍 `HALF_FIXED`(−85)、`ESC2/4`(−95)、`SPARSE2`(−36)、`am=3/1`(−65)、`kind=10`(−35)、`WIDE_LUMA`(−25) | −341 | **992 / 706** | **全线崩盘**：Bear 失败、失 −1.2% 不帕累托、I420 +1.93%、YUVA ~105/119、RGB ~−7%，**仍 >800** |
| 5. 再合并 `qn_dec16` 与 `qn_dec_tail` 废除 16 样快路径 | −120 | **872 / ~630** | **仍 >800**，且 YUV 解码退回 ~15–16 instr/B |

- **关于拆成两个参考头**：[qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L25-L42) 明确规定“RGB/RGBA ≤600 行，加入 YUV 后累计 ≤800 行，共享代码只计一次，共用 ≤2 页规范”。单方面拆头属于规避硬约束，必须经用户明示批准（且即便拆分，`qoi_yuv.h` 单独仍需 ~950 行，同样需用户授权放宽）。

---

### 三、停止条件评估与第 19 轮核心建议

第 15–18 轮四轮实测已形成完整的**不可同时达成（物理边界）证据链**：
1. **R15（QNC2）**：守住 800 正常行与高压缩 → 速度仅上游 0.28–0.53×；
2. **R16/R17（QNC3 统一块核 + B1/B2R）**：保住压缩率与 SIMD → 真实行数 1,300–1,500，RGB 标量转置墙锁死在 0.41–0.74×，[qoi-next-validation-17.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-17.md) 证实强改双轨导致字节/性能双退；
3. **R18（方案 A 解耦）**：打破标量速度墙 → `tools18` 暴露无损重构底线仍达 ~1,333 正常行（单 YUV 核即 1,102 行 > 800），RGB 单遍触及 1 B/px 压缩下界且失去块级 SIMD。

这已严格命中第 17 轮约定的停机判据 4（“约束边界触底”）。**明确建议：立即停止以“硬塞进 800 正常行”为目标的集成/语法迭代，准备向用户上报定量边界并请求裁决。**

在正式上报用户前，**唯一高信息量的最小第 19 轮实验（严格 ≤2–3 小时，不集成、不跑静默 gate、不写 PDF）**是把最后两块速度拼图补齐：
- 用 30 分钟修 Track 1 的 RUN 64 位除法与解码指针，证实 RGB 解码稳定 ≥1.05× QOI；
- 用 90 分钟给 Track 2 加 `qn_enc16` 专路与双评/HALF 剪枝，证实 I420 编码稳定 ≤19.0 instr/B（≥1.05× QOY3）。

此举价值在于：向上汇报时可给用户一份**无悬念的实证承诺**——“只要批准放宽行数或拆头，纯 C99 标量即可 **8/8 全面超越上游速度**并保持四布局大幅压缩优势”；若连放开行数都无法让 I420 编过 1.05×，也能立刻避免用户基于错误预期放宽约束。

---

### 四、若继续第 19 轮的执行优先级与“超 800 候选”合规标注

1. **P0（上报前最小速度补证，≤3h）**：
   - Track 1：去 RUN 64 位除法、解码改字节指针 + 拆分 `WIDE_LUMA`/`LUMA_A` 分支（目标 RGB 解 ≥1.05×）；顺手做 10 min `DIFF_G` 零行数消融。
   - Track 2：新增 `qn_enc16` 编译期 `n==16` 专路 + 强制内联 + `wl>=5` 免双评（目标 I420 编 ≤19.0 instr/B 且 ≥1.05× QOY3，允许字节微让 ≤+0.5%）。
2. **P1（仅在用户批准新约束后启动）**：按第二节第一档执行无损重构（Track 1 → ~255 行、Track 2 → ~950–1,050 行、API → ~130 行），保持 0 逗号串行、0 压行。
3. **P2（用户批准后的封板顺序）**：集成并与单轨流 762 项逐字节对拍 → `wide16` 1,006 项 + ASan/UBSan/QEMU → 独占静默 `gate19`（95% CI）→ 冻结 SHA → 同步 `simd19`（YUV 块核）→ 排规范 PDF + ≥10k Python 差分 fuzz → 独立 `verify19`。
4. **必须放弃项**：放弃硬凑 800 正常行（严禁压行/逗号串行）；放弃回滚 `yconst`/稀疏组/`am=0` 修 YUVA 剩余 8 项；放弃 RGB `AVG-Edge` 与 2 像素短码；放弃 I420 追平 QNC2；四布局未冻结前放弃扩 4:2:2/4:4:4/NV12。
5. **超 800 行候选跑 gate/规范的合规性**：按现行 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L7) 约束，超 800 行直接判定约束 3 **FAIL**（且方案 A 存在相对 `ref16` RGB +14.7% 与 RGB 无块级 SIMD 两处偏离）。**未经用户批准前，严禁将其宣称为达标参考或花费精力排正式 PDF**；若仅为收集证据而跑集成/静默 gate，必须在源码头、报告标题与摘要顶部强制标注 **`EXPERIMENTAL_OVER_BUDGET（违反 800 行硬约束，非达标交付，仅作用户取舍证据）`**，并附上 `count_lines18.py` 完整 FAIL 明细。

---

### 五、可执行“收敛/停止”判据与用户汇报要点

**立即停机上报判据（现已全部触发）**：① 连续 3 轮（R16–R18）无法在工具化硬检下同时满足全部刚性约束；② `count_lines18.py` 已证明格式无关分号下界（>900）与无损正常行下界（~1,333）均显著高于 800；③ 语法边际收益枯竭（`AVG-Edge` −0.18% 毁解码、`exp17` 变体 C −0.10% 占 85 行、YUVA 8 项共差 1,300 B）。

**用户汇报核心取舍选项（四选一）**：
1. **选项 A（推荐）：放宽正常格式化预算至 ~1,350–1,500 行，或拆为两份独立参考头/规范**（`qoi_plus.h` ≤300 行/1 页 + `qoi_yuv.h` ≤1,050 行/2 页）→ 换取纯 C99 标量 **8/8 速度全胜上游**（第 19 轮补证后）+ 四布局大幅胜上游（753/762 胜）；同时明示接受 RGB 较非合规 `ref16` 回让 14.7% 字节，且 RGB 侧仅靠 64 行 strip 并行（YUV 侧保持 100% SIMD/SIMT）。
2. **选项 B：坚守单文件 ≤800 正常行 + 全 SIMD/SIMT** → 砍掉 RGB 仅交付精简 YUV 专用标准（需再剪 ~150 行并接受压缩微让），或保留 RGB 但放弃纯 C99 标量 RGB 速度优于上游（约 0.5–0.8× QOI，交由 AVX2/NEON 补齐）。
3. **选项 C：坚守 ≤800 行 + 四布局共用高压缩** → 回归 `c99ref15`（QNC2）路线，明示放弃标量速度优于上游（0.3–0.5×）。
4. **选项 D：研究收官** → 冻结 `exp18_rgb` 与 `exp18_yuv` 作为两项独立技术成果，不强行合入单一 800 行头文件。

**裁决后一轮封板收敛判据**：一旦用户选定选项与对应硬阈值，仅在满足“严苛 C99/Sanitizer/QEMU 0 失败 + `count_lines18.py` 0 压行/0 逗号且符合新预算 + 762 项与 `wide16` 达标 + 静默 `gate` 95% CI 达标 + 规范 PDF 与 ≥10k 独立 Python 差分 fuzz 0 差异”后**立即冻结结项，不再开启新一轮微调**。
