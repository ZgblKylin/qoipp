**交叉验收结论**：第 20 轮两项实验均达标且证据闭环——[exp20_unified/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_unified/REPORT.md) 证实用户提议在 **4:4:4 域成立（PASS，保留两项局部微调）**，[exp20_sampling/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_sampling/REPORT.md) 则以实测铁证彻底否决了 **4:2:0 接口层上采样/打包路径**，与前期 [design_traits_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round20/agy/design_traits_response.md) 的架构预判完全一致。

---

### 1. 4:4:4 统一 Trait 核验收与性能波动判别

**确认成立**：单一模板 [qoi_unified_core.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_unified/qoi_unified_core.h)（239 行）配合 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_unified/qoi_unified.h) 编译期特化与 `uint32_t` 逻辑像素打包，5 头合计 **748 计行 / 339 分号 / 34.5 KB**，零压行通过 `tools18` 7/7 硬检；RGB/RGBA 256 项与 `exp19_rgb` **逐字节等价（diffs=0，504.1 MB）**；28,351 项单测与 ASan/UBSan 零失败，完整覆盖 30 种 RGB/RGBA 排列及 I444/YUVA444P/NV24/AYUV 等 4:4:4 布局。如实披露的一处收敛（位宽、哈希与 AVG 预测器四 trait 共用同值，仅切换色彩变换、初值与通道数）符合 KISS 原则且钩子已保留，可接受。

**对四项性能波动/未达标的逐项核查（切勿混为一谈）**：
- **RGBA 解码 1.467×（<1.5× QOI）：非回退，系目标误设，应接受。** 同台 `exp19` 自身仅 1.445×（第 19 轮为 1.472–1.484×，见 [qoi-next-validation-19.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-19.md)）；`qpu_unified` 反而反超 `exp19`（配对 1.015×、中位 1.047×，instr/B 2.63 优于 2.67）。封板口径应纠偏为 **≥exp19（>1.45× QOI）**。
- **RGBA 编码 vs exp19 0.965×（−3.5%）：属短筛噪声，可接受。** 中位数比 0.980×，且 instr/B 持平（4.15）、cyc/B 反优（2.23 vs 2.27），静默窗口复核即可。
- **RGB 解码 vs exp19 0.971×（中位 0.961×，前次 0.947×）：须在封板前修至 ≤3% 回退。** 核查源码可见其 instr/B 反低于 `exp19`（10.72 vs 10.87），但 cyc/B 偏高 1.6%（6.36 vs 6.26），源于独立 `static` 函数与 [qoi_plus.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp19_rgb/qoi_plus.h) `QP_FORCE_INLINE` 展开的分支落点/循环对齐差异（INDEX 分支未 fallthrough）。修补成本极低（≤1 小时），不应带着 −5% 波动进静默 gate。
- **I444 解码 457.71 MB/s（低于 550 参考线）：夹具错配 + 真实平面开销。** 仅测单张 4K 难图 `auto_cam00_f00`（同图 QOI RGB 仅 484.59 MB/s），直接对标 550 失真；但 `qpu_i444` 的 15.54 instr/B 确比同图 RGB 核（12.46）高 24.7%，主因是 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_unified/qoi_unified.h#L129-L141) 中 `qpu_planar_fill`/`upcopy` 对短游程（`n=1..4`）亦执行 3 次 `memset`/`memcpy` 调用，封板前须加短游程内联循环。

---

### 2. 4:2:0 定案与最终路线建议

[exp20_sampling/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_sampling/REPORT.md) 已给出终局判决：A 路（最近邻上采样）核心+适配器仅 543 行，但 I420 350 项比 QOY3 **大 +53.41%**（仅 91/350 胜，`bear_i420` +20.64%，较 `exp19` 块核大 +82.60%），速度仅 **0.514×/0.510× QOY3**；YUVA 虽总量 −4.72%，但仅 16/32 胜且速度 0.828×/0.901×；B 路 2×2 打包更差（**+85.83%**，20/350 胜且破坏 4:4:4 像素语义）。这证明**制约 4:2:0 的是亚字节块编码的信息论边界，而非 800 行预算**。

**最终路线建议：首选“选项 E+（分层双标准）”，备选“纯选项 E”，淘汰旧选项 A**。
- **选项 E+（主推）**：以 **E（4:4:4 统一 Trait 单核，≤750 行 / 2 页 PDF）作为正式核心标准**，覆盖 RGB24/RGBA32/I444/YUVA444P 及全 4:4:4 布局；将 **4:2:0（`exp19_yuv` 块核，≤1,350 行 / 独立 2 页 PDF）定位为可选独立扩展头**。该方案严格支配旧选项 A（用统一 4:4:4 核直接取代仅支持 RGB/RGBA 的 `qoi_plus.h`，主标准 100% 合规 ≤800 行，同时完整保住 4:2:0 350/350 胜 QOY3、8/8 标量高速与满血块级 AVX2/NEON）。
- **纯选项 E（若用户严禁任何组件超 800 行）**：仅交付 4:4:4 统一单核标准，正式收缩适用域，4:2:0 块核冻结为研究归档。

**必须向用户明示的 4 项硬取舍**：① **4:2:0 绝无可能与 4:4:4 同时装进 800 行**（像素核必败于 QOY3，块核自身即 ~1,300 行）；② 4:4:4 核在 RGB 上相对不合规 `ref16` 维持 **+14.69%**（对 QOI −10.80%，未达 −14% 软目标，`r10a50` +72 B），且**无块内数据级 SIMD**（靠 64 行 strip 满足多核/SIMT）；③ 当前 YUV444 实测基于 4:2:0 上采样且无上游基线，不构成对 QOY3/QOY4 的竞争声明；④ 通用 `qpu_view` 为非热路径，平面/视图解码由调用方保证缓冲容量。

---

### 3. 第 21 轮封板最小工作清单（按优先级与验收）

- **P0（封板硬阻断）**：
  1. **定向微调与收敛**：修复 RGB 解码分支/对齐（vs exp19 回退 **≤3%**）；给 `qpu_planar_fill`/`upcopy` 加短游程快路并消除 `qpu_view` 每像素 `pos/w` 除法；将 5 头文件收敛为 1–2 头（≤750 计行、`tools18` 7/7 PASS）。若选 E+，同步将 `exp19_yuv` 去重并加 `always_inline` 宏守卫（≤1,350 计行）。
  2. **全量正确性与跨平台**：`wide16` 1,006 项 + RGB/RGBA 256 项（diffs=0 vs exp19）+ 原生 RGB 转 YUV444 真实样本全回环 0 失败；**aarch64 QEMU 实跑全部单测 0 失败**；ASan/UBSan 0 失败。
  3. **独占静默 Gate（95% CI）**：低负载锁核实测，验收 RGB 编/解 95% CI 下界 **>1.05× QOI** 且 vs exp19 **≥0.97×**，RGBA 编 **>1.70×**、解 **≥exp19（>1.45× QOI）**；补建分层 I444/YUVA444P 计时夹具（选 E+ 则同窗复核 I420/YUVA 8/8 >1.0× QOY）。
  4. **规范与独立差分 Fuzz**：交付 **≤2 页正式 PDF 规范**（Trait 抽象、`uint32_t` 逻辑像素与视图契约、12B 容器 `model=0/1`、算子表与安全边界）；**独立 Python 解码器 + ≥10k 随机/变异 fuzz**（覆盖 4 模型、截断、`0xFD`、非法头），0 差异/0 崩溃。
- **P1（强建议，补齐约束 #6）**：
  5. **Strip / SIMD 兼容**：按既有 64 行 strip 复位方案验证 4:4:4 核多线程/SIMT 兼容（字节增量 ≤0.6%、单线程开销 ≤2%、4 线程 ≥2.8×），明确边界为“布局加载层 SIMD + 行带并行”。若选 E+，补跑 `exp19_yuv` AVX2/NEON 逐字节对拍。
- **P2（封板止损，不做）**：不硬追 RGBA 解码 >1.5× QOI；不为 YUV444 重调哈希/位宽破坏单算法 KISS；不再试 4:2:0 接口适配；不追 `r10a50` 小图过拟合。

---

### 4. 给用户的简洁汇报结论与决策项

> **一句话结论**：第 20 轮实测证实，您的“**4:4:4 统一 Trait 核 + 接口层布局适配**”思路成立（748 正常行 ≤800、RGB/RGBA 字节完全等价、覆盖 30+ 种 4:4:4 布局且保持标量高速）；但实测同时铁证 **4:2:0 无法经由接口上采样/打包装入该像素核**（比 QOY3 字节大 +53%～+86%、速度腰斩至 0.51×）。
>
> **请拍板二选一，即刻进入第 21 轮单轮封板**：
> - **选项 E+（推荐）**：以 **4:4:4 统一 Trait 单核（≤750 行 / 2 页 PDF）**为正式核心标准，同时将已验证 350/350 胜 QOY3 的 **4:2:0 块核（≤1,350 行 / 独立 2 页 PDF）**保留为可选独立扩展头——兼顾核心合规、全布局统一与 4:2:0 压缩/SIMD 制胜。
> - **纯选项 E**：全局严守 ≤800 行与单份 2 页规范，仅交付 4:4:4 统一标准，正式放弃 4:2:0 纳入标准（既有 4:2:0 块核归档留存）。
