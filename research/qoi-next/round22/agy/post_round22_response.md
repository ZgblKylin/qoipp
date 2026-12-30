**最终裁决建议：推荐方案 A——诚实接受 [gate22](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate22/REPORT.md) 预注册 FAIL，不再改动冻结实现、不跑“降门槛”的 `gate23`，补齐独立复核与只读发布包后按“有条件封板”呈交用户签收。**

### 1) `gate22` FAIL 与 E+ 封板的诚实定性（对照 7 约束）

**核心定性：对上游（约束 #4）的静默性能与聚合压缩已全面达标；`gate22` 判 FAIL 并非败给上游，而是未过我们自设的 `full` stretch 线与对 `exp19` 的紧 CI 线。**

- **对上游全面胜出**：[gate22/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate22/REPORT.md) 静默 CPU6 下，4 布局 × {strat, full} × {编, 解} **16/16 不仅点估计 >1.0×（1.066–1.956×），95% CI 下界也全部 ≥1.046×**；[wide22/REPORT.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/wide22/REPORT.md) 1,139 项压缩 **−14.184%**（1,111 胜/28 负；原生 1,006 项 −13.659%、988 胜/18 负）。
- **14 个失败单元（6 FAIL_POINT + 8 FAIL_CI）的三类根因**：
  1. **`strat` stretch 线误照搬到 `full`（4 FAIL_POINT + 2 FAIL_CI）**：`rgba_full148`（1.446/1.263 < 1.70/1.45）、`yuva_full119`（1.069/1.678 < 1.10/1.75）连上轮基线 **`exp19` 自身也未通过**（中位分别约 1.47/1.17、1.09/1.69，`i420_full320` 编约 1.04 < 1.05）。
  2. **扩展核对 `exp19` 的真实 3–4% 解码代价（2 FAIL_POINT）**：`i420_full320` 解 0.957×（CI 0.946–0.977，cycles/B +3.2%）、`yuva_strat` 解 0.964×（但 `yuva_full119` 解反为 1.025×），系共享 4:2:0/4:2:2 Trait 与收紧保留位校验的真实开销。
  3. **WSL2 无锁频噪声跨紧 CI 线（6 FAIL_CI）**：点估计 0.986–1.027×；如 `rgba_strat` 编 vs `exp19` 指令完全持平（4.147）、cycles 更优、中位更快，仍因 ±3–4% 轮间波动得 CI 下界 0.964 < 0.97。
- **用户 7 约束终判**（对照 [qoi-next-plan.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/qoi-next-plan.md)）：#1（C99 参考+上游基准，待发布目录集成闭合）、#5、#7 **PASS**；#4 **四原生布局静默速度 16/16 与聚合压缩 PASS**（附 28 小图标负项与 422/444 无基线注记）；#2 **相对上游 PASS，相对 `exp19` 主核 QP PASS（字节等价且解码提速），扩展核 QNC4 为“增 4:2:2 + 载荷零漂移换 3–4% 单项解码”的有代价权衡，未过自设 0.98 硬线**；#3 **主标准 QP 750 行/2 页 PASS，扩展核 1,382 行属 E+ 明示超 800 例外**；#6 **部分达成**（块核 SIMD+rowzero+PTX 冒烟已证，`strip64` 延后）。

### 2) 下一步方案对比与推荐（A / B / C / D）

- **首选方案 A（不改代码，接受 FAIL 如实封板）**：零代码扰动、零返工，完整守住 [PREREGISTRATION.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/gate22/PREREGISTRATION.md) 与 [pre_round22_response.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round22/agy/pre_round22_response.md)“绝不事后放宽门槛”的审计公信力；现有冻结头、双 2 页 PDF、`wide22` 与静默证据全部有效。
- **否决方案 B（小修扩展核再跑 `gate23`）**：成本高（1.5–3 h）、风险大、收益不成比例。改 `qoi_yuv.h` 即破坏冻结 SHA（`553f4bb6…`）且距 1,400 止损仅余 18 行，将连锁重跑计行、ASan/QEMU/SIMD、[qnc4-spec22](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc4-spec22/REPORT.md) PDF+10.5k fuzz、`wide22` QNC4 段及新静默窗口；更关键的是，**即便追平 `exp19`，仍过不了 `rgba_full148`/`yuva_full119` 的 stretch 线，且在 WSL2 无锁频下对 0.98 CI 下界仍有较高 `FAIL_CI` 风险**。
- **否决方案 C（不改代码仅降阈值重跑 `gate23`）**：看结果后把阈值降至 >1.0 重跑同一二进制属典型事后调门；`gate22` 已有完备静默 95% CI 证明 16/16 下界 ≥1.046×，重跑约 25 min 不增加任何技术信息，反而削弱预注册严肃性。
- **D（被动触发）**：仅在用户审阅 A 的封板报告后**明示拒绝接受 3–4% I420 解码代价**时，再按用户授权启动限时 B。

### 3) 方案 A 的终版表述与 Goal 判定（附用户执意选 B 的最小时间盒）

- **A 的报告表述**：禁止把 `gate22` 改标 PASS 或宣称“7 约束全 PASS”。采用**双层结论**：① 预注册 `gate22` 正式判定 **FAIL（22/36 PASS，6 FAIL_POINT，8 FAIL_CI）**，如实披露两处偏差（自身 loadavg 衰减等待与 strat 补跑 7→5 截断及 14 轮敏感性）；② 对照层给出 **vs 上游 16/16 CI 下界 ≥1.046×** 与 **`exp19` 自身在 `full` 的实测比值**，将取舍呈交用户裁决。
- **Goal 状态**：标注为 **“第 22 轮 E+ 封板交付完成（有条件结项 / Conditionally Closed）”**——工程交付与静默证据已闭环，待用户明示接受已知取舍后正式关闭总 Goal，不擅自替用户豁免。
- **若用户明确要求走 B（时间盒 ≤2.5 h，严禁改线格式/算子）**：仅对 `qoi_yuv.h` 做 1–2 次内联/函数布局微调（≤1,400 行）；重验 `tools18` + 严格编译/ASan/QEMU + `verify_420` 506 项 `stream[4:] diffs=0` + `qnc4-spec22` 更新源头 SHA/重建 2 页 PDF/10.5k fuzz + `wide22` QNC4 段；新预注册 `gate23` 仅测受影响 YUV 4 套件，并按与 `exp19` 同基准校准 `full` 阈值。

### 4) 剩余最终交付与须明示用户的关键限制

- **剩余 4 项最小交付**（纯整合与独立复核，不改冻结源码）：
  1. `research/qoi-next/release22/`：只读冻结发布包（`core/` 放 2 头+`QP-spec.{md,pdf}`+`qp_decode.py`；`ext_yuv/` 放 QNC4 单头+`QNC4-spec.{md,pdf}`+`qnc4_decode.py`；总 `SHA256SUMS.txt` 与简明 `README.md`）。
  2. `research/qoi-next/round22-verify/REPORT.md`（独立 `verify22`）：复算 `release22` SHA/计行/双 PDF/fuzz，独立重算 `wide22` 汇总与 `gate22` 原始 CSV/bootstrap CI/12 与 14 轮截断，给出“技术与审计 PASS、gate22 如实 FAIL”。
  3. 封板总报告 `docs/qoi-next-validation-22.md`（承接 [docs/qoi-next-validation-21.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/docs/qoi-next-validation-21.md)）：汇总 7 约束终判、双层 `gate22` 结论与用户签收清单。
  4. 更新 [research/qoi-next/README.md](file:///E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/README.md) 第 22 轮索引，明确标注 `QNC3-spec16` 作废，完成 Git 提交（大 raw 保持 ignored）。
- **须向用户明示的 6 项关键限制**：
  1. **扩展核超 800 行**：QNC4 单头 1,382 行/916 分号/58 KB，仅主核 QP（750 行）满足 ≤800，E+ 整体不得宣称 ≤800。
  2. **4:2:2 / 4:4:4 / NV12 口径**：422（898 项）与 444 均为 RGB 派生非原生采集，无 QOY422/YUV444 上游基线；NV12/NV12A 133 项为转换语义、非原生码流。
  3. **历史格式与命名边界（针对“QRNG?”）**：若指 **QNC3→QNC4**，旧 `QNC3-spec16`（tag15=ESCAPE3）已作废，旧 `exp19` `QNC3` 流需重标首 4 字节为 `QNC4` 才可解；若指第 8 轮 **QNRG** / 第 16 轮 `ref16` RGB，当前速度优先主核 `QP` 相对非合规 `ref16` 字节 +14.69%（对 QOI 仍 −11.6%～−19.2%）；若指随机性 **PRNG**，`gate22` 已固定 seed 并保留全部原始样本。
  4. **SIMD/SIMT 延后项**：`strip64` 延后（`QP model∈{0,1}`、`QNC4 hflags=0`），当前靠外层切片/帧级并行；4:4:4 像素核无块内 SIMD。
  5. **小图标微负与平台**：`wide22` 28 项极小图微差均为压缩率负项（0 正确性失败）；仅验证 GCC x86-64/aarch64(QEMU) 小端，未测 Clang/MSVC/大端。
  6. **测量局限**：WSL2 无 cpufreq 锁频（宿主机负载不可见），`gate22` 两处执行偏差已透明归档且不改总体结论。
