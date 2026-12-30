**总结论**：**可行且符合 KISS，但仅限于 4:2:0 与 4:2:2 共用块核（4:4:4 坚决留在像素 Trait 核），并需先对 `exp19_yuv` 去重，同时对第 21 轮的 4:2:2 纳入设立行数与性能止损线。** 下文逐项给出技术论证与第 21 轮 E+ 封板方案。

---

### 一、4:2:0 与 4:2:2 共用块核的架构评估

核查 [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp19_yuv/qoi_yuv.h)（1,357 counted）源码可见：**前 990 行（~71%）为完全采样无关的 16 样本单分量块编解码器**（`qn_plan/emit/plan16/emit16/enc16/enc_block/dec16/dec_tail` 与 `qn_flush_run`），仅末尾 5 个宏组调度函数（L1009–1392，~384 行：`qn_enc_alpha`、`qy_yuv_encode`、`qn_fill_run`、`qn_dec_alpha`、`qy_yuv_decode`）耦合 4:2:0 几何。更重要的是，代码已为 4:2:0 奇数高末行完整实现了 `rows == 1u` 分支。

1. **适用域边界**：块核**只做 4:2:0 与 4:2:2**（含全分辨率 Alpha，即 I420/YUVA420P/I422/YUVA422P），**不纳入 4:4:4**。4:4:4 已由 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_unified/qoi_unified.h) 像素 Trait 核闭环覆盖；若块核再塞 4:4:4 会制造两套互不兼容的 4:4:4 码流，违背 KISS。
2. **可按采样 Trait 参数化的状态与语法差异**：4:2:0（`sx=2, sy=2`，32×2，4Y+1U+1V+4A）与 4:2:2（`sx=2, sy=1`，32×1，2Y+1U+1V+2A）共享 `sx=2`、`cw=ceil(W/2)`、`ngx=ceil(W/32)`、水平尾宽 `pw/n0/n1/nc`、`have_up=(gy>0)`、`ur-cw`/`vr-cw` 上行指针，以及 `kind 01`（跨行零游程）和 `kind 10`（短组）全部位布局。**仅 4 处按 `sy` 切换**：
   - **行组循环与满组条件**：4:2:0 `y0=2*gy, rows=(y0+1<H?2:1)`，满组 `pw==32 && rows==2`（6 次 `qn_enc16`）；4:2:2 `y0=gy, rows≡1`（无垂直尾块），满组 `pw==32`（4 次 `qn_enc16`）。
   - **普通组头（`kind 00/11`）**：4:2:0 为 **4 B**（`2b + 6×5b = 32b`）；4:2:2 必须改用 **3 B**（`2b + 4×5b = 22b`，高 2 位填 0 且解码校验）。若 4:2:2 硬沿用 4 B 头，因宏组数翻倍会白耗 `0.25 bpp`（约 3–4% 体积）。
   - **Alpha 子头**：4:2:0 四块为 `am=0`(1B UP)/`1`(2B CONST)/`2`(3B 四块)/`3`(2B mask+1..2块)；4:2:2 仅两块，改为 `am=0`(1B UP)/`1`(2B CONST)/`2`(2B 两块 `2b+2×5b`，高 4 位为 0)/`3`(**1B 单块** `2b+1b槽位+5b`，恰好 8 bit，轮廓边缘直省 1 B)。
   - **容器标志**：沿用 [geom13/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/geom13/REPORT.md) 约定，`QNC3` 头 `flags` 高两位编码采样（`0x01/0x15` 保持 I420/YUVA420P，`0x41/0x55` 为 I422/YUVA422P）。
3. **推荐结构、行数与性能评估**：
   - **结构**：单头内以编译期常量 `sy ∈ {2, 1}` + `QN_FORCE_INLINE` 参数化宏组编解码核心（或仅对 5 个宏组函数做 2 次轻量 `#include` 特化），外层提供薄分派入口，**零运行时 `sy` 分支**。
   - **行数**：现状 `qoi_yuv.h`(1,357) + [qoi_yuv_api.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp19_yuv/qoi_yuv_api.h)(126) = **1,483 counted**。先合并 `qn_plan`/`qn_plan16` 与 `qn_emit`/`qn_emit16`（`QN_FORCE_INLINE` 传入常量 `n=16` 由 `-O2` 折叠，删死表 `qn_tagtab` 并合入单头）可回吐 **~150–180 行**至 ~1,300–1,330 行；再加 4:2:2 采样 Trait（3B 头、2 块 A 子头、`0x41/0x55`）净增 **+60–80 行**。因此**单核约 1,250–1,290 行，含 API 合计约 1,360–1,410 行**（若进一步合并 `qn_enc_block`/`qn_enc16` 可压入 **≤1,350 行**）。
   - **性能/压缩**：4:2:0 **零字节漂移、零运行时分支**（仅需防去重影响 GCC 内联导致 `instr/B` 漂移）；4:2:2 色度垂直相关性强于 4:2:0（UP 命中更高），吞吐因每字节宏组头密度略高（1/64 vs 1/96）预计达 4:2:0 的 **0.88×–0.98×**；[simd17](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/REPORT.md) 的 16 样本 AVX2/NEON 原语与 `rowzero`/`strip64` 100% 复用。

---

### 二、4:2:2 验证数据、上游对标与验收目标

核查仓库与上游源码后须明确两项事实：
1. **原生 4:2:2 样本为 0**：[bin/data/README.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/data/README.md) 全部 1,204 个 raw 仅为 `i420/nv12/rgb24/rgba32/yuva420p/nv12a/alpha`（与 [qoi-next-validation-14.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-14.md) 一致，无原生 4:2:2 采集流）。
2. **上游 QOY 无 4:2:2 模式**：核查 [third_party/qoy.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/third_party/qoy.h)（及 [qoypp-inl.hpp](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/include/qoypp-inl.hpp)）确认，QOY 仅支持 `QOY_FORMAT_RGBA=0` 与 `QOY_FORMAT_YCBCR420A=1`（`channels=3/4`，固定 2×2 块），**不存在 QOY 4:2:2 编码器**。拿 16 bpp 的 4:2:2 无损码流去和 12 bpp 的 QOY 4:2:0 比字节属于跨采样错比，不可采纳。

**测试集构造与对比口径（严分“无损正确性”与“素材来源”）**：
- **严禁把 I420 垂直复制成 I422 用于压缩/速度评估**：复制色度行会制造 50% 伪零垂直残差，虚高 UP 预测收益。
- **推荐构造**：直接从 `bin/data` 现有的 **292 项 `rgb24.raw` 与 157 项 `rgba32.raw`（共 449 项真实图）**，沿用 `bin/data` 冻结的 BT.601 整数公式，色度改为**纯水平 2×1 盒平均**（奇宽复制末列），生成确定性 `i422.raw`/`yuva422p.raw`（同时亦可派生真实垂直色度的 `i444`/`yuva444p`，替换第 20 轮由 I420 上采样的临时集）。编码器对生成的 raw 做 **100% 逐字节无损回环**；报告如实标注“RGB 确定性派生，非原生 4:2:2 采集”。
- **对标与验收目标**：不设虚假的“4:2:2 胜 QOY 100%”目标，改为 4 条硬指标：① 合成边界（奇宽/1×1/65535×1/截断）+ 449 项真实派生全回环 + ASan/UBSan + QEMU + Python 10k fuzz **0 失败**；② 同源单调性 **I420 < I422 < I444** 成立，且同输入字节显著优于 **LZ4 Fast**（预计省 ≥30%）；③ 吞吐（静默 95% CI）：I422 编/解 ≥ **350/550 MB/s**（≥0.85× 同窗 I420）、YUVA422P ≥ **700/1,100 MB/s**，并列报 LZ4 Fast 参考；④ 4:2:0 零回退（506 项 `diffs=0` vs `exp19_yuv`，速度 ≥0.98×）。

---

### 三、第 21 轮 E+ 封板实施方案

**纳入策略**：**本轮同时纳入 4:2:0/4:2:2 统一扩展核，但设硬止损**——若扩展核含 API 超 **1,400 counted**、I420 编码相对 `exp19_yuv` 回退 >2%（或 `instr/B > 18.6`）、或扩展 PDF 无法以 ≥6.8pt 排入 2 页，立即回退为仅 4:2:0 去重封板，确保第 21 轮单轮收口。

| 阶段/并行子任务 | 写入范围（严格隔离） | 核心工作内容 | 时间盒 |
|---|---|---|---|
| **T1 (P0) 4:4:4 核心封板** | `research/qoi-next/c99ref21_core/` + `bin/.../build-c99ref21-core/` | 修 RGB 解码分支/对齐（vs exp19 ≤3%）；`qpu_planar_fill/upcopy` 加 `n≤8` 短游程内联循环，消 `qpu_view` 每像素 `pos/w` 除法；5 头收敛为 **1–2 头（≤750 counted、`tools18` 7/7）**；容器 `model` 高位可选 `strip64` 位（P1，超 750 则剥离）；补 **aarch64 QEMU** 全单测。 | 2.5h（与 T2 并行） |
| **T2 (P0) 420/422 扩展核** | `research/qoi-next/c99ref21_yuv/` + `bin/.../build-c99ref21-yuv/` | `exp19_yuv` 去重（`plan/emit` 统一 + `always_inline` 宏守卫 + 合单头）；合入 `sy∈{2,1}` 采样 Trait（420+422，目标 **≤1,350**、止损 1,400）；复测 506 项 4:2:0 `diffs=0` 与速度不回退；新测 449 项 4:2:2；复核 `simd17` AVX2/NEON 60,612 块对拍与 QEMU。 | 3.0h（与 T1 并行） |
| **T3 (P0) 全量验证 + Fuzz + 静默 Gate** | `research/qoi-next/verify21/`、`gate21/` + ignored build | 跑 [wide16](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/wide16/REPORT.md) **1,006 原生项**（+133 NV12/NV12A）+ RGB256（`diffs=0` vs exp19）+ 新派生 RGB→I444/YUVA444P/I422/YUVA422P；写**两套独立 Python 解码器 + 各 ≥10k 变异/截断 fuzz**；独占低负载（loadavg<0.3，锁核，≥7×120ms，95% CI）跑全套静默 Gate 与 64 行 strip 4 线程扩展测试。 | 3.0h（T1/T2 冻结后，与 T4 并行） |
| **T4 (P0) 双 2 页 PDF 规范** | `research/qoi-next/spec21/` | 拆两份独立 A4 2 页 PDF：**核心规范**（`QP` 12B 容器、Trait 表、`uint32_t` 逻辑像素与视图契约、10 算子、strip64、4:4:4 向量，字号 ≥7.0pt）+ **子采样扩展规范**（`QNC3` 14B、16 样本 0..15 tag、420/422 采样 Trait 与 4B/3B 组头、A 子头、`rowzero`/`strip64`、420/422 向量，字号 ≥6.8pt）；全部表内向量经 C99+Python 双解码对账。 | 2.0h（与 T3 并行） |
| **T5 (P0) 交叉验收与封板报告** | `docs/qoi-next-validation-21.md`、`research/qoi-next/README.md` | 后验收 `/agy-headless` 审计、全量 SHA-256 与 7 条约束逐条定案。 | 1.0h |

**封板硬门禁（任一失败即阻断）**：
1. **行数与卫生**：4:4:4 核心 **≤750 counted / `tools18` 7/7 PASS**；420/422 扩展核 **≤1,350（止损 1,400）**、0 压行/0 逗号串行、x86-64/aarch64 严格 C99 零告警。
2. **正确性**：`wide16` 1,006 项 + RGB256（`diffs=0`）+ 420 506 项（`diffs=0`）+ 派生 4:4:4/4:2:2 全回环 0 失败；ASan/UBSan、aarch64 QEMU、双独立 Python 解码器各 ≥10k fuzz、AVX2/NEON 60,612 块对拍全部 0 失败。
3. **静默 Gate（95% CI 下界）**：RGB 编/解 **>1.05× QOI** 且 vs `exp19` **≥0.97×**；RGBA 编 **>1.70× QOI**、解 **≥exp19（>1.45× QOI）**；I420 编/解 **≥1.05×/≥1.35× QOY3**（350/350 胜）、YUVA 编/解 **≥1.15×/≥1.70× QOY4**（111/119 维持）且 vs `exp19_yuv` **≥0.98×**；I422/YUVA422P 满足 §二单调性与吞吐下限；strip64 字节增量 ≤0.6%、4 线程 ≥2.8×。
4. **规范**：两份 PDF 三路校验严格 **各 2 页 A4**，向量 100% 跨解码通过。总墙钟时间盒 **≤8 小时**。

---

### 四、必须向用户明示的约束取舍

1. **核心合规 vs E+ 总量**：正式核心标准（4:4:4）严守 **≤750 行 / 2 页 PDF**；但 E+ 整体含可选扩展头后总代码约 **2,050–2,130 行**、文档为**两份独立 2 页 PDF**，且 420+422 扩展核若不做 `qn_enc_block`/`qn_enc16` 深度合并可能贴近或略超 1,350 行（需接受 1,400 止损或回退仅 4:2:0）。
2. **4:2:2 与 YUV444 无原生数据、无上游 QOY 基线**：无法宣称这两类采样“击败 QOY”，测试结论仅针对 RGB 确定性派生素材上的无损回环、压缩单调性与 LZ4 Fast 对照。
3. **4:4:4 像素核的结构性边界**：RGB 相对历史不合规 `ref16` 维持 **+14.69%**（对 QOI −10.80%，`r10a50` +72 B），RGBA 解码目标纠偏为 **≥exp19（>1.45×）**；且像素核无块内数据级 SIMD，仅以“布局加载层 SIMD + 64 行 strip 并行”满足 SIMD/SIMT 约束（满血块级 SIMD 仅在 420/422 扩展核提供）。
4. **双容器/双语法并存**：E+ 交付 `"QP"`（4:4:4 像素核）与 `"QNC3"`（4:2:0/4:2:2 小端块核）两套独立格式，需在对外定位中明确区分“主标准”与“可选子采样扩展”。
