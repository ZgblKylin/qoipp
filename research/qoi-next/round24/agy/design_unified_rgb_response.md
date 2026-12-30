**总评结论**：将 RGB/RGBA 以 `32×1` 六块并入 QNC4 块核**在语法与并行架构上完全可行**，能形成“单容器 + 单块核 + 统一 SIMD/SIMT 流水线”的极简概念模型；但结合第 16 轮块核 RGB 实测（[exp16_rgb/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_rgb/REPORT.md)）与第 23 轮 4:4:4 实验（[exp23_yuv444/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/REPORT.md)），**该方案无法同时满足现行“纯 C99 ≤800 行、2 页规范、全布局编解优于上游”的硬约束**——主要卡在标量转置税、UI/透明图缺跨块字典以及块原语自身已占约 750 行。建议**维持 E+（release22）冻结不动**；若有意探索“v2 统一块核”路线，可先做一次低成本隔离实验（`exp24_unified_block`）实证证伪。

---

### 1. 技术可行性与最小差分 Kernel

**几何与复用**：把 RGB24/RGBA32 视为 `sx=1, sy=1`、采用 **`32×1` 六块（`2G + 2(R−G) + 2(B−G)[+2A]`）** 明显优于 `16×1`：普通组头恰为 `2b kind + 6×5b [pred|tag<<1] = 4 B`（零保留位浪费，头密度 0.333 bpp 与 I420 持平），可直接 **100% 复用** [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/qoi_yuv.h) 的 16 样本 SWAR 块原语（tags 0..15 含 `HALF_FIXED`/SPARSE/ESC）、跨行 `kind=1` zero-run、`kind=2` 短组、422 的 2 块 Alpha 子头，以及既有 AVX2/NEON 块核。

**“RGB/YUV 差分 kernel”应选 (b) 可逆颜色变换，排除 (a) 与 (c)**：
- **排除 (a) 独立差分**：[exp16_rgb/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_rgb/REPORT.md) 已实证关闭颜色变换后，B1 在 `rgb_full59` 上由 350.2 MB 暴涨至 467.5 MB（**反超 QOI +5.0%，仅 29/59 胜**），绿相对去相关单一项就省 **25.1%**。
- **排除 (c) 像素级跨通道预测**：逐像素串行依赖会破坏 16 样本独立块模型，丧失 SWAR/SIMD 统一性。
- **最小差异集（仅在 32 样本块条域多 1 步线性变换）**：因模 256 减法与 LEFT/UP 差分可交换，核心 16 样本差分核本身**零差别**，差异仅为：
  - **编码**：将 32 像素解交错到平面缓冲后，YUV 直通 `(Y,U,V)`；RGB 做 4 次 64 位 `qn_sub8` 得 `c0=G, c1=R−G, c2=B−G`（A 直通），再调用同一 `qn_enc_yrow`。
  - **解码**：`qn_dec_yrow` 还原 32 样本 `(c0,c1,c2)` 后，YUV 直通；RGB 做 4 次 `qn_add8` 得 `R=c1+c0, G=c0, B=c2+c0`（A 直通），再重排写回。
  - **UP 语义注意**：变换域的 `pred=UP` 需上一行变换后的 `(G,R−G,B−G)`，要么在编解码时保留 `3W`/`4W` 滚动行缓冲（与 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md) 固定内存原则存在张力），要么每组对 `up` 行重复解交错+变换（吞吐翻倍吃亏）。

---

### 2. 布局适配与纯 C99 标量性能预期

**接口层应采用“块级编译期适配”，而非逐像素 `get_pixel/write_pixel`**：参照 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/core/qoi_unified.h) 的宏模板特化思路，定义零函数指针的块级钩子 `load_group32` / `store_group32` / `fill_group32`——紧排 RGB24/RGBA32 特化走 4×4 字节 SWAR 转置（类似 [c99ref16/qoi_next.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/qoi_next.h#L223-L275)），平面 YUV 零拷贝直读，其余 30 排列走 `view` 步长表。逐像素调用即使内联，也会打断 64 位 SWAR 打包与 zero-run 快路径。

**标量转置成本与吞吐预期（对比 QP 与 QOI）**：
- 平面 I420 的 QNC4 在 `i420_strat` 上约 **18.38 / 10.85 instr/B**（每 96 B 恰好 6 块，与 RGB24 32×1 同密度）；但紧排 RGB24/RGBA32 在纯 C99 标量下还必须支付 AoS↔SoA 转置与颜色变换税，单遍约 **+2.5–3.5 instr/B**（若无行缓冲对 UP 重复转置则 **+5–7 instr/B**）。
- **RGB24 预计**：编码约 **21–28 instr/B**（QOI 18.31、QP 16.68），标量吞吐大概率落到 **0.65–0.90× QOI**（低于 QP 的 1.13×）；解码约 **12–16 instr/B**，凭无分支 SWAR 高 IPC 有望接近 **0.95–1.20× QOI**（参考 `exp16_rgb` B1 解码 16.28 instr/B 仍达 1.194× QOI），与 QP（1.19×）大致持平或略慢。
- **RGBA32 预计**：`yuva_strat` 平面 QNC4 为 8.17 / 4.52 instr/B，叠加转置后 RGBA 约 **9.5–12 / 5.5–7 instr/B**，仅约 **0.8–1.0× QOI**，相对 QP（4.15 / 2.63 instr/B，**1.855× / 1.510× QOI**）会出现 **40–50% 级大幅回退**。唯一翻盘点在 AVX2/NEON/CUDA 向量化——SIMD 下 `vpshufb`/`vtbl` 转置代价极低，而 QP 像素核难以向量化。

---

### 3. 压缩率预期与 UI/透明图风险

- **自然照片（RGB24）显著占优**：结合 `exp16_rgb` B1（`rgb_full59` 350.2 MB ≈ 7.24 bpp，比 QOI 省 **21.35%**、比 QP 399.9 MB 再省 **12.4%**）与 QNC4 新增 `HALF_FIXED` + 6 块独立 `pred` 的增益，预计 32×1 块核 RGB24 聚合可达 **~6.9–7.3 bpp**（相对 QP 再省 **12–16%**）。
- **UI/截图/透明图（RGBA32）会大量逐项失败**：块核缺少像素级 64 槽 `INDEX64`，在离散少色/重复图元上天然吃亏——[exp16_rgb/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp16_rgb/REPORT.md) 中纯块 B1（即使带局部 2/4 色调色板！）在 `rgb_full59` 仍输 4 张高分屏截图（55/59，`r8screen08` +548 KB），在 `rgba_full148` 更是**仅 91/148 胜 QOI（57 项败，总体反比 QP 差 +9.7%）**，`BearSheet` 反大 **+31.4%**；[exp23_yuv444/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/REPORT.md) 的 32×1 I444 逐项也仅 210/449 胜 QP（`rgba32` 仅 50/157 胜）。
- **不要再加跨块字典/B2R**：第 16 轮已血淋淋证明，仅局部调色板救不回 `rgba_full148`，而引入像素级 `INDEX64` 区域（B2R）虽可打到 59/59 + 148/148，却令标量编码暴跌至 **50–55 instr/B（0.41× QOI）** 且实质退化成“块核里嵌套半套像素核”，彻底违背 KISS。验证方法应直接按照片/截图/UI/图标四类拆分 449 项逐项胜负。

---

### 4. 行数账本、KISS 与 2 页规范评估

**诚实结论：单块核统一 8 格式不可能压进 ≤800 正常行，也极难塞入 2 页 PDF。**
- **行数拆解**：[qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/qoi_yuv.h) 共 1,382 counted 行，其中**仅 16 样本 SWAR 块原语本身（`qn_plan/emit/enc_core/dec16/dec_tail`，L51–L823）就占约 750 行**，尚未计入任何采样循环、Alpha 子头或容器 API。
  - 合并 `sx∈{2,1}` 纳入 32×1 4:4:4：约 **+50–70 行** → ~1,440 行（不合并循环则 1,560 行）。
  - 加入 RGB 变换 kernel（~30 行）+ 紧排转置/行缓冲 + 通用 `view` 与 8 profiles 容器 API（~150–230 行）：总计约 **1,600–1,720 counted 行**（若强加 B2R 则飙至 ~1,900–2,050 行）。
  - 对比 E+ 双核合计 `750 + 1,382 = 2,132` 行，统一块核确实净省约 **400–530 行（~20–25%）**，代码不再维护两套思想，但距离 ≤800 主标准线仍超出一倍多。
- **强压 ≤800 行的代价**：必须砍掉 `HALF_FIXED`、`ESCAPE2/4`、`SPARSE2`、`w≤5` 乘法快路径及 420/422 精细 Alpha 子头，只留固定位宽+简版稀疏；代价是 I420 压缩率大幅退化（恐失守 QOY3 350/350 胜率）且解码暴跌，得不偿失。
- **2 页 PDF 规范**：[QNC4-spec.pdf](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/ext_yuv/QNC4-spec.pdf) 仅装 4 个 YUV 格式就已贴近 7.6pt 正文 / 6.9pt 表格与 4.5mm 边距底线；再增 4:4:4 32×1、RGB 可逆变换、8 flags 与交错/平面映射，**2 页无法保证可读性与无歧义**，合理预期需 **3 页**。

---

### 5. 第 24 轮最小隔离实验设计（`exp24_unified_block`）

在**零改动冻结 E+** 前提下，复制 [qoi_yuv444_exp.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/qoi_yuv444_exp.h)（删 16×1，先合并 `sx∈{2,1}` 采样 trait），加入 RGB24/RGBA32 32×1 与 1 套编译期块级 `view`：
1. **A/B 对照**：① 差分 kernel：`K0` 无变换 vs `K1` `(G,R−G,B−G)`；② UP 策略：`U0` 重转置 UP vs `U1` 滚动行缓冲 UP vs `U2` 仅 LEFT（量化转置与内存取舍）。
2. **验证矩阵**：全量 449 项 RGB24/RGBA32 压缩率与逐项胜负（对照 QP、QOI、exp16 B1）；紧排与 5+ 排列（BGR/BGRA/ARGB/ABGR/平面 RGB）码流字节等价；`rgb_strat`/`rgba_strat` 标量短筛（`MB/s`、`instr/B`、`cycles/B`）；420/422 零字节回归与 `instr/B` 复核；16 样本块核 SHA 不变（免重证 SIMD）；`tools18` 精确计行。
3. **验收 / 止损线**：
   - **Go（进入 v2 路线评审）**：回环 0 失败；无 B2R 下 RGB24 聚合胜 QP ≥10% 且逐项胜 QOI ≥98%，RGBA32 聚合不劣于 QP +5% 且逐项胜 QOI ≥95%；标量短筛 RGB 编 ≥0.95× / 解 ≥1.10× QOI，RGBA 编 ≥1.0× / 解 ≥1.15× QOI；420 `instr/B` 退化 ≤1%。
   - **No-Go（立即归档）**：RGBA 逐项败给 QOI >15 项（或 `BearSheet` 仍输 QOI），或 RGB 编码 <0.85× QOI，或 RGBA 吞吐较 QP 跌 >35%，直接止损归档。即使意外达标，也**不覆写 E+（release22）**，而作为 **v2 统一候选** 另走完整门禁与封板。

---

### 6. 与 E+ 冻结及约束的诚实取舍建议

本质矛盾非常清晰：**RGB 与 YUV 存在物理分裂**——YUV 平面连续、天然契合 16 样本块核；RGB 紧排交错且包含大量 UI/透明图标，标量下天然契合无转置、带 `INDEX64` 的 QP 像素核。强行合一可换来“单概念引擎 + 全格式 SIMD/SIMT 一体化”，但代价是突破 ≤800 行 / 2 页硬预算、牺牲 RGBA 标量速度与 UI 逐项胜率。给出三条务实路径供拍板：
1. **保约束（推荐作为 v1 交付）**：维持 **E+（release22）** 冻结——主标准 QP（750 行/2 页，RGB/RGBA 编解与 UI 胜率双优）+ 可选扩展 QNC4（1,382 行/2 页，420/422），不破坏既有封板。
2. **数据证伪（推荐下一步）**：冻结 E+ 不动，花 1 轮跑上述极简 `exp24_unified_block`，用 32×1 + `HALF_FIXED` 的硬数据确认能否克服第 16 轮瓶颈；不达标即止损封存。
3. **转向 v2（需用户显式调整约束）**：仅当你更看重**全格式单引擎与未来 AVX2/NEON/CUDA 并行收益**、且明确同意放宽核心预算至 **~1,650 行 / 3 页 PDF** 并接受 RGBA/UI 标量折中时，再启动统一块核 v2 重封板。
