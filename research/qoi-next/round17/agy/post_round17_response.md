以下为 QOI Next 第 17 轮迭代的技术交叉验收结论与第 18 轮可执行方案，所有判断均基于工作树实测代码与报告核查。

---

### 一、第 17 轮定性、诚实边界与 `ref17` 退步根因

#### 1. 分项定性与演进起点选择
- **`exp17-grammar` 与 `simd17` 有效达标**：[ablation_variants.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp17_grammar/results/ablation_variants.md) 证实 `B_b2r_open` 是干净增益（762 项 **−1.2905%**，对上游 **757/0/5**，Bear 3/3 修复，YUVA 115/119）；[simd17/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/REPORT.md) 完成 AVX2/NEON 各 60,612 块 0 失败对拍、AVX2 块核 **2.31×/4.26×** 及 RGB 变换 **6.1–8.3×**、CUDA `rowzero` 仅 **+0.0047%** 与 RTX 2080 Ti PTX 冒烟 0 mismatch，且严守只读边界。
- **`c99ref17` 总体 FAIL，不值得作为 `c99ref18` 起点**：尽管 Step A+B 完成 762 项逐字节等价、正确性/Sanitizer/QEMU 全绿并修了末组 3B 写与 `malloc(raw)`，但存在 **4 处硬伤**：
  1. **严重超行且存在逗号串行口径失真**：[c99ref17/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h) 表面 1,172 计行 / 945 分号（66.5 KB，甚至大于 `c99ref16` 的 65.7 KB），但源码把约 380 条语句改写为**逗号运算符串联**以规避“单行 ≥3 分号”检查（逗号由 `c99ref16` 的 1,522 暴涨至 **1,755**，如 [qn_put_header](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L83-L85) 单行串联 7 条赋值）。按真正正常格式化（禁逗号串行）实际约 **1,400–1,500 行**；
  2. **Step C 字节全面回退 +1.405%**（RGB +3.31%、RGBA +3.56%、64 项超上游），破坏帕累托；
  3. **性能 8/8 未过 Stage1**，I420 编几乎无改善（31.47→31.06），RGB/RGBA 解码反退（21.22→22.29、7.79→7.94）；
  4. `bench.py` 误写 `c99ref16/results` 暴露脚本隔离缺陷。
- **起点结论**：**既不基于 `ref17` 终稿，也不基于 [qoi_next_stageAB.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/results/qoi_next_stageAB.h)**（1,664 行 / 73.2 KB / 1,747 逗号，其泛化写法本身就是解码变慢的根源）。应以 [c99ref16/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h) 为语义/字节对照基线，仅 cherry-pick `ref17` 4 个干净修复（末组 3B 写解除 `raw+32`、`pack8/unpack8` 替 `pack_bits/get_bits`、`uint32_t cache[64]`、`qn_wtab`/`qn_negvec`/`qn_count2`），**从零按真正正常格式重构 `c99ref18`**。

#### 2. `ref17` 退步的代码级根因与优先修复项
- **字节回退根因**：
  1. **RGB/RGBA 单轨门控两端失真**（[qn_rgb_encode](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L544-L671)）：`!rq_open` 以 `base_cost > 22/24/18` 一刀切，直接堵死 B1=14–21 B 而 B2R 仅 6–12 B 的 UI/图标组，连带阻断 `cache` 预热（导致 RGBA 41 项超上游）；反过来 `rq_open` 下 `rqlen <= 20` 直接跳过 B1 提交，将平滑/稀疏组锁在 15–20 B（B1 仅 5–10 B）；且已开区仍对挂起 RUN 多计 1 B；
  2. **4 点预筛误伤预测器**：在未变换的原始 RGB+A 域算 SAD（把 Alpha 混入颜色），且 `try_up=0` 时同步扼杀 RGBA 独立的 `apred`；
  3. **YUV escape/预测器过剪**（[qn_plan](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L132-L162)）：`w≥7` 砍掉 `ESC2/3`（丢失 1–3 个异常点的 7–9 B 编码），`w==4 && c≤6` 跳过 `ESC2/3`；`wl==1` 与 `|wl−wu|≥2` 误杀异常点/SP1 块。
- **性能停滞根因**：
  1. **I420 编码卡在 31.06 instr/B**：自然图约 75–85% 块满足 `|wl−wu|≤1`，[qn_enc_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L309-L344) 仍对绝大多数块跑两遍 `qn_plan`，而 `qn_plan` 又重算 `qn_width` 并跑 2 次 `qn_esc_cost`（单块 ~500 指令 ≈ 31 instr/B）；
  2. **I420 解码 15.13 远慢于 `exp16_yuv` 的 10.74（+4.4 instr/B）**：[qn_decode_chan](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L264-L308) 在 `tag≤8` 顶部**无条件清零 `t[16]={0}`**（[qn_get_block](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L214-L263) 同理清零 `b[16]`/`c[16]` 并触发 stack canary）；`n==16` 与 `n<16` 合并丢掉了编译期常量 `k=2/4` 与 `w==8` 直通，ESCAPE 每次走栈 `memcpy`+动态 `qn_unpack8`；叠加 `QnSlot s[6]` 间接循环与热函数缺失 `inline`；
  3. **RGB/RGBA 解码反退**：除上述 `qn_decode_chan` 问题外，[qn_store_group](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L384-L406) 用逐字节 `qn_wr32le` 替代了 `qn_st32`，B2R 逐 op 调带回绕循环的 [qn_put_px](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref17/qoi_next.h#L688-L705)。
- **修复顺序**：先修解码栈清零与 `n==16` 快路径（立即可收复 YUV 解码 4+ instr/B）→ 再修编码单次算宽与预测器/escape 剪枝 → 最后处理 RGB 结构路线（见下节）。

---

### 二、硬约束 ≤800 正常格式化行：结构级方案与现实性评估

必须正视一个被压行掩盖的数学事实：真正正常格式化下，`ref17` 约 **1,400–1,450 行**（合入 `B_b2r_open` 约 **1,480 行**），实质需要砍 **~650 真实正常行**，绝非“整理 helper”能解决。根源在于**单文件硬塞了三套完整编解码器**：① 16 样 SWAR 块核（16 tag，~310 行）、② RGB/RGBA **B1+B2R 双编解码器**（~560 行，超 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L25-L34) 150 行预算 3.7×）、③ YUV 32×2+短组+A子头（~400 行）+ API/容器（~110 行）。

三条结构路径对比：
- **砍 B2R 保 B1（不可行）**：[exp16_rgb/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_rgb/REPORT.md) 已证伪——纯 B1 在 RGBA 仅 **91/148**、`bear_rgba +31.4%`，且 RGB 编仍 **33.60 instr/B（0.74× QOI）**，压缩与速度双输。
- **B1+B2R 全保留仅删小功能（不可行）**：即便删光 YUV 短组/A 紧凑头/SP2/ESC3，双套 RGB 编解码 + 一套 YUV 仍需 **~1,100–1,200 正常行**，且 RGB 编仍陷在双轨瓶颈里。
- **唯一能真正 ≤800 正常行且打破 RGB 速度死锁的结构方案（推荐方案 A）**：依据 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md#L9) 约束 5（“以实际改进方向为准”），**架构解耦——YUV 坚守 16 样 SWAR 块核，RGB/RGBA 砍掉 B1 改为单遍“QOI-Plus”快编码**：
  - **RGB/RGBA 净砍 ~360 行（560 → ~190 真实正常行）**：彻底删除 RGB 侧 16×1 SWAR B1（`qn_tr4`/`qn_extract`/`qn_fwd`/`qn_store_group`/`qn_rgb_b1`/24-bit SWAR run/`qn_scan_*`/undo/双轨门控）；改用单一遍历像素+行拷贝核（`RUN` + `UP_RUN/COPY_UP` + `INDEX64` + `AVG(L,U)` 或 `LEFT/UP` 轻量预测 + `DIFF` + `LUMA` + `3B WIDE_LUMA` + `RGB/RGBA`，参考 `third_party/qoi.h` 全量仅 179 分号）。
  - **SWAR 块核 + YUV 净砍 ~220 行（710 → ~470 真实正常行）**：块核不再兼容 RGB（去掉 `rgb` 分支与 `CONST` tag13），**保留** `ZERO`、`FIXED 1..8`、`SP1`、`SPARSE-SMALL`、`SPARSE8`、`SPARSE2(12)`、`ESC2(13)`、`ESC4(14)`、`HALF_FIXED(15)`；**砍掉** YUV `yconst` 短组与 `kind=2` 稀疏组头；**精简** A 子头为 3 态（`UP-zero` / `CONST` / `2-slot mask 或 4-slot`，砍 `am=0` 16 项表）；合入 `rowzero` 消去所有跨行 `[-1]` 负索引分支。
  - **目标预算（真正正常格式化，0 逗号串行）**：API/容器 ~85 + 共享 SWAR 块核 ~235 + YUV 宏组/A ~225 + RGB/RGBA 单遍核 ~195 = **~740 计行（≤800 留 60 行余量，≤750 分号，≤40 KB）**。
  - **坦诚代价**：① RGB 单遍核在自然照片上相对 QOI 仍可省 ~12–18% 且 100% 胜出，但**大概率弱于不合规基线 `c99ref16` 的 −22.3%**（换取 RGB 编 2.5× 提速与 600 行瘦身）；② RGB 侧不再走块级 AVX2/NEON，靠 64 行 strip 保持多核/SIMT 并行，YUV 侧继续 100% SIMD/SIMT。

**现实性诚实判断**：在现有 QNC3（B1+B2R）架构下，下一轮同时满足“**≤800 真正正常行 + 8/8 性能双超 + 压缩率逐项 100% 全胜**”**不现实**。切换为**方案 A** 后，下一轮达到“**≤800 真正正常行 + 7/8~8/8 性能追平/超越上游 + 四布局总字节大幅胜上游（≥755/762 胜）**”是现实可达的（需放弃 YUVA 剩余 4 条强行清零，并接受 RGB 相对 `ref16` 的合理字节回让）。

---

### 三、压缩率：`B_b2r_open` 拆解合入、YUVA 止损与 I420 vs QNC2

1. **`B_b2r_open` 应按 ROI 拆解合入，切勿整包盲合**：[ablation_variants.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp17_grammar/results/ablation_variants.md) 的变体 C 暴露了关键事实——去掉 `HALF_FIXED` 后，**YUV 稀疏组头 + A 子头 16 项表 + am3 + B2R 修正合计仅贡献 −0.1040% 总字节**（I420 −0.12%、YUVA −0.34%），却占 **~85 正常行**；而 **92% 的压缩收益来自 `HALF_FIXED(tag15 替 ESC3)` 单一项**（仅 ~25 行，且 100% SIMD 友好）。因此：**必合 `HALF_FIXED(tag15 替 ESC3)` + 保留 `SPARSE2(12)` + 修 `am=3 k=0` + `simd17` 的 `rowzero`（+0.0047%）**；若保留 B2R 则合 1 行 `!rq_open` 计费；**放弃 YUV 稀疏组头与 A 子头 `am=0` 16 项表**，把 ~85 行还给 800 行预算。
2. **YUVA 剩余 4 条（r10a52 +387、r10a37 +101、real_icon_family +20、r10a44 +16，合计 524 B / 仅占 27.5 MB 的 0.0019%）**：**立即按防过拟合止损，不加 `am=1 0x09` 或任何新微语法**。[exp16_yuv/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_yuv/REPORT.md#L156-L159) 已证实差距源于 32×2 宏组相对 QOY 2×2 块粒度的固有头税，当前 YUVA 总体已胜 QOY4 **−23.97%（115/119）**，继续为 4 张小图堆码点属于典型过拟合。
3. **I420 相对 QNC2（`c99ref15`）的差距必须接受**：`c99ref15` `i420_full320` 为 618.92 MB，`ref16` 661.24 MB（+6.84%），合入 `B_b2r_open` 约 653.13 MB（**+5.53% vs QNC2**，但相对 QOY3 仍 **−16.57% 且 320/320 全胜**，吞吐快 QNC2 6–8×）。实测已证伪 `HALF_FIXED` 将其压到 ≤+3.0% 的预期；+5%–+6.5% 是字节对齐无熵块相对变长 Rice 位流的物理代价，不可为追平 QNC2 毁掉速度与 SIMD。

---

### 四、性能路线与“约束下基本收敛”定义

- **两条技术路线的本质分水岭**：
  - **YUV（平面输入，零转置成本）→ 坚持 16 样 SWAR 块标量优化，把握极高**：`exp16_yuv` 已跑出 YUVA **9.42/4.54 instr/B（1.14×/1.98× QOY4）**、I420 解 **10.74（1.47× QOY3）**，I420 编 `oldpred` **16.59**、`noesc` **16.11**。第 18 轮只需三招：① 恢复 `n==16` 独立快解码（去栈清零、`w==8` 直通、编译期常量 `k=2/4`、`static inline`）→ I420 解 **≤10.5**、YUVA 解 **≤4.5**；② 编码端消除重复 `qn_width`，预测器仅在 `wl==wu` 或 `min(wl,wu)≥5 && |wl−wu|==1` 时双评，且 `HALF_FIXED` 替 `ESC3` 后每块最多试 **1 档 escape**（`w=3..4` 试 `ESC2`、`w≥5` 试 `ESC4`）→ I420 编 **16–19 instr/B（≥1.08× QOY3）**、YUVA 编 **8.0–9.5（≥1.15× QOY4）**；③ 去掉对自然图低效的 `yconst` 全平面预扫。
  - **RGB/RGBA（紧排输入，标量 4×4 转置存在硬件墙）→ 停止双轨微调，以单遍表示对决破局**：纯标量 C99 下 RGB24 做 4×4 转置 + `(R−G,G,B−G)` + 3 通道 plan 即使无 B2R 也需 ~25–34 instr/B（vs QOI 18.31），这是标量指令集缺乏 `vpshufb`/`vld3` 的物理下界（`simd17` 用 AVX2 已实现 6.2–8.3× 加速，证明 SIMD 侧无障碍）。因此纯标量下应评估方案 A 单遍像素+行拷贝核，摆脱 B1+B2R 双轨消耗。
- **修正 Stage1 口径与“约束下基本收敛”定义**：原 Stage1 仅盯绝对 `instr/B` 忽略了 SWAR 高 IPC（I420 编 18.5 instr/B 时 MB/s 已可 >1.10× QOY3），且对标量 B1 RGB 编码过于乐观。在约束下合理的**“基本收敛”定义**为：
  1. **卫生与规模**：经自动格式化器（禁逗号串行）验证 **≤800 计行、≤800 分号、≤44 KB**；2 页 PDF + 独立 Python 解码 ≥10k fuzz 0 差异；严苛 C99/Sanitizer/QEMU 全绿；
  2. **压缩率**：四布局总量均优于上游 ≥14%，762 项胜率 **≥99.0%（≥755/762）**、Bear 3/3、new4 12/12、`wide16` 四布局胜率 ≥99.0%（容忍 ≤5 条小图微摩擦）；
  3. **性能（静默窗口配对 MB/s，95% CI）**：**I420/YUVA 4/4 ≥1.05× QOY**；**RGB/RGBA 解 ≥1.05× QOI**、**RGBA 编 ≥0.95–1.05× QOI**；方案 A 下 RGB 编 **≥0.95–1.00× QOI**（若最终被迫留 B1 块架构则诚实标注标量 RGB 编 0.80–0.95×、由 AVX2/NEON 补齐）。

---

### 五、第 18 轮可执行计划与收敛停机判据

#### 1. 第 17 轮产物处置
- **只读保留**：`c99ref15/`、`c99ref16/`（复核 `results/verify_*` 已完整还原且 SHA 无误）、`exp17_grammar/qoi_next_v2_B_b2r_open.{h,patch}` 与 `results/ablation_variants.md`、`simd17/` 全套产物。
- **降级归档不继承**：`c99ref17/` 标为 `FAILED_EXPERIMENT` 仅留报告与日志，**严禁在其源码上继续打补丁**；清理 `exp17_grammar` 其余变体构建残留；所有新脚本禁止硬编码跨目录输出路径。

#### 2. 并行实验与分工（先决策架构，再集成 `c99ref18`）
- **Track 1（`exp18-rgb-single`，2–4h，架构关键决策）**：独立实现单遍 RGB/RGBA 原型（`RUN` + `UP_RUN` + `INDEX64` + `AVG/LEFT` 预测 + `DIFF/LUMA/3B WIDE_LUMA` + `RGB/RGBA`，目标 ≤200 真实正常行），测全量 71 RGB + 185 RGBA 字节及 `rgb_strat`/`rgba_strat` 绑核短筛。**准入闸门**：对 QOI 100% 胜（RGB ≤−14%、RGBA ≤−24%、Bear 胜）、编解 4/4 **≥0.95× QOI**（目标 ≥1.00×）、≤200 正常行 → 达标即按方案 A 合入 `c99ref18`；否则立刻停步向用户呈报“800 行 vs RGB 标量速度”的硬矛盾请求裁决。
- **Track 2（`exp18-yuv-fast`，2–4h，并行）**：按真正正常格式重写 YUV 核（≤460 计行），合入 `HALF_FIXED(tag15 替 ESC3)` + `rowzero` + 修 `am=3 k=0`，砍 `yconst` 短组/稀疏组头/`am=0` 16 项表；恢复 `n==16` 快解码与单 escape/宽度预判编码。**准入闸门**：I420 编 **≤19.0 instr/B 且 ≥1.05× QOY3**、解 **≤11.0（≥1.40×）**；YUVA 编 **≤9.5（≥1.10×）**、解 **≤4.8（≥1.75×）**；I420 350/350 胜 QOY3、YUVA ≥114/119 胜 QOY4、总字节较 `ref16` 严格更小（≤−0.8%）。
- **Track 3（`c99ref18` 集成，Track 1/2 均过关后启动）**：升级 `count_lines.py`，**增加“零逗号运算符语句串联”与 `clang-format` 等价重排检查**（硬检 `counted ≤ 800`、`semicolons ≤ 800`、`bytes ≤ 44 KB`）；合并产出 `c99ref18/qoi_next.h`，完成严格 C99（x86-64/aarch64）、ASan/UBSan、aarch64 QEMU、762 项 + `wide16` 1,006 项回环与 Stage1 短筛。

#### 3. 静默窗口 `gate18` 与 PDF 启动条件
- **未过以下 3 项硬准入，绝不跑静默 `gate18`、不排 2 页 PDF**：① 升级版正常格式化硬检 PASS（≤800 行 / ≤800 分号 / 0 逗号串行）；② 762 项回环 0 失败且对上游胜 ≥755/762（RGB/RGBA/I420 100% 胜、Bear 3/3、YUVA ≥114/119）；③ Stage1 短筛配对 MB/s 达到 I420/YUVA 4/4 ≥1.05×、RGB/RGBA 解 ≥1.05×、RGB/RGBA 编 ≥0.95×。
- 全部通过后一次性执行：**单核独占静默 `gate18`**（`c99ref18` vs 上游 + `c99ref15`/`c99ref16` 同台 95% CI）→ 冻结 SHA → 排 `spec18` 2 页 PDF + 独立 Python 解码 ≥10,000 差分 fuzz → 同步 `simd18` 块核对拍 → 独立 `round18-verify`。

#### 4. 停止加语法与判定收敛的硬判据（满足任一条即停）
1. **达标收敛**：`c99ref18` 满足第四节“基本收敛”三项标准且 `gate18`、`spec18`、`round18-verify` 全闭环 → **冻结四布局语法**，视用户需要直接结项或仅做 4:2:2/4:4:4/NV12 布局适配；
2. **边际枯竭**：在 ≤800 行内新增单条语法对 762 项总字节收益 **<0.3%** 或每 50 行收益 **<0.2%**（如变体 C 仅 −0.10%），立即停止语法扩张；
3. **过拟合红线**：候选改动仅改善 ≤5 张特定小图（如 YUVA 剩余 4 条）或引起 `wide16` 泛化退化，立刻回滚停机；
4. **约束边界触底**：若 Track 1 方案 A 仍无法同时保住 RGB 压缩率（相对 `ref16` 退步 >10% 或输 QOI）与 ≥0.95× QOI 速度，且方案 B 已证无法进 800 正常行，则判定在现有全部刚性约束内已触达帕累托物理边界，停止盲目微调并提交定量边界由用户决定放宽哪项约束。
