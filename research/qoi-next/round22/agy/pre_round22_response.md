第 21 轮 E+ RC 证据扎实（详见 [qoi-next-validation-21.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-21.md) 与 [round21-verify/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round21-verify/REPORT.md)）。第 22 轮的目标应锁定为**“零架构扩张、最小化修复冲突、补齐正式静默与全量证据、体面封板”**。以下逐项给出可执行建议：

### 1) QNC3 版本冲突修复：推荐改名魔数为 `QNC4`

- **三案评估**：
  - **推荐：改魔数 `QNC3`→`QNC4`**。对 4:2:0 的影响仅限流首 4 字节（流总长仍为 `713,096,861 B`），`stream[4..end]`（含 flags/hflags/W/H 与全部载荷）对 `exp19_yuv` 仍保持 506 项 `diffs=0`；旧 `c99ref16` 解码器在首 4 字节即报 `ERR_MAGIC`，彻底杜绝将 `HALF_FIXED(tag15)` 误解为 `ESCAPE3` 或行首 `LEFT` 错位。同时 `hflags=0` 保持纯净供未来特性位复用，且 `QNC4` 与 `QNC3` 等长（4 字符、hex 仅 `33`→`34`），**零 PDF 重排风险、零行数与性能变化**。
  - **否决：在 `flags`/`hflags` 加版本位**。同样破坏与 `exp19` 整流逐字节一致，却污染特性位并保留 `QNC3` 同名歧义，长期 KISS 最差。
  - **次选：声明 `spec16` 作废并沿用 `QNC3`**。虽零改动，但同仓 `c99ref16` 与 `qnc3-spec16` 仍在库中且参与基线对照，留有长期隐性误解隐患；第 22 轮本就要重跑终版复核，改 `QNC4` 额外耗时不足 2 分钟，性价比最高（同时在终版报告与 [README.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/README.md) 显式标注 `spec16` 为已作废草稿）。
- **最小改动清单**（全仓实查仅 19 处字面量）：
  1. [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/qoi_yuv.h)：`qoi_next_parse_header` 与 `qoi_next_encode` 两处 `"QNC3"`→`"QNC4"` 及头注释（仍 1,382 行）。
  2. [tests_c99ref21_yuv.c](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/tests_c99ref21_yuv.c) 与 [verify_420.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/verify_420.py)：更新魔数断言；420 零漂移改为断言 `ref[:4]==b"QNC4"`、`exp19[:4]==b"QNC3"` 且 `ref[4:]==exp19[4:]`，双向交叉改测载荷 `qy_yuv_decode` 或映射首 4 字节。
  3. [QNC3-spec.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec21/QNC3-spec.md)（可落盘为终版 `QNC4-spec`）、8 个锚点 hex、源头 SHA，以及 [qnc3_decode.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec21/qnc3_decode.py) / [crosscheck_qnc3.py](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec21/crosscheck_qnc3.py)。
- **必须重跑清单**（无需重生成 11 GB 422 派生数据）：`tools18` 计行；严格 C99 x86/aarch64 编译 + O2/ASan+UBSan/QEMU `5,950` 单测 + 422 `898` 回环与 QEMU `24` 项；`verify_420` 506 项 `stream[4:]` `diffs=0`；重排 2 页 PDF + `validate_pdf.py` 三路校验与 SHA 闭环；Python `crosscheck` 10,500 fuzz `errors=[]`。

### 2) strip64 / rowzero / SIMT：不强塞核心，如实定界

- **先澄清代码现状**：审阅 [qoi_yuv.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/qoi_yuv.h)（L982–984、L1294）确认，`simd17` 的 **`rowzero`（YUV 行首 `gx==0` 时 LEFT 前驱恒为 0，无跨行负索引 `[-1]`）实际已内置于 `c99ref21_yuv` 默认语法中**；未实现的是帧内 **`strip64`**（QP `model` 仅 `0/1`，YUV `hflags` 恒 `0`）与独立 `rowzero` 标志（RGB `prev` 在寄存器内，[CUDA_COMPAT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/CUDA_COMPAT.md) 已论证无需改）。
- **结论：第 22 轮不要把 `strip64` 塞入核心或扩展核**。主核 [qoi_unified.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_core/qoi_unified.h) + [qoi_unified_core.h](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_core/qoi_unified_core.h) 已满 750 行，扩展核已 1,382 行逼近 1,400 止损；强加帧内条带会冲破预算并引发双规范重写。**可接受以“调用方按独立帧或 64 行带切片并行”作为 API 层并行说明**，同时将帧内 `strip64` 记为 `QP model bit1` / `QNC4 hflags bit0` 未来扩展，规范严守当前拒绝策略，绝不写纸面特性。
- **满足约束 #6 的最小证据与诚实口径**（直接复用已有实证并归档索引）：
  1. **SIMD**：扩展块核已有 AVX2/NEON 60,612 块逐字节等价（AVX2 编码 2.31×/解码 4.26×，NEON 经 QEMU 全过）；**诚实注明** 4:4:4 像素核为逐像素状态机，无块内 SIMD（仅布局转置层可向量化）。
  2. **SIMT**：引用三项既有证据——① 扩展核已默认落地 `rowzero` 消除负索引；② [CUDA_COMPAT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/simd17/CUDA_COMPAT.md) 的 16-lane warp-cooperative `__shfl_up_sync` 4 步前缀和映射及 RTX 2080 Ti PTX 冒烟（`mismatches=0`）；③ 762 项 `strip64` 字节消融（+0.56% 代价）证明未来开启帧内条带的可行性与已知代价。终版将约束 #6 诚实标为**“块级 SIMD 与 SIMT 架构兼容已验证；帧内 strip64 延后，当前由外层切片提供并行”**。

### 3) 正式静默 gate22 协议与 YUVA 0.95 处置

- **核心原则**：第 21 轮计时均为非静默 3×80 ms 短筛，**主体必须由第 22 轮独占静默 95% CI 重新验收**，测量前先冻结头文件 SHA 与清单（沿用 [PREREGISTRATION.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate15/PREREGISTRATION.md) 规范）。
- **静默判定与运行条件**：窗口前后跑 [check_quiet.sh](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/perf14/check_quiet.sh)，硬要求 `loadavg(1m) < 0.30`、无其他编译/agent/bench 进程、绑定单核（如 `CPU6`）1 秒采样 `busy_pct < 5%`；单线程、`CLOCK_MONOTONIC_RAW`、`--hw-counters`（验证 `all_hw_ok=1` 且 `instr/B` 逐位稳定）、统一 `public` API、纯 C99 `-O2`（无 `-march=native`）、同 suite 内候选与基线同轮随机交错。
- **最小可信套件与轮数**（总静默窗约 15–25 分钟）：
  - **主核 4 套件**：`rgb_strat`、`rgb_full59`、`rgba_strat`、`rgba_full148`（`qpu21` vs `qoi_c` + `qoi_plus19`）。
  - **扩展 420 4 套件**：`i420_strat`、`i420_full320`、`yuva_strat`、`yuva_full119`（`ref22yuv` vs `qoy_e2e` + `exp19yuv`，附 `lz4_fast` 记录）。
  - **扩展 422 与主核 444 补充 2 组**：422 固定 102 项子集同窗交错跑 `I420`/`I422`/`YUVA420P`/`YUVA422P` + `LZ4`（按轮配对核对 422/420 下界）；444 `yuvbench` 静默记录参考基线（550 MB/s 不作硬阻断）。
  - **轮数/时长/CI/复跑**：`strat` 与 `422/444` 跑 **7 轮 × 120 ms（30 ms warmup）**；`full` 大全集跑 **5 轮 × `target_ms=1`（每轮 ≥1 完整 pass + 1 warmup pass）**。全部以**同轮配对比 `R_i`** 的中位数及 10,000 次固定 seed bootstrap **95% CI 下界**判定（同步修正 T2 报告将中位比标为配对的术语），**零剔除样本**。通过线：RGB vs QOI 编/解 `>1.05×`，RGBA vs QOI 编 `>1.70×`、解 `>1.45×`（且 `≥exp19`），主核 vs `exp19` 4 项 `≥0.97×`；I420 vs QOY3 `≥1.05×`/`≥1.35×`，YUVA vs QOY4 `≥1.10×`/`≥1.75×`，I420 vs `exp19` `≥0.98×`；422/420 编/解 `≥0.85×`。**复跑规则**：仅当点估计在通过侧而 95% CI 跨阈值时，同条件补跑 **+5 轮**合并重算（上限 12 轮），仍跨线即 FAIL；点估计失败侧直接判 FAIL。
- **YUVA vs `exp19`（短筛 0.950/0.958 < 0.98）处置**：**先跑静默 gate 看 CI，切忌先盲改代码**。原因：编码 `instr/B` 已优于 `exp19`（8.17 vs 8.31），解码仅 +0.7%（4.52 vs 4.49），且 `verify21` 独立短筛测得 `0.999×/1.005×`（配对 `1.048×/1.005×`）未复现回落。若静默后 CI 下界确 `<0.98×`：① 检查 `cycles/B` 与反汇编，在 `≤1,400` 行内做**至多 1–2 次**零语法变动的 `QN_INLINE`/代码布局微调并复测；② 若仍落 2–3% 但对 `QOY4` 保持 ~1.16×/1.99× 大幅胜出，不自动砍 4:2:2，呈交静默数据请用户决定“接受 2–3% 代价保留 422”或“回退仅 420”。

### 4) wide16 全量验证映射与最终交付整合

- **1,139 项最小完整验证映射**（沿用 [wide16/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/wide16/REPORT.md) 框架，WSL 全跑约 4 分钟；`alpha` 65 项非图像布局除外）：
  1. **QP 主核原生 449 项**：`rgb24` 292 项 + `rgba32` 157 项全量回环（0 失败），统计对 `qoi_c` 全量字节与胜负（保留 `perf14` 256 项对 `exp19` `diffs=0`）。
  2. **QNC4 扩展核原生 557 项**：`i420` 400 项 + `yuva420p` 157 项全量回环（0 失败），统计对 `qoy_e2e` 全量字节与胜负，如实披露宽集新增少量负项（保留 506 项对 `exp19` 载荷 `diffs=0`）。
  3. **NV12/NV12A 转换语义 133 项**：`nv12` 118 项 + `nv12a` 15 项先验 `NV12↔I420`/`NV12A↔YUVA420P` 可逆（`conversion_ok=1`），再与 QOY 在同一转换输入上编解码并回转比对原始 raw（0 失败），报告须明示“转换语义，非原生 NV12 码流”。（①+②=**1,006 原生项**，合计 **1,139 全量**。）
  4. **派生 4:2:2 与 4:4:4 补齐**：422 派生 449×2 = 898 项回环（标明非原生、无 QOY422 对比）；将 [monotonic444.c](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref21_yuv/monotonic444.c) 的 444 编码器由 `exp20_unified` 换为冻结 **`c99ref21_core`** 重核 449 项聚合单调，消除跨版本参照问题；保留真实上采样 74 项 I444/YUVA444P 视图互换。
- **目录与 API 整合**：E+ 本质即“750 行主标准 + 可选扩展头”，**不要强行合并单头或发明破坏行数预算的统一运行时分发 API**。建议新建只读冻结发布目录（如 `research/qoi-next/release22/`，不动历史原型），分 `core/`（2 头 + `QP-spec.{md,pdf}` + `qp_decode.py`）与 `ext_yuv/`（单头 + `QNC4-spec.{md,pdf}` + `qnc4_decode.py`）并附总 `SHA256SUMS.txt` 与简明 `README.md`（可选附 ≤30 行应用层路由示例，不计入核心行数）。

### 5) 第 22 轮完成判据、最小交付清单与止损

- **可标记 goal 完成的 6 条硬判据**：
  1. `QNC4` 冲突修复落地，双 2 页 A4 PDF 三路校验 PASS、SHA 闭环、双 Python 解码各 ≥10,500 fuzz `errors=[]`，`crosscheck` C harness 清理未用函数以严格 `-Werror` 零告警编过。
  2. 主核 2 头 `≤750` counted 且 `tools18` 7/7 PASS；扩展单头 `≤1,400` 且 0 压行/0 逗号，对外明确“扩展核超 800 行主标准”。
  3. `wide16` 1,139 项 + 422 派生 898 项 + `c99ref21_core` 449 项单调 + O2/ASan+UBSan/aarch64 QEMU 全单测 + `simd17` 60,612 块对拍全部 0 失败。
  4. 正式静默 `gate22` 在 `loadavg<0.30`/锁核/`all_hw_ok=1` 下全部达标（若 YUVA vs `exp19` 留 2–3% 差距须获用户明示接受）。
  5. 独立 `verify22`（不参与实现/计时运行）复算冻结产物 SHA、计行、严格编译/单测/QEMU、规范与 fuzz、`gate22` 原始 CSV/CI 及 `wide22` 全量汇总，给出“技术证据 + 封板 gate 双 PASS”，并完成本轮后交叉验收。
  6. 最小最终交付集提交入库：`release22/`（双实现+双 PDF+双 Python+SHA）、`gate22/`（预注册+静默日志+原始 CSV/JSON）、`wide22/`、`round22-verify/REPORT.md`、封板总报告 `docs/qoi-next-validation-22.md`（含用户 7 条约束终判与全部已接受取舍清单）及更新的 [README.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/README.md)（大 raw 保持 ignored）。
- **第 22 轮硬止损**：严禁再改核心算子/哈希/预测器，不塞 `strip64`，不追 RGBA `>1.5×`/I444 `≥550 MB/s` 非强制线，不为 `wide16` 少量小图标字节负项过拟合；YUVA 布局微调最多 2 次、静默补测最多 `+5` 轮；若主核静默下出现无法解释的 `>3%` 回退或无法获取安静窗口，立即停止封板并如实上报，绝不放宽静默门槛强行标 PASS。
