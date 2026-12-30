### 1. 技术可行性与精确几何

**结论：技术上完全可行。** [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/qoi_yuv.h) 的 16 样本 SWAR 块编解码器（`qn_enc_core`/`qn_dec16`/`qn_dec_tail`）面向任意一维 1–16 样本数组，完全不感知色度采样率；把采样 trait 从固定 `sx=2, sy∈{2,1}` 扩到 `sx=1, sy=1`（I444/YUVA444P），**全部 16 个块 tag（ZERO、FIXED 1..8、SPARSE1/SMALL/8/2、ESCAPE2/4、HALF_FIXED tag15）与既有 AVX2/NEON 块级内核均可 100% 原样复用**。

#### （1）直接 `sx=1, sy=1`（`16×1` 宏组）精确定义
- **网格与尾块**：`cw=W, ch=H`，`ngx=ceil(W/16), ngy=H`，`y0=gy, rows=1`；`x0=xc=16·gx`，`pw=nc=min(16, W−x0)`（恒 1..16）。每宏组固定为 **1Y+1U+1V（3 块）** 或 **+1A（4 块）**；取消 `n0/n1` 双槽拆分，`pw==16` 走 `qn_enc16/dec16`，`pw<16` 走尾块路径，不再有 `n=0` 空槽。
- **普通组头（`kind ∈ {00, 11}`）**：
  - *分离式（对齐 420/422）*：`2b kind + 3×5b(Y,U,V) = 17 bit → 3 B`，**高 7 位（`bits17..23`）必须为 0 否则 GRAMMAR**；`kind=3` 后另接 1 B A 子头（YUVA 共 4 B，浪费明显）。
  - *合并式（更优）*：I444/YUVA `kind=0` 仍为 3 B（高 7 位 0）；YUVA `kind=3` 直接复用同一 3 B 头的 `bits17..21` 存 A 的 5-bit 字段（`2+4×5=22 bit`，仅**高 2 位 `bits22..23` 校验为 0**），含 Alpha 普通组零额外子头字节。
- **单块 Alpha 子头（仅 `kind=2, achg=1` 或分离式 `kind=3` 使用）**：仅 1 块时最简采用 **1 B 编码**并沿用 422 的 `am` 语义：`am=0`（`a0==0x00`, 1 B）UP-copy（要求 `gy>0`）；`am=1`（`a0==0x01, val`, 2 B）整块 CONST；`am=3`（`bits0..1=3, bit2=0 严格校验, bits3..7=5b field`, 1 B）直接携带单块字段；禁用 `am=2`。其中 `am=0` 语义虽与 `am=3, field=1` 重叠，但可保持与 420/422 统一框架。
- **游程、短组、rowzero 与 UP**：`kind=1` 跨行 zero-run（1..286 组）与 `kind=2` 短组（`2|yup<<4|achg<<3`，`0xE4` 保留位校验）**语法零修改**，仅单组覆盖从 32×2/32×1 缩为 16×1（单 token 最大覆盖 4,576 px）；行首（`gx=0`）所有平面 LEFT 基值恒为 0（rowzero 天然保留）；UP 指针统一为 `row−W`（`have_up=(gy>0)`，首行 `pred=1` 判 GRAMMAR）。

#### （2）关键几何洞察：`32×1` 六块替代方案
`16×1` 存在明显硬伤：普通头 **3 B / 16 px = 1.50 bpp**，是 I420（0.50 bpp）的 3 倍、I422（0.75 bpp）的 2 倍。若改用 **`32×1`（`2Y+2U+2V[+2A]`）**，仅将 U/V 复用 `qn_enc_yrow`/`qn_dec_yrow` 编两块：
1. 普通组头恰为 **`2 + 6×5 = 32 bit = 4 B` 零位浪费**，头开销骤降至 **1.00 bpp**（直接省 **0.50 bpp**）；
2. **100% 复用 422 的 2 块 A 子头**、`ngx=ceil(W/32)` 及 `pw/n0/n1` 尾块几何，零新 A 语法。

---

### 2. 收益与代价评估

1. **压缩率：大概率明显优于 QP 像素核的 6.2482 bpp**
   由 [monotonic.csv](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/results/monotonic.csv) 拆分 449 派生项可知：292 项 `rgb24`（占总像素 **90.0%**，照片/游戏为主）上 I420=3.5437、I422=4.2454、QP I444 跳升至 **6.5401 bpp**；而 157 项 `rgba32`（占 10.0%，UI/图标居多）上 QP I444 仅 3.6160 bpp（甚至 66/157 项比 QNC4 I422 更小）。
   - **机理分化**：自然图无绿相对变换时，QP 像素级算子（DIFF 仅 `[-1,+2]`）极易退化为 2–3 B/px；而 QNC4 平面分离后，U/V 低频平滑块常落入 ZERO/FIXED `w=1..2`/SPARSE。按 I420→I422 增幅（+0.684 bpp 含头）外推至 4:4:4，预计 449 项聚合：**`16×1` 约 5.5–5.9 bpp，`32×1` 约 5.1–5.5 bpp**，有望较 QP（6.2482 bpp）省 **7–18%**；但在高对比 UI/调色板图上仍会输给 QP 的 `INDEX64`。
2. **吞吐预计（raw MB/s 口径）**
   每 16 B raw 恒对应 1 个 16 样本块（I420 6/96 = I422 4/64 = I444 3/48 = 6/96），差异主要来自组调度与头密度：
   - **`16×1`**：每 48 B raw 执行一次组级判零/头编解码（密度为 I420 的 2×、I422 的 1.33×），raw 吞吐预计较 I422 降 10–20%，4K 夹具编码约 **400–520 MB/s**（持平或略超 QP 407 MB/s），解码因 SWAR 无像素级分支误预测预计 **700–900 MB/s**（明显高于 QP 559 MB/s）。
   - **`32×1`**：组密度回归 1 组/96 B（同 I420），预计可达 ~0.95–1.05× I422，编解码均有望全面领先 QP I444（407/559 MB/s）并追平/超越 YUVA444P（585/862 MB/s）。代价是仅支持紧排平面，丧失 `qpu_view` 对 NV24/AYUV 的零拷贝读写。
3. **420/422 零回退风险（高）**
   编译期特化可保证 420（506 项）与 422（898 项）**字节 0 diff**；但第 22 轮 [gate22](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-22.md) 已证实，仅加入 422 就令 `i420_full320` 解码相对 `exp19` 跌至 **0.9574×（FAIL_POINT，cycles/B +3.2%）**。再塞入第三套 444 特化，代码体积继续膨胀，极易干扰 `qn_enc16/dec16` 的内联与 L1i 局部性，进一步恶化未闭合的约束 #2。
4. **行数账本与 2 页规范可行性**
   - **QNC4 必破 1,400 止损**：[qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/qoi_yuv.h) 已达 **1,382 counted**（距 1,400 仅余 18 行）。加 `16×1` 需增约 **80–110 行**（冲至 ~1,470 行）；即使加复用度更高的 `32×1` 也需约 **40–60 行**（~1,430 行），均突破 1,400 止损。
   - **QP 去 YUV 的腾挪测算**：按 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/core/qoi_unified.h)（503 行）与 [qoi_unified_core.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/core/qoi_unified_core.h)（247 行）实盘统计，删除 `qpu_planar_*`（~50）、`planar444` hook 与入口（~67）、`qpu_dd_*_yuv`（~12）、`v_yuv3/4`（~14）、`QPU_YUV` 条件编译与 `model` 分支（~45），合计可减 **~180–195 counted 行**（750 → **~555–570 行**）。但两套标准各自独立核算，QP 原本就满足 ≤750/≤800，减行无法抵消 QNC4 破线。
   - **2 页 PDF 高度吃紧**：[validation.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc4-spec22/validation.json) 显示 [QNC4-spec.pdf](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/QNC4-spec.pdf) 已用 7.6pt 正文/6.9pt 表格（下限 6.8pt）、4.5/5.5 mm 极窄边距塞入 12,333 字符。加 `16×1` 新几何/新子头/新锚点极易溢出第 3 页；仅 `32×1` 经压缩表格有希望勉强卡在 2 页底线。

---

### 3. 架构选择对比与明确推荐

| 维度 | 方案 A（QNC4 统一全 YUV，QP 收缩纯 RGB） | 方案 B（双 444 官方标准） | **方案 C（推荐：不改 E+，先隔离验证）** |
|---|---|---|---|
| **KISS 原则** | 优：按 RGB / YUV 彻底一刀切，单一线格式 | **差**：同一 444 双格式并存，严重违背 KISS | **优**：保持 E+ 现状单一格式，零分裂 |
| **主标准 ≤800** | QP 降至 ~560 行更轻；但 QNC4 破 1,400（~1,430–1,480） | QP 750 不变，QNC4 破 1,400 | QP 750、QNC4 1,382 维持原封板账本 |
| **2 页规范** | QP 宽松；QNC4 2 页极度紧张甚至溢出 | QNC4 同样紧张/溢出 | 双 2 页 A4 PDF 与 10.5k fuzz 完整保留 |
| **对 E+ 封板冲击** | **极大**：推翻“核心含 YUV444”约定，[release22](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/README.md) 全线作废重验 | 大：重发 QNC4 与全套验证 | **零冲击**：保护第 22 轮封板与公信力 |

**明确推荐：方案 C（先封板 E+，以隔离实验验证，用数据触发是否迈向方案 A）；坚决否决方案 B。**
理由：① 在未拿到实测 444 bpp/速度前就推翻已验证的 `release22`（2,278 次回环、双 2 页 PDF、静默 `gate22`、独立复核），属于无证据返工；② 444 只有 RGB 派生数据、无上游 QOY 基线，直接改标准投入产出比偏低；③ 方案 C 将“技术好奇心”与“标准稳定性”解耦——若隔离实验证明块核 444 相对 QP 形成压倒性代差（压缩、解码、块级 SIMD 三赢），再在用户明示确认“主核收缩为纯 RGB、扩展核上调预算至 ≤1,450”后演进到 **方案 A（v2）**，决策完全基于硬数据。

---

### 4. 第 23 轮最小隔离实验设计（`research/qoi-next/exp23_yuv444/`）

1. **实现策略（复用副本 + 几何 A/B 对照）**：只读复制 `release22/ext_yuv/qoi_yuv.h` 至 `exp23_yuv444/qoi_yuv444_exp.h`（不改动任何冻结目录），实验 flags 暂定 `0x81`(I444)/`0x95`(YUVA444P)。**同台实现 `16×1`（合并 22b 头 + 1B A 子头）与 `32×1`（4B 零浪费头 + 复用 422 A 子头）两组开关**，一次实测验证理论优劣。
2. **评测矩阵**：
   - **正确性与压缩率**：复用 [monotonic444.c](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/monotonic444.c) 的 449 项确定性派生 I444/YUVA444P，全量回环 0 失败；对比 **QP（6.2482/6.2920 bpp）**、**LZ4 Fast** 及 **QNC4 I420/I422**（核对聚合单调），并分拆 `rgb24`(292) 与 `rgba32`(157) 胜负；补 1×1/奇宽/15–33/A=0 隐藏/负向单测、ASan+UBSan 与 aarch64 QEMU 抽验。
   - **SIMD 对拍**：抽取 444 实图块接入 `simd17` AVX2/NEON 对拍，实证 0 失败。
   - **吞吐与 420 零回退短筛**：单核绑核 + `perf` 硬件计数（非静默短筛）：在 102 项固定子集（派生 444）与 `gate22` 444 4K 夹具上交错对比 `exp23_16x1` / `exp23_32x1` / `QP` / `LZ4` 的 MB/s 与 `instr/B`；同时跑 `i420_strat`/`yuva_strat` 的 `instr/B` 与 506 项 `stream[4:]` 比对，检测对 420 的副作用。
   - **QP 去 YUV 消融（推荐顺带做，耗时极短）**：在 `exp23_yuv444/qp_rgb_ablation/` 复制主核删去 YUV trait，跑 `count_lines18.py` 与 256 项 RGB/RGBA 字节等价及短筛 `instr/B`，为未来评估方案 A 提供精确行数（预计 ~560 行）与速度账本。
3. **验收 / 止损线（Go / No-Go）**：
   - **进入方案 A 评审（Go）**：449 项回环 0 失败；I444/YUVA444P 聚合 bpp **较 QP 至少省 ≥10%**（I444 ≤5.62 bpp）；短筛 I444 编 **≥1.0× QP**、解 **≥1.25× QP**；420 字节 0 diff 且 `instr/B` 退化 **≤1.0%**；总计行 ≤1,450 且预估可排入 2 页 PDF。
   - **止损归档（No-Go）**：压缩率优势 **<5%**（I444 >5.93 bpp），或编码 **<0.85× QP** / 解码 **<1.10× QP**，或引发 420 `instr/B` 再恶化 >1.5%，则即刻止损归档为研究报告，E+ 封板一字不动。

---

### 5. 给用户的简明结论与建议

1. **可行性结论**：**可行且很有潜力。** QNC4 的 16 样本 SWAR 块核可直接适配 YUV 4:4:4，且在自然图主导的 449 项派生集上，压缩率（预计 5.1–5.9 bpp vs QP 6.25 bpp）、解码吞吐与块级 SIMD/SIMT 能力均有希望明显超过现有 QP 像素核；尤其采用 **`32×1` 六块（4 B 零浪费头 + 复用 422 Alpha 子头）** 比直觉的 `16×1`（3 B 浪费高 7 位）更有工程优势。
2. **风险提醒**：强行并入当前 QNC4 会突破 1,400 行止损线、逼近 2 页 PDF 极限，并可能加剧 4:2:0 解码相对 `exp19` 的轻微性能回退；同时绝不能让官方同时存在两套 4:4:4 格式（违背 KISS）。
3. **行动建议**：**先维持第 22 轮 E+ 冻结包不变，在第 23 轮开设独立隔离实验 `exp23_yuv444/`（同台对比 `16×1` 与 `32×1` + 顺带做 QP 去 YUV 行数消融）**。拿到 449 项硬数据后，若达到 ≥10% 压缩优势与显著解码加速，再正式讨论切换至「QP 纯 RGB + QNC4 全系列 YUV」的演进方案；否则保留 E+ 原封板即可。
