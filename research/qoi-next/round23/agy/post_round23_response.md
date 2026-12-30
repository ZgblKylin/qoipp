### 1. 交叉验收意见：完全认可 Go/No-Go 判定与核心结论

核验 [REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/REPORT.md)、[design_yuv444_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round23/agy/design_yuv444_response.md)、[release22/README.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/release22/README.md) 及 `results/` 原始日志后，**认可第 23 轮“技术可行、潜力大，但综合未达 Go，不并入 QNC4、不改冻结 E+、否决双 444”的正式判定**。

- **已核实的硬证据**：合成 5,889 项（O2/ASan+UBSan/aarch64 QEMU）与 449×4=1,796 流全回环 0 失败；块原语 29,181 B SHA-256 逐字节一致，旧解码器正确拒绝 4 个新 flags；420/422 四布局 449 项流哈希零差异、`instr/B` 最大 +0.17%；32×1 I444 聚合 **5.1664 bpp**（较 QP 6.2482 省 **17.31%**，YUVA 省 **17.39%**）稳过压缩 Go 线且全面胜出 16×1；QP 纯 RGB 消融实测 **562 counted**（−25.1%），256 项 RGB/RGBA 字节哈希全同、`instr/B` 精确 1.0000×。
- **否决依据充分**：仅 32×1 原型也达 **1,560 counted**（+178），突破 1,400 止损与 1,450 Go 线；2 页 PDF 尚无重排实证；I444 解码同台比值中位 **1.246×** 紧贴 1.25× 边界（YUVA 1.403× 稳过，No-Go 均未触发）。
- **独立复核发现的瑕疵（不改变结论）**：
  1. [bench_exp23.c](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/bench_exp23.c#L134-L183) 按源图布局（`rgb24`/`rgba32`）累计 `raw_n`（133.68 MB）作全部配置的统一分母，而非按 I444（121.20 MB）或 YUVA444P（161.60 MB）分算。**同格式比值（32×1/QP、32×1/16×1、32×1/LZ4）分子分母精确消去，结论完全有效**；但绝对值上 I444 MB/s 高估 +10.3%（真实 32×1 编约 642–695、解约 1,143–1,217 MB/s），YUVA 低估 −17.3%（真实编约 849–874、解约 1,456–1,527 MB/s）。同时 8 配置串行非交错导致单次比值波动偏大（QP 自身 606→734 MB/s）。
  2. [REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/REPORT.md) 两处文字微瑕：QP 消融两头字节合计实为 **23,152 B**（`14,139+9,013`，非 23,143 B）；I444 编码三轮中位区间为 **708–767 MB/s**（非 708–793）。

---

### 2. 给用户的最终答复要点与建议

1. **直接答复**：**可以做，且压缩率与块级并行潜力显著。** 采用 **32×1 六块**（4 B 零浪费头 + 复用 422 两块 Alpha 子头）实测 449 项派生 I444 为 **5.1664 bpp**（省 17.31%），指令数与吞吐整体优于或持平 QP 像素核，显著优于直觉的 16×1（5.5048 bpp）。但在现行行数/页数约束下 **不建议并入已封板的 E+（release22）**，且坚决不做“官方双 444”。
2. **数据与场景提醒**：上述 449 项是 RGB/RGBA 派生数据，**非原生 4:4:4、无 QOY444 上游基线**；聚合节省主要由大尺寸自然/游戏 `rgb24` 主导（−18.22%，160 胜/132 负），`rgba32` 仅省 2.54%（YUVA −5.94%，50 胜/107 负），全量逐项实为 **210 胜/239 负**（小 UI/图标图 QP 的 `INDEX64` 常更小）。另本轮仅验证块原语 SIMD 兼容，组级头编解码尚未向量化。
3. **若用户决定推进“方案 A（QP 纯 RGB 562 行 + QNC4 全 YUV 32×1-only）”**，需先书面确认 4 项取舍并按最小顺序推进：
   - **预算与重构**：原样合入 32×1 需将 QNC4 预算放宽至 **≥1,560 行**；若先做 `sx=1` 编译期采样 trait 合并进 [qoi_yuv444_exp.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/qoi_yuv444_exp.h#L1200-L1255) 的 `qn_encode_sy/dec_sy` 循环，有望压回 **~1,420–1,450 行**（仍破 1,400 止损，须放宽预算）。
   - **2 页规范可行性**：现有 QNC4 PDF 已贴近 7.6/6.9 pt 排版下限，须先试排验证能否容纳 32×1 几何，否则需接受超 2 页。
   - **QP 收缩代价**：QP 删 YUV 后降至 562 行且 RGB 零回归，但会破坏 release22 主标准 444 兼容，并失去 `qpu_view` 对 NV24/AYUV 的零拷贝支持，需重走 `gate22`/`wide22`/独立复核。
   - **吞吐静默复核**：须修复 `bench_exp23.c` 的 `raw_n` 字节口径、改为交错测试并在静默环境复核 I444 解码 1.25× 线，同时验证合并 trait 后 `i420_full320` 不再进一步恶化。

---

### 3. 是否需补充实验或可归档提交

**无需补充新实验，可直接归档提交为第 23 轮研究记录（冻结 `release22` 与 E+ 一字不动）。**
建议仅做最小文档收口：在 [REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/exp23_yuv444/REPORT.md) 补注 `bench_exp23.c` 的绝对 MB/s 换算说明（注明同格式比值无偏差），并顺手订正 `23,152 B` 与 `708–767 MB/s` 两处笔误，随后即可归档提交。仅当用户明确放宽 QNC4 预算并拍板启动方案 A 时，再单开新一轮实施 `sx=1` 合并、2 页 PDF 试排与静默门禁复测。
