**验收总判**：**T1 与 T2 均达到第 21 轮“代码冻结并送检静默 Gate”标准，但尚未达到 E+ 最终封板门禁**。用户关于“4:2:0 与 4:2:2 共用同一算法、不同采样 Trait”的命题已被 [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/qoi_yuv.h) 实测证明可行；当前缺口在于并行的 `spec21`/`verify21` 收口、`wide16` 全量回归、正式独占静默 95% CI Gate，以及 `strip64` 规范口径定案。

---

### 1. 4:2:0 / 4:2:2 共享采样 Trait 验收与诚实表述口径

**结论：可行性已充分证明，足以肯定回复用户并进入冻结送检；但需待静默复核与独立解码验证后再最终封板。**

核查 [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/qoi_yuv.h) 源码确认：16 样本 SWAR 块编解码主干（`qn_plan`/`qn_emit`/`qn_enc_core`/`qn_dec16`/`qn_dec_tail`/`qn_flush_run`）完全采样无关；宏组层仅通过编译期常量 `sy∈{2,1}`（经 `qn_encode_420/422` 与 `qn_decode_420/422` 包装特化，零运行时分支）切换 4 处差异（32×2 vs 32×1 行组、4B vs 3B 普通头、4 块 vs 2 块 Alpha 子头、`QNC3` flags `0x01/0x15` vs `0x41/0x55`），与 [pre_round21_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round21/agy/pre_round21_response.md) 设计完全吻合。

- **支撑证据扎实**：4:2:0 全 506 项与 `exp19_yuv` 逐字节 `diffs=0`、双向交叉解码 0 失败、I420 保持 350/350 胜 QOY3，短筛 I420 1.010×/1.090× `exp19`；4:2:2 898 项全量回环、ASan/UBSan、aarch64 QEMU、AVX2/NEON 60,612 块对拍全部 0 失败；102 项子集短筛 I422/I420 吞吐 0.9788×/1.0794×（≥0.85×）、省 LZ4 39.48%，证明采样 Trait 未引入显著效率损失。
- **行数判定**：1,382 counted 超 1,350 目标 32 行，但 **≤1,400 止损**且 0 压行/0 逗号串行（仅 1 行 121 字符）。源码中保留出线包装是为了避免 420 解码器过度内联导致 I-cache 退化（实测全内联曾掉速至 0.91–0.94×），取舍合理，不触发“回退仅 4:2:0”。
- **源码审计发现 2 处需同步 `spec21`/`verify21` 的细节**：① 4:2:2 `am=2` Alpha 子头在 `n1==0` 时拒绝非零右块字段，而普通组头 Y 的 `f1` 在 `n1==0` 时被 `qn_dec_blk` 忽略；4:2:0 新增 `am=2` 高 2 位保留位校验——规范与独立 Python 解码器必须精确对齐，防 fuzz 分歧。② [monotonic444.c](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/monotonic444.c) 调的是只读 `exp20_unified`，建议 `verify21` 改用冻结的 `c99ref21_core` 重核。
- **对外必须诚实声明 5 项边界**：① 4:2:2 449 项系 RGB 确定性派生（BT.601 + 水平 2×1 盒平均），非原生 4:2:2 采集；② 上游 QOY 无 4:2:2 模式，不设虚假“胜 QOY422”宣称，仅以 LZ4 Fast 与同源单调性对照；③ 同源聚合单调（I420<I422<I444）严格成立，但逐项非全单调（I422<I444 为 333/449，系块核与像素核编码机理不同所致）；④ 扩展核按独立预算计（1,382 行/916 分号/58 KB，按主标准 800 行口径如实为 3/7 FAIL），严守“可选扩展核”定位；⑤ [timing_yuva_strat.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/results/timing_yuva_strat.json) 显示 YUVA vs `exp19` 短筛 MB/s 0.950×/0.958×，虽 `instr/B` 更优/持平（8.17 vs 8.31，4.52 vs 4.49）且 `exp19` 单轮波动达 12%，仍须经静默 95% CI 复核，未复核前不可宣称 YUVA 零回退。

---

### 2. T1（4:4:4 核心）门禁验收

**结论：静态规范、正确性与短筛性能全部达标，可冻结并直接进入静默 Gate；唯一遗留风险是 `strip64` 规范口径。**

- **静态与正确性满分**：[qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_core/qoi_unified.h) + [qoi_unified_core.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_core/qoi_unified_core.h) 收敛为 2 头 **750 counted / 357 分号 / 32,552 B**，`tools18` **7/7 PASS**；256 项与 `exp19_rgb` `diffs=0`；O2 / ASan+UBSan / aarch64 QEMU 全过 28,351 checks；30 排列与 4:4:4 视图互换 0 失败。
- **性能可接受并进静默 Gate**：RGB 解码通过紧排强制内联 + `QP_LIKELY(INDEX)` + 惰性行边界彻底修复回退（`instr/B` 10.87→10.33，配对 1.018×/中位 1.025× `exp19`，1.238× QOI）；RGB 编码 1.071× `exp19`。RGBA 编码配对 0.984×（中位 1.093×），核查 [timing.json](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_core/results/timing.json) `instr/B` 精确持平（4.1474 vs 4.1474），属 loadavg≈2 短筛噪声且 ≥0.97× 门禁，解码更达 1.101× `exp19`。
- **I444 511 MB/s 评估**：可接受。550 MB/s 本是非强制参考线，消融实证平面解码 `instr/B` 已大降 16.1%（15.54→13.04），低负载交错已达 525–573 MB/s；唯一备注是 `qpu_planar_fill/upcopy` 用 `volatile` 抑制 GCC16 向量化，合法但跨编译器需留意（另 RGB24 `QPU_DEC_AFTER_UP` 沿袭 `exp19` 会超读 1B 未初始化尾字节再掩码，ASan 无碍、MSan 需记档）。
- **`strip64` 未实现评估（重要）**：750 行已顶目标线，导致核心当前无原生多线程并行入口。为保 KISS 与 750 行红线，**不建议本轮强塞进核心**，但必须立刻通知 `spec21` 对齐口径——核心规范严守 `model∈{0,1}`，将 64 行条带并行降为“外层可选封装/未来扩展”，严禁规范写 `strip64` 而实现拒绝 `model>1`。

---

### 3. 剩余封板工作优先级、止损与第 21 / 22 轮切分建议

**强烈建议分两步收口：第 21 轮完成 `spec21` + `verify21` 后先提交 RC（Code+Spec Freeze），将 `wide16` 全量与独占静默 95% CI Gate 留作第 22 轮正式封板。** 静默 Gate 要求独占低负载（loadavg<0.3），强行混跑只会产出无效计时；先提交锁定 T1/T2+Spec 的 SHA 基线反而更利于独立审计。

- **P0（第 21 轮 RC 提交前必做）**：① `spec21` 交付双 2 页 A4 PDF + 双独立 Python 解码器（各 ≥10k fuzz 0 失败），同步修正上述 `strip64` 与 420/422 保留位口径；② `verify21` 独立复核 T1/T2 行数、SHA、256/506 项零漂移及 `c99ref21_core` 单调性；③ 提交时明确标注 `RC / 待第22轮静默Gate封板`。
- **P1（第 22 轮封板硬门禁）**：① 独占锁核跑正式静默 95% CI Gate（重点盯紧 T1 RGBA 编 ≥0.97× `exp19`、T2 YUVA 编/解 ≥0.98× `exp19` 及 422 吞吐）；② `wide16` 1,006 原生项（含 133 NV12/NV12A）全量回环；③ 产出终版报告与 `README.md` 封板定案。
- **止损线**：若第 22 轮静默下界证实 YUVA vs `exp19` 真实 <0.98×，优先对 `qoi_yuv.h` 做 1–2 次不超 1,400 行的代码布局微调；仍无法恢复才触发回退仅 4:2:0。

---

### 4. 对用户回复要点

1. **确认 4:2:0 UV 复制进像素核的实测结论**：[exp20_sampling](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp20_sampling/REPORT.md) 实测 A 路 I420 350 项比 QOY3 大 +53.41%（仅 91/350 胜）、速度仅 0.51× QOY3，确认 4:2:0 不可走像素核适配，已严格按确认的 **方案 E+** 推进。
2. **明确回答 4:2:0 / 4:2:2 共享 Trait**：实测**证明可行**。单头 `qoi_yuv.h`（1,382 行，独立扩展核预算）复用全部 16 样本块核，仅 4 处编译期采样 Trait 差异：4:2:0 506 项零字节漂移且保持 I420 350/350 胜 QOY3；4:2:2 在 RGB 确定性派生 449 项（898 回环）上 0 失败、聚合压缩严格单调（I420<I422<I444）、吞吐达 4:2:0 的 0.95–1.08×（省 LZ4 ~39%），SIMD 60,612 块对拍与 aarch64 QEMU 全过。同时明示非原生采集、无 QOY422 基线、逐项非全单调及 YUVA 短筛待静默复核。
3. **E+ 落地现状**：T1 4:4:4 统一主核已收敛为 2 头 **750 行（`tools18` 7/7 PASS）**，RGB/RGBA 256 项零漂移、RGB 解码回退已修复（`instr/B` −5%）；T2 420/422 扩展核完成实现与全量回环；双 2 页 PDF 规范与独立复核（`spec21`/`verify21`）并行收口中（`strip64` 不强塞 750 行主核，留作外层可选扩展）。
4. **剩余封板项**：本轮 `spec21`/`verify21` 通过后即提交 RC 冻结；正式封板仅余独占窗口下的 95% CI 静默 Gate（含 YUVA 复核）与 `wide16` 1,006 项全量回归，拟在第 22 轮最终收口。
