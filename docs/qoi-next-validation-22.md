# QOI Next 第二十二轮验证与封板：E+ 有条件封板（QNC4 版本化、wide22 全量、正式静默 gate22 FAIL_POINT、独立复核与 release22）

> **封板状态：E+ 有条件封板（Conditionally Closed，待用户签收）**：代码、规范、发布包与独立复核已闭环；**正式独占静默 gate22 判定 FAIL_POINT（FAIL，未通过）**，按 post-round22 顾问建议（方案 A）不在本轮改冻结实现、不降阈值重跑 gate23，以「带 FAIL 如实封板」呈交用户明示接受取舍。
> **正式验收判定：gate22 FAIL_POINT**：36 个 gated 判定单元 = **PASS 22 / FAIL_POINT 6 / FAIL_CI 8 / UNMEASURED 0**；14 个失败单元如实保留，预注册阈值、成员、seed 与统计方法均未事后修改。
> **对上游方向性结论**：4 布局 × {strat, full} × {编, 解} 共 **16 个比较点**（8 个方向）相对真正上游 QOI/QOY3/QOY4 的点估计 **全部 >1.0（1.066–1.956×）**，静默 95% CI 下界 **全部 ≥1.046×**；但未达自设 full stretch 线及相对上一轮 `exp19` 的部分紧 CI 线，**不得宣称 gate 通过或用户 7 条约束全部通过**。
> **用户 7 条约束终判**：#1、#5、#7 PASS；#3 主核与双规范 PASS（扩展核 1,382 行超 800 需用户接受）；#4 方向性 PASS、正式 gate FAIL；#2 FAIL/未闭合（相对 exp19 的 2–4% 解码回退与 CI 失败）；#6 部分 PASS（块核 SIMD/rowzero/SIMT 架构依据成立；strip64 延后、4:4:4 无块内 SIMD）。
> **版本状态**：`QNC3-spec16`（旧）与 `QNC3-spec21`（历史草稿）均已被 **QNC4** 取代并作废；QP 主标准规范不变。

本轮按用户第 21 轮后的确认（E+）与追问（“420 和 422 是否可以使用同一套算法，不同的采样 trait 来实现？”）完成最终封板：第 21 轮已交付主核 `c99ref21_core`（2 头 750 counted）与扩展核 `c99ref21_yuv`（单头 1,382 counted，4:2:0/4:2:2 共用采样 Trait）；第 22 轮完成 **QNC4 版本化**、**wide16 全量（wide22）**、**正式独占静默 gate22**、**独立复核 verify22** 与 **只读冻结发布包 release22**，并补齐封板总报告与研究索引。本轮前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）做封板方案评审与交叉验收。

子报告：[c99ref21_yuv](../research/qoi-next/c99ref21_yuv/REPORT.md) · [qnc4-spec22](../research/qoi-next/qnc4-spec22/REPORT.md) · [wide22](../research/qoi-next/wide22/REPORT.md) · [gate22](../research/qoi-next/gate22/REPORT.md) · [round22-verify](../research/qoi-next/round22-verify/REPORT.md) · [release22](../research/qoi-next/release22/README.md) / [REPORT](../research/qoi-next/release22/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round22/agy/pre_round22_response.md) / [post](../research/qoi-next/round22/agy/post_round22_response.md) · 上一轮 [validation-21](qoi-next-validation-21.md)

## 0. 封板结论摘要

- **E+ 有条件封板**：主标准 QP v1（`c99ref21_core` 2 头 750 counted / 357 分号 / 32,552 B，tools18 7/7 PASS，QP 规范 2 页 A4 460,831 B）与可选扩展 QNC4 v1（`c99ref21_yuv/qoi_yuv.h` 单头 1,382 counted / 1,425 物理行 / 916 分号 / 58,033 B，超 1,350 目标 32 行、≤1,400 止损；按主标准 800/800/44 KiB 三项硬检如实 FAIL；QNC4 规范 2 页 A4 561,628 B）均已冻结并打包为只读发布包 `release22/`。**封板条件**：用户明示接受 gate22 FAIL_POINT、扩展核超 800 行、相对 exp19 的 2–4% 解码回退、strip64/SIMT 延后等取舍；未获接受前总 Goal 不正式关闭。
- **正式静默 gate22 FAIL_POINT**：预注册冻结 `2026-12-30T18:16:00+08:00`（早于首条计时样本 18:16:36）；首窗 18:19:42–18:36:04（load1 0.25→0.26、CPU6 ≤1%）、补跑窗 18:36:31–18:46:17（load1 0.17→0.24）；36 单元 = **22 PASS / 6 FAIL_POINT / 8 FAIL_CI / 0 UNMEASURED**；全部 72 汇总行 `hw_ok=1`、`cpu=6`、`instr/B` 逐轮稳定（相对极差 ≤2.7e-5），无 UNMEASURED。14 个失败单元：RGBA full vs QOI 编/解（1.446/1.263 < 1.70/1.45）、I420 full vs exp19 解 0.957、YUVA strat vs exp19 解 0.964、YUVA full vs QOY4 编/解（1.069/1.678 < 1.10/1.75）为点估计失败，另有 8 个 CI 下界越线。
- **对上游全面胜出（方向性）**：相对真正上游 QOI/QOY，静默 gate 的 8 个方向（4 布局 × 编/解）、strat/full 共 16 点 **点估计全部 >1.0（1.066–1.956×），95% CI 下界全部 ≥1.046×**（最低 `i420_full320` 编 1.0664× QOY3，CI 下界 1.0457）；其中 7 个点估计 ≤1.0 的单元全部是相对上一轮 `exp19` 或 422/420 内部比较（阈值 ≥0.85 通过）。
- **QNC4 版本化**：`qoi_yuv.h` 仅 4 行 diff（2 行头注释 + 2 处 `QNC3`→`QNC4` 字面量），SHA-256 **`553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`**；行数/分号/字节不变；4:2:0 506 项总 **713,096,861 B**、**payload `stream[4:]` 与 exp19 `diffs=0`**、双向交叉解码 0 失败、I420 **350/350 胜 QOY3**；4:2:2 派生 898 项全回环 0 失败（1,258,944,777 B）；O2/ASan/QEMU 合成 **5,950/0**；422 抽样 ASan 54/0、QEMU 24/0；严格 C99 x86-64/aarch64 0 告警；AVX2/NEON **60,612** 块对拍通过。独立 Python 规范验证：504 编码项 + 108 手工向量（56 有效/52 负向）+ 10,500 fuzz `errors=[]`；`QNC4-spec.pdf` 561,628 B（SHA `0eb18d08…c026c2dfd`）严格 2 页 A4、validation passed。
- **wide22 全量正确性**：wide16 1,139 项 = 449 QP 原生（rgb24 292 + rgba32 157）+ 557 QNC4 原生（i420 400 + yuva420p 157）+ 133 NV12/NV12A 转换语义（118 + 15）；2,278 次 codec 回环全部通过、0 失败。候选 **2,016,990,320 B vs 上游 2,350,355,613 B = −333,365,293 B（−14.183611%）**，**1,111 胜 / 0 平 / 28 负**；原生 1,006 项 −13.659%、988 胜/18 负。28 个负项全部为小图标/极小 raw 的压缩率微差（1–3,293 B），**0 正确性失败**。派生 4:2:2 898 项回环 0 失败（1,258,944,777 B，4.1039 bpp，非原生、无 QOY422 基线）；4:4:4 单调 449 项 `bad=0`（I420 522,141,951 < I422 627,084,216 < I444 958,362,300；YUVA420P 526,627,097 < YUVA422P 631,860,561 < YUVA444P 965,086,381；逐项非全单调 436/333/323 与 442/326/321）；perf14 固定集交叉核对 **14/14 吻合**。
- **独立复核 verify22**：技术证据总体 PASS；确认 gate22 FAIL_POINT 与全部关键数字（独立复算 36 单元 22/6/8/0、48 条配对最大偏差 4.98e-7、752 条样本 `hw_ok=1`/`cpu=6`、instr/B 极差 2.73e-5）；复核 release22 `SHA256SUMS.txt` **14/14 OK**、9 个冻结产物与源逐字节一致（9/9）、两份 PDF 2 页 A4。两处低严重性文档瑕疵已记录（release22 把独立的 422 子集并入「8 套件」计数；打包时本报告尚未落盘，现已补齐）。
- **release22 冻结包**：共 15 个文件（README/REPORT/RELEASE_INFO/SHA256SUMS 4 个顶层 + core 6 个 + ext_yuv 5 个），SHA256SUMS 覆盖除自身外 14 个文件且 14/14 OK；冻结 SHA：core `qoi_unified.h` `b4933bdc…cd3f`、`qoi_unified_core.h` `a46cbe00…231c`、`QP-spec.pdf` `3dbae3a9…55bf`、ext `qoi_yuv.h` `553f4bb6…50b3`、`QNC4-spec.pdf` `0eb18d08…2dfd`。README 如实声明 gate FAIL、E+ 双格式、扩展核超主预算、422 派生、strip64 延后、QNC3 作废与 wide22 数字；**本包不是 gate 通过声明**。
- **post-round22 顾问建议（方案 A）**：诚实接受 gate22 FAIL，不改冻结实现、不降阈值重跑 gate23；补齐 verify/release/报告并「有条件封板」呈交用户签收；若用户明确拒绝接受取舍，再限时 ≤2.5 h 做仅 YUV 解码小幅布局/内联微调（不改线格式/算子）并新预注册 gate23。Goal 待用户明示接受后正式关闭；本报告按条件封板表述。
- **未闭合项（须用户签收或进入第 23 轮）**：① gate22 FAIL_POINT（14 失败单元）；② 约束 #2 相对 exp19 的 2–4% 解码回退与 CI 失败；③ 约束 #3 扩展核 1,382 行超 800/800/44 KiB；④ 约束 #4 正式 gate FAIL（方向性优于上游已证）；⑤ 约束 #6 strip64 延后、4:4:4 无块内 SIMD、无独立 CUDA/SIMT 端口；⑥ Goal 未正式关闭。
- **Git**：第 22 轮**尚未提交**；本报告写作时 HEAD `c966913` `docs: record twenty-first-round commit reference`。本轮未执行 `git add`/`commit`/`stage`；§9 留 §Commit 待 lead 补记。

## 1. 流程、pre/post agy 与验收对照

- 本轮 Timeline 为 `tree=tree-f98d717a2e44818d`（“QOI Next 第22轮：E+ 最终封板”），tasks=`finalize`；本报告对应共享任务板 **`task-122`**，子任务为 QNC4 版本化与规范 `task-117`（`qnc4`）、wide22 `task-118`（`wide22`）、正式静默 gate `task-119`（`gate22`）、冻结发布包 `task-120`（`release22`）、独立复核 `task-121`（`verify22`）。写入范围仅 `docs/qoi-next-validation-22.md` 与 `research/qoi-next/README.md`；各子任务只写各自目录与 ignored `bin/qoi-next-research/build-*`；`c99ref21_core/`、`exp19_*`、`third_party/`、`tools18/`、`bin/data/` 保持只读（`c99ref21_yuv/` 仅本轮任务范围内的魔数/断言/报告更新）；未执行 `git add`/`commit`/`stage`。
- **用户输入**：第 21 轮后用户确认按 **方案 E+** 走（4:4:4 统一 Trait 单核为正式核心标准 + 4:2:0/4:2:2 采样 Trait 块核为可选独立扩展头），并追问 **“420 和 422 是否可以使用同一套算法，不同的采样 trait 来实现？”**。第 21 轮已交付 `c99ref21_core`（750 counted）与 `c99ref21_yuv`（1,382 counted，420/422 共享采样 trait，实测可行）；第 22 轮为最终封板：QNC4 版本化、wide16 全量、正式独占静默 gate22、独立 verify22 与 release22。
- **迭代前讨论**：`gemini-4-neon-xhigh`，conversation **`c0b31809-ce42-4e17-a736-2511b47bd9ec`**；提示词与响应保存于 [pre_round22_prompt.md](../research/qoi-next/round22/agy/pre_round22_prompt.md)、[pre_round22_response.md](../research/qoi-next/round22/agy/pre_round22_response.md)，另有 `pre_round22_result.json`、`pre_round22_agy.log`、`pre_round22_stderr.log`。
- **迭代后交叉验收**：`gemini-4-neon-xhigh`，conversation **`ff3765b6-c7e4-4d20-88c6-fbeb63fdd724`**；提示词与响应保存于 [post_round22_prompt.md](../research/qoi-next/round22/agy/post_round22_prompt.md)、[post_round22_response.md](../research/qoi-next/round22/agy/post_round22_response.md)，另有 `post_round22_result.json`、`post_round22_agy.log`、`post_round22_stderr.log`。
- **预讨论要点（已执行）**：① QNC3 版本冲突推荐改魔数 `QNC4`（只影响流首 4 字节、payload 不变、零 PDF 重排风险，同时显式标注 `QNC3-spec16` 作废）；② strip64 不强塞核心/扩展，按 API 层独立帧或 64 行条带切片并行，帧内 strip64 记为未来 `QP model bit1` / `QNC4 hflags bit0` 扩展；③ 正式静默 gate22 采用预注册、独占静默、单线程绑核、public API、硬件计数、10,000 次固定 seed bootstrap 95% CI、点估计失败即 FAIL_POINT、CI 跨线 +5 轮补跑（上限 12）；④ wide16 全量映射为 449 QP + 557 QNC4 + 133 NV12/NV12A 转换语义，422 派生 898 项、444 改用冻结 `c99ref21_core` 重核单调；⑤ 最小最终交付为 release22、verify22、封板报告与 README 更新。
- **后验收要点**：推荐 **方案 A**——诚实接受 gate22 FAIL_POINT，不改冻结实现、不降阈值重跑 gate23；补齐 verify/release/报告后按「有条件封板」呈交用户签收；若用户明确拒绝接受取舍，再限时 ≤2.5 h 仅做 YUV 解码小幅布局/内联微调（不改线格式/算子）并新预注册 gate23。禁止把 gate22 改标 PASS 或宣称「7 约束全 PASS」；Goal 应待用户明示接受后正式关闭。
- **范围**：本轮完成 QNC4 版本化与 QNC4 规范、wide22 全量正确性/字节、gate22 正式静默、verify22 独立复核、release22 冻结包与本报告；**未做**：任何实现/规范/阈值变更、gate23、strip64 实现、CUDA/SIMT 端口、原生 422/444 采集、Clang/MSVC/32 位/大端验证。

### 1.1 预讨论验收清单与实测对照

| 验收项（pre-round22） | 实测（第 22 轮） | 判定 |
|---|---|---|
| QNC3→QNC4 版本化，最小改动、payload 零回退 | 仅 4 行 diff（2 注释 + 2 处字面量）；420 的 506 项 `stream[4:]` diffs=0、总字节 713,096,861 B 不变；双向交叉 0 失败 | **PASS** |
| QNC4 规范 2 页 A4、独立 Python、≥10,500 fuzz、SHA 闭环 | `QNC4-spec.pdf` 561,628 B、三路页数=2、A4、`validation passed`；504 编码 + 108 手工（56 有效/52 负向）+ 10,500 fuzz `errors=[]`；独立重跑一致 | **PASS** |
| 必须重跑的验证清单 | 计行 1,382/1,425/916/58,033 不变；严格 C99 x86/aarch64 0 告警；O2/ASan/QEMU 5,950/0；422 898 项全量 0 失败、ASan 54/0、QEMU 24/0；AVX2/NEON 60,612 块 0 失败；`verify_420` 506 项 payload diffs=0、I420 350/350 | **PASS** |
| wide16 全量 1,139 项映射与回环 | 1,139 项 × 2 codec = 2,278 次回环 0 失败；133 项 NV12/NV12A 转换可逆且解码回转一致；候选 2,016,990,320 B vs 上游 2,350,355,613 B（−14.184%），1,111/0/28 | **PASS（28 负项如实披露）** |
| 422 派生 898 项 + 444 改用冻结 core 单调 | 898 项 0 失败、1,258,944,777 B（4.1039 bpp，非原生、无 QOY422 基线）；444 449 项 `bad=0`、聚合严格单调、逐项计数同 round21、六字段与 round21 逐项 diffs=0；固定集 14/14 | **PASS** |
| 正式独占静默 gate22（预注册/静默/95% CI/复跑规则） | 预注册 18:16:00 早于计时 18:16:36；36 单元 22 PASS / 6 FAIL_POINT / 8 FAIL_CI / 0 UNMEASURED；72 行 hw_ok=1、CPU6、instr/B 稳定；总体 **FAIL_POINT** | **FAIL（如实保留）** |
| 正式 gate 全达标 | 14 个失败单元（含 RGBA full stretch、I420/YUVA 相对 exp19 回退、YUVA full stretch 与多处 CI 边界） | **未达标（FAIL_POINT）** |
| 独立 verify22 + release22 + 封板文档 | verify22 技术证据 PASS、gate22 FAIL_POINT 确认；release22 15 文件、SHA256SUMS 14/14、9/9 源一致、双 PDF 2 页 A4；本报告与 README 更新落盘 | **PASS（文档瑕疵已记录）** |
| 用户 7 条约束全部闭合 | #2 FAIL/未闭合、#3 扩展超 800 需接受、#4 正式 gate FAIL、#6 部分 PASS | **未闭合 / 需用户签收** |

## 2. QNC4 版本化与双规范

### 2.1 版本化变更、SHA 与行数

- **变更内容**：扩展核容器魔数 `QNC3`→`QNC4`（hex `51 4e 43 34` 替代 `51 4e 43 33`）；仅 4 行 diff：`qoi_yuv.h` 头注释 2 行、`qoi_next_parse_header` 中 `memcmp(stream, "QNC3", 4)`、`qoi_next_encode` 中 `memcpy(buf, "QNC3", 4)`（与第 21 轮提交 `2d710a3` 的头文件相比）。flags、hflags=0、14 B 头布局、语法、载荷、enum/错误码/API 语义与其余行为全部不变。
- **目的**：消除与作废 `QNC3-spec16`（`c99ref16/qoi_next.h`，tag15=ESCAPE3 等，同名同 flags 不同语法）的冲突；旧 `c99ref16` 解码器在首 4 字节即报 `ERR_MAGIC`，不会再误把 `HALF_FIXED(tag15)` 当作 `ESCAPE3` 或错位行首 `LEFT`。
- **新 `qoi_yuv.h` SHA-256**：`553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`；`tests_c99ref21_yuv.c` 断言流首 `QNC4` 并拒绝旧 `QNC3`（保持 `checks=5950`）；新增 verify-only 包装插件 `xdec_qnc3.c`/`xdec_qnc4.c` 仅重标流首 4 字节做双向交叉，载荷不触碰。

| 文件 | counted | 物理行 | 分号 | bytes | 目标/止损 | tools18 |
|---|---:|---:|---:|---:|---|---|
| `c99ref21_yuv/qoi_yuv.h`（QNC4） | **1,382** | 1,425 | 916 | 58,033 | 目标 ≤1,350（超 32）、止损 ≤1,400（未触发） | 4/7 PASS；3/7 FAIL 为 counted/分号/bytes 三项主标准预算项；>120 行 1（第 913 行 121 字符）、>140 行 0、逗号串行 0、压行 0 |
| `c99ref21_core/qoi_unified.h` + `qoi_unified_core.h`（QP，未改） | **750** | 781 | 357 | 32,552 | 目标 ≤750、硬限 ≤800；≤800 分号、≤44 KiB | 7/7 PASS |

- **扩展核预算定位**：1,382 counted / 916 分号 / 58,033 B，属于 E+ 明示的「可选、超 800 行的扩展组件」，仅以 ≤1,400 止损保留；**E+ 整体不得宣称 ≤800 行或 ≤1,350 行**。按主标准 800/800/44 KiB 三项硬检如实 FAIL（4/7 PASS、3/7 FAIL）。

### 2.2 双规范：QP 不变、QNC4 取代旧 QNC3

| 规范 | 文件 | SHA-256 | PDF 大小/页数 | 状态 |
|---|---|---|---|---|
| QP v1（主标准） | `qp-spec21/QP-spec.md` / `QP-spec.pdf` | md `a1e525cc…d2e2bef5`；pdf `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` | 460,831 B / 严格 2 页 A4 | **有效，未变**；独立 Python `qp_decode.py` 与 10,500 fuzz 沿用 round21/21-verify |
| QNC4 v1（扩展） | `qnc4-spec22/QNC4-spec.md` / `QNC4-spec.pdf` | md `25ef4800…a735f5`；pdf `0eb18d0891b85d31b47962eb2c31bab8cbe2148f97ac1f60ab2bf79c026c2dfd` | 561,628 B / 严格 2 页 A4 | **唯一有效扩展规范**；取代 `QNC3-spec16` 与 `QNC3-spec21` |
| QNC3（旧/草稿） | `qnc3-spec16`、`qnc3-spec21` | 历史 SHA 仅归档 | — | **作废**；仅作历史记录，旧文档/解码器不得用于新流 |

- **QNC4 规范校验**：`QNC4-spec.pdf` 561,628 B，SHA `0eb18d08…c026c2dfd`；三路页数（pypdf=2、PyMuPDF=2、原始 `/Count=2`）与 A4 判定 `validation passed=true`；196 个 markdown 代码跨度全部出现在 PDF 抽取文本；8 个锚点 hex（`514e4334…`）与公式齐全；哈希闭环（md/html/pdf/源头 SHA 与当前文件一致）。
- **独立 Python 与交叉验证**（`qnc4-spec22/crosscheck_qnc4.py`）：编码用例 4 格式 × 14 尺寸 × 9 图案 = **504**（C 回环 504/504、Python 输出 504/504 逐字节一致、头 magic=`QNC4`/format/hflags/W/H 一致）；手工向量 **108**（56 有效 + 52 负向/头错误；含旧 `QNC3` 魔数→MAGIC、QNC4 截断→TRUNCATED，C/Python 接受性、长度、FNV-1a64、错误码一致）；fuzz **10,500**（跳过 14、接受 765、拒绝 9,721，`errors=[]`）；harness 严格 C99 `-Werror` 编译 0 告警。
- **旧 `QNC3` 流兼容说明**：`exp19_yuv` 与第 21 轮 `c99ref21_yuv` 输出（以及 `QNC3-spec21` 历史草稿）流与 QNC4 流仅首 4 字节不同（`stream[4:]` 逐字节相同）；如需解码，仅把首 4 字节重标为 `QNC4` 即可，或使用历史草稿 `qnc3-spec21/qnc3_decode.py`；**旧 `QNC3` 流不做直接解码支持（报 MAGIC）**。QP 核心规范完全不变。

### 2.3 QNC4 下的正确性复验（第 22 轮）

- **4:2:0 零回退**（`verify_420.py` 重跑）：506 项（8 个 YUV manifest，全部 perf14 YUV 项）；ref21 与 exp19 总字节均 **713,096,861 B**（payload 713,094,837 B）；`stream_diffs=0`、`payload_diffs=0`（`stream[4:]` diffs=0）、`header_diffs=0`、`length_diffs=0`；首 4 字节 ref21=`QNC4`、exp19=`QNC3`；payload 排序流 SHA-256 双方 `c71bf7ee3389422f38831007e2bd2672d7ef92c32db29c9a675f2150c0a5a010`；exp19 全流 SHA 仍为 `dad23a7c…aa9255d`（证明 exp19 未变），ref21 全流 SHA `8c783cac…463cb5`；双向交叉解码 0 失败；I420 **350/350 胜 QOY3**、ties=0、losses=0；YUVA 156 项与 exp19 字节相同。
- **4:2:2 派生**（确定性、非原生，无 QOY422 基线）：全量 **898 项**（449 I422 + 449 YUVA422P）回环 0 失败，`SUMMARY items=898 failures=0 stream_bytes=1258944777`；I422 627,084,216 B（4.0884 bpp）、YUVA422P 631,860,561 B（4.1195 bpp）；ASan 抽样 54 项 0 失败（108,163,042 B）、aarch64 QEMU 抽样 24 项 0 失败（14,004 B）。
- **合成/负向/跨平台**：`tests_c99ref21_yuv` O2 / ASan+UBSan / aarch64 QEMU 均 **checks=5950 failures=0**；严格 C99 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 日志 0 字节（含 xdec 包装插件）；simd17 AVX2/NEON **60,612 块 failures=0 PASS**；420 解码仅新增 am=2 头 bits22..23 保留位必须为 0 的校验，合法流不受影响（双向交叉证明）。
- **短筛（非最终，仅中间参考）**：`check.sh` 重跑（CPU9、public、3×80 ms、20 ms warmup，共享机 loadavg≈1.08）：I420 ref21/exp19 = 0.996× 编 / 0.990× 解；I420/QOY3 = 1.109×/1.394×；YUVA ref21/exp19 = 0.973×/1.006×；YUVA/QOY4 = 1.166×/2.163×；422 子集 I422/I420 = 1.1066×/1.0417×，YUVA422P/YUVA420P = 0.9264×/0.9393×。**最终性能以 gate22 为准**；短筛噪声与正式静默结果不完全一致已如实记录。
- **限制**：422 无原生采集、无 QOY422 基线；规范是语法+D 语义，§6 的 E 选择仅作兼容性说明；fuzz 以合法流变异为主（接受率约 7.3%），未承诺对畸形流的最坏运行时间上界；Python 解码器与 crosscheck 由规范作者自写（非第三方），verify22 独立重跑一致。

## 3. wide22：wide16 全量 1,139 项 + 派生 4:2:2 898 项 + 444 单调

### 3.1 映射、冻结与回环

| 段 | 布局 | 项数 | 候选（冻结） | 上游基线 | 性质 |
|---|---|---:|---|---|---|
| QP 原生 | rgb24 292 + rgba32 157 | 449 | `qpu21` = c99ref21_core `qpu_encode/qpu_decode` | `qoi_c` = third_party/qoi.h | 原生 |
| QNC4 原生 | i420 400 + yuva420p 157 | 557 | `ref21yuv` = c99ref21_yuv `qoi_next_encode/decode`（QNC4） | `qoy_e2e`（QOY3/QOY4 e2e） | 原生 |
| NV12/NV12A | nv12 118 + nv12a 15 | 133 | `ref21yuv`（先转 I420/YUVA420P） | `qoy_e2e`（同一转换输入） | **转换语义，非原生码流** |
| **wide16 合计** | 6 布局 | **1,139** | — | — | 1,006 原生 + 133 转换 |
| 派生 4:2:2 | i422 449 + yuva422p 449 | 898 | `ref21yuv`（QNC4） | 无（QOY 无 4:2:2） | RGB 派生，非原生 |
| 444 单调 | 同源 449 | 449 | I420/I422/I444 + YUVA 各三档 | 同源聚合 | I444/YUVA444P 用冻结 c99ref21_core |

- 构建前对 5 个冻结文件校验 SHA-256（`c99ref21_core` 2 头、`c99ref21_yuv/qoi_yuv.h`、只读 `wide16/wide_runner.c` 等）；严格 C99 x86-64 3 个新 TU + 2 插件 0 告警；aarch64 4 个交叉编译对象 0 告警（本轮未在 aarch64 运行，冻结头已有 round21 QEMU 证据）。
- **正确性**：1,139 项 × 2 codec = **2,278 次 codec 回环**全部通过（`roundtrip_ok=1`、`encode_rc=0`、`decode_rc=0`、`decoded_bytes=raw_bytes`）；133 项 NV12/NV12A 全部 `conversion_ok=1` 且解码回转与原 raw 逐字节一致；`wide_summary.json.failures=[]`、`checks.all_ok=true`。范围外：`alpha` 65 项非图像布局（沿用 wide16 口径）。

### 3.2 字节胜负（wide22 冻结实现 vs 上游）

| 布局 | 项数 | raw bytes | 候选流字节 | 上游流字节 | Δ | % | 胜/平/负 | 候选 bpp | 回环失败 |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|
| rgb24 | 292 | 3,313,719,636 | 1,047,677,910 | 1,185,624,122 | −137,946,212 | −11.635% | 291/0/1 | 7.5879 | 0 |
| rgba32 | 157 | 489,964,980 | 72,288,057 | 89,498,784 | −17,210,727 | −19.230% | 156/0/1 | 4.7212 | 0 |
| i420 | 400 | 2,197,916,237 | 679,943,810 | 808,374,815 | −128,431,005 | −15.888% | 392/0/8 | 3.7124 | 0 |
| yuva420p | 157 | 306,238,072 | 37,215,207 | 44,247,267 | −7,032,060 | −15.893% | 149/0/8 | 2.4306 | 0 |
| nv12* | 118 | 647,168,588 | 179,109,452 | 221,319,434 | −42,209,982 | −19.072% | 111/0/7 | 3.3211 | 0 |
| nv12a* | 15 | 17,098,740 | 755,884 | 1,291,191 | −535,307 | −41.458% | 12/0/3 | 0.8841 | 0 |
| **wide16 合计** | **1,139** | 6,972,106,253 | **2,016,990,320** | **2,350,355,613** | **−333,365,293** | **−14.183611%** | **1,111/0/28** | — | **0** |

| 分组 | 项数 | 候选流字节 | 上游流字节 | Δ | % | 胜/平/负 | 失败 |
|---|---:|---:|---:|---:|---:|---|---:|
| 原生 QP（rgb24+rgba32） | 449 | 1,119,965,967 | 1,275,122,906 | −155,156,939 | −12.168% | 447/0/2 | 0 |
| 原生 QNC4（i420+yuva420p） | 557 | 717,159,017 | 852,622,082 | −135,463,065 | −15.888% | 541/0/16 | 0 |
| **原生合计** | **1,006** | 1,837,124,984 | 2,127,744,988 | −290,620,004 | **−13.659%** | **988/0/18** | 0 |
| 转换 NV12/NV12A | 133 | 179,865,336 | 222,610,625 | −42,745,289 | −19.202% | 123/0/10 | 0 |

\* nv12/nv12a 为转换到 I420/YUVA420P 后的语义口径（码流是转换后 QNC4 码流，不是原生 NV12/NV12A 码流）；QNC4 公共 API 只接受 I420/YUVA420P/I422/YUVA422P。

### 3.3 28 个字节负项（非正确性失败）

- rgb24（1）：`real_icon_ignore` +14 B。
- rgba32（1）：`r10a50` +72 B（c99ref21_core 185 项 RGBA 中唯一负项，与 exp19 相同）。
- i420（8）：`syn_icon_antialiased` +3,293、`r11a02` +218、`real_icon_family` +209、`r9a05` +25、`syn_flat_semitransparent` +7、`syn_flat_transparent` +7、`r9a09` +3、`r9a18` +3。
- yuva420p（8）：`r10a52` +475、`r10a37` +304、`r10a44` +254、`r10a42` +210、`r10a41` +203、`real_icon_family` +116、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5。
- nv12*（7）：`syn_icon_antialiased` +3,293、`real_icon_family` +209、`r9a05` +25、`syn_flat_semitransparent` +7、`syn_flat_transparent` +7、`r9a09` +3、`r9a18` +3。
- nv12a*（3）：`real_icon_family` +116、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5。
- 说明：全部为小图标/极小 raw 的 1–3,293 B 级压缩率差异，**0 正确性失败**；固定集并集口径：QP RGBA 固定集 1 负（r10a50）、I420 固定集 0 负（保持 I420 350/350 胜 QOY3）、YUVA 固定集 8 负（原 6 + 新增 2）、rgb24 固定集 0 负；wide-only 新负项 i420 8、nv12 7、nv12a 3、rgb24 1。按 round22 止损要求不为这些负项过拟合调参；相对 wide16 EX16 原型新增/消解的负项见 wide22 REPORT §3.3。

### 3.4 派生 4:2:2（898 项，非原生）与 444 单调

| 布局 | 项数 | raw bytes | 像素 | QNC4 流字节 | bpp | 回环失败 | 与 round21 对照 |
|---|---:|---:|---:|---:|---:|---:|---|
| i422 | 449 | 2,454,160,053 | 1,227,064,457 | 627,084,216 | 4.0884 | 0 | 总量与 449/449 逐项一致 |
| yuva422p | 449 | 3,681,224,510 | 1,227,064,457 | 631,860,561 | 4.1195 | 0 | 总量与 449/449 逐项一致 |
| **合计** | **898** | 6,135,384,563 | 2,454,128,914 | **1,258,944,777** | **4.1039** | **0** | 898/898 一致 |

- 全部 898 项 magic `QNC4`、flags `0x41`（i422）/`0x55`（yuva422p）、header W/H 与解码尺寸/格式一致；数据由 `bin/data` 292 rgb24 + 157 rgba32 = 449 项按 BT.601 limited-range 整数公式 + 4:2:2 纯水平 2×1 盒平均确定性派生（非原生、无 QOY422 基线），**不给出对 QOY 的 422 胜率、不跨采样错比**。
- **444 单调（改用冻结 c99ref21_core 的 `qpu_encode_planar444`）**：449 项同源任务 `bad=0`；聚合 **I420 522,141,951 < I422 627,084,216 < I444 958,362,300**；**YUVA420P 526,627,097 < YUVA422P 631,860,561 < YUVA444P 965,086,381**；bpp 分别为 3.4042 / 4.0884 / 6.2482 与 3.4334 / 4.1195 / 6.2920。逐项非全单调如实：i420<i422 **436/449**、i422<i444 **333/449**、联合 **323/449**；yuva420p<yuva422p **442/449**、yuva422p<yuva444p **326/449**、联合 **321/449**。
- 与 round21 对比：I444 仍为 958,362,300 B、YUVA444P 仍为 965,086,381 B；六字段与 round21 `monotonic.csv` 逐项 diffs=0、计数一致——冻结 `c99ref21_core` 替换 `exp20_unified` 后在该 449 项派生集上输出字节完全相同（仅更换核心来源，未改派生输入/公式）。I444/YUVA444P 为最近邻上采样派生 4:4:4（非原生、无上游 YUV 4:4:4 基线）。

### 3.5 固定集核对、与 wide16 的对照及限制

- **perf14 固定集 14/14 吻合**：RGB/RGBA 6 个集合计 256 项 = 504,117,674 B，与 c99ref21_core `bytes_summary.json` 的总量、`sha256_of_sizes`、对 QOI 胜负一致；YUV 8 个集合计 506 项 = 713,096,861 B，与 `verify_420.json` 的总量、QOY 基线、I420 350/350 胜 QOY3 一致；wide16 历史各布局上游总量逐项相等。`fixed_set_crosscheck.all_match=true`。
- **与 wide16 EX16 原型历史对比**（同一 1,139 清单、同一上游）：wide16 1,913,291,374 B vs wide22 2,016,990,320 B（+103,698,946 B，+5.420%）；差异全部来自 RGB/RGBA 使用第 21 轮速度优先 QP（exp19 血统）取代 wide16 的 EX16 压缩优先原型（RGB/RGBA 合计 +121,216,671 B）；QNC4 四个 YUV 布局字节均下降（YUV 四布局 897,024,353 vs 914,542,078，−1.915%）；上游总量逐布局相等；wide16 为 1,121 胜/18 负，wide22 为 1,111 胜/28 负（负项差异见 §3.3）。**这是不同代际原型的预期差异，不是回退缺陷**；固定集 256 项与 round21 `qpu21` 逐项字节/汇总一致。
- **限制**：wide22 无计时、不含 95% CI，不参与 gate22；NV12/NV12A 仅转换语义；派生 422 非原生；444 单调为聚合验收；aarch64 仅严格交叉编译对象；未对 11 GB 全部 raw 重算 SHA（raw 存在性/大小由 runner 逐项校验并回环，派生清单 SHA 与 round21 记录一致）；`alpha` 65 项不在范围。

## 4. gate22：正式独占静默验收（FAIL_POINT）

### 4.1 预注册、输入审计与计时协议

- **预注册冻结**：`PREREGISTRATION.md`（SHA `3362f03d…3a313a`）与 `PREREGISTRATION.json`（`ad5a583f…cd2eee0`）落盘于 **2026-12-30T18:16:00+08:00**，早于任何计时样本（首条计时尝试 started **18:16:36**，冻结早于首次计时 36 s）。阈值、套件成员、seed、bootstrap、轮数、复跑规则与静默判据均冻结后未改。
- **冻结输入 SHA（节选）**：`c99ref21_core/qoi_unified.h` `b4933bdc…cd3f`；`qoi_unified_core.h` `a46cbe00…231c`；`c99ref21_yuv/qoi_yuv.h` `553f4bb6…50b3`；`exp19_rgb/qoi_plus.h` `e6dc7c27…9048c`；`exp19_yuv/qoi_yuv.h` `6565ca36…1b6200` / `qoi_yuv_api.h` `eee6fac3…127cfb`；`third_party/qoi.h` `34e75142…cf12ac`；`third_party/qoy.h` `be5bd322…ebdb53`；`gate22/bench_gate422.c` `6e55f545…44509`；`analyze_gate22.py` `fcd302a7…24150`；`build-gate22/perf_driver` `b55ec789…c70bf`。完整 41 源码/输入 + 24 二进制清单见 `results/frozen_inputs_sha256.json` 与预注册。
- **输入审计**（冻结前 `results/inputs_audit.json`）：8 套件 747 个 raw + 4×102 个 422 子集 raw 全部存在、大小一致、SHA-256 与 manifest 一致（0 失败）；422 子集 102 项 ID/raw 字节与 `timing_422_subset.json`、`timing_422_subset_ids.txt` 完全一致。
- **环境**：WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel i9-9900K @3.60 GHz，16 逻辑 CPU（8 核 ×2 HT）；GCC/G++ 16.2.1；liblz4 1.11.1；`perf_event_paranoid=2`；WSL 无 cpufreq（**未锁频**，如实记录）。
- **计时协议**：单线程、绑定逻辑 CPU6（每样本记录 `sched_getcpu` 实际 CPU）、`CLOCK_MONOTONIC_RAW`、统一 public 整图 API（每次调用分配输出）、`gcc -O2 -std=c99` / `g++ -O2 -std=c++14`（无 `-march=native`、无 SIMD 标志）；`perf_event_open` 用户态 instructions/cycles；所有样本必须 `hw_ok=1`。8 套件（4 core + 4 YUV）：strat `target_ms=120, warmup_ms=30, n=7`，full `target_ms=1, warmup_ms=0, n=5`；同 suite 内候选/基线每轮随机交错；422 固定 102 项子集（30 类、40,399,915 像素）16 job（4 布局 × codec/LZ4 编解）`7×120 ms`、seed 2209；444 参考 `7×120 ms`（顺序 job、非随机，仅参考）。
- **静默判据**（`check_quiet.sh`）：`loadavg(1m) < 0.30`、CPU6 1 秒采样 `busy_pct < 5.0%`、无其他 `perf_driver|bench_gate422|bench_yuv|yuvbench|gcc|cc1` 进程；窗口开始/结束及每次运行前后快照、全部记录 `quiet_checks.jsonl`。一次运行仅当 rc=0 且前后快照均满足才有效；否则移入 `raw_samples/invalid/` 全程保留。
- **统计**：`R_i = MB/s(cand, round i)/MB/s(base, round i)`（同 suite/来源/轮/op）；点估计 = 中位数；95% CI = 固定 seed `20261230`、10,000 次中位数 percentile bootstrap（`random.Random(20261230)`，nearest-rank `sorted[249]..sorted[9749]`）；零样本剔除。点估计失败 → `FAIL_POINT`（最终 FAIL，不复跑）；点估计过线但 CI 跨线 → 补跑 +5 轮合并（strat 7→12、full 5→10、422 7→12），合并总轮数 ≤12；合并后仍跨线 → `FAIL_CI`。阈值见下表（`>` 严格、`≥` 非严格）。

| 套件 | 条目 | raw 字节 | 候选 | 基线（门槛） | n / seed |
|---|---:|---:|---|---|---|
| rgb_strat | 12 | 203,866,488 | qpu21 | qoi_c (>1.05× 编/解)、qoi_plus19 (≥0.97× 编/解) | 7 / 2201 |
| rgb_full59 | 59 | 1,161,307,146 | qpu21 | qoi_c (>1.05×)、qoi_plus19 (≥0.97×) | 5 / 2202 |
| rgba_strat | 32 | 51,220,004 | qpu21 | qoi_c (>1.70× 编、>1.45× 解)、qoi_plus19 (≥0.97×) | 7 / 2203 |
| rgba_full148 | 148 | 318,129,564 | qpu21 | qoi_c (>1.70×/>1.45×)、qoi_plus19 (≥0.97×) | 5 / 2204 |
| i420_strat | 25 | 95,595,682 | ref21yuv | qoy_e2e (≥1.05× 编、≥1.35× 解)、exp19yuv (≥0.98×) | 7 / 2205 |
| i420_full320 | 320 | 2,078,679,780 | ref21yuv | qoy_e2e (≥1.05×/≥1.35×)、exp19yuv (≥0.98×) | 5 / 2206 |
| yuva_strat | 32 | 52,126,010 | ref21yuv | qoy_e2e (≥1.10× 编、≥1.75× 解)、exp19yuv (≥0.98×) | 7 / 2207 |
| yuva_full119 | 119 | 187,906,340 | ref21yuv | qoy_e2e (≥1.10×/≥1.75×)、exp19yuv (≥0.98×) | 5 / 2208 |
| 422_subset | 102 | i420 60,605,445 / i422 80,804,225 / yuva420p 101,005,360 / yuva422p 121,204,140 | ref21yuv | I422/I420、YUVA422P/YUVA420P ≥0.85× 编/解；LZ4 仅记录 | 7 / 2209 |

### 4.2 静默窗口证据与样本有效性

- **窗口**：首窗 **18:19:42 → 18:36:04**（开始前 load1 **0.25**、CPU6 **1.0%**、foreign 空；结束后 load1 **0.26**、CPU6 **0.0%**、foreign 空）；补跑窗 **18:36:31 → 18:46:17**（开始前 load1 **0.17**、CPU6 **0.0%**、foreign 空；结束后 load1 **0.24**、CPU6 **1.0%**、foreign 空）。
- **快照统计**：`quiet_checks.jsonl` 共 **177** 条：quiet=true **41**、quiet=false **136**；全部 177 条 `foreign_processes` 均为空；所有 quiet=true 记录均满足 load1<0.30 且 CPU6 busy<5%（quiet 记录最大 load1=0.29、最大 CPU6 busy=3.0%）；非 quiet 均为自身计时后的 loadavg 衰减等待（0.30–1.09）或个别 1 秒 CPU6 采样 7.0%/10.1% 被拒绝后继续等待。**没有任何有效运行的前后快照超阈值，也没有任何外部计时/编译进程**。
- **有效运行**：`run_log.jsonl` 18 条 = 17 条有效运行（8 初始套件 + 6 补跑套件 + 422 + 2 个 444 参考）+ 1 条无效 attempt（`raw_samples/invalid/rgb_strat__attempt1__rgb_strat.csv`，保留未进入判定）。17 条有效运行前后快照全部 quiet、foreign=[]、load1<0.30、CPU6<5%；有效运行前 load1 范围 0.17–0.29、后 0.24–0.29。
- **证据质量**：全部 72 个 (suite/422 layout × label × op) 汇总行 `hw_ok_all=1`、全部样本 `cpu=6`、`mode=public`；`instr/B` 逐轮相对极差最大 **2.7e-5**（≈逐位稳定）；每个 verify CSV 的 `own_public_ok` 失败数 0（public 模式回环 100% 通过）；422 驱动计时前逐项 encode→decode 回环全部通过。

### 4.3 36 个 gated 判定单元结果

**总判定：FAIL_POINT（FAIL）**；36 单元 = PASS 22 / FAIL_POINT 6 / FAIL_CI 8 / UNMEASURED 0。8 个 perf14 套件中仅 `rgb_strat`、`rgb_full59` 通过（2/8）；另有独立的 422 子集 4 单元全部 PASS、444 仅参考记录（注意：release22 文档把 422 子集并入「8 套件」计数，属低严重性措辞瑕疵，实际 8 套件通过 2 个）。

| 套件 | 判定 | 关键点估计与 CI |
|---|---|---|
| `rgb_strat` | **PASS** | vs QOI 编 1.1330 [1.0985,1.1612]、解 1.1942 [1.1614,1.2481]；vs exp19 编 1.0775 [1.0000,1.1163]、解 1.0221 [0.9826,1.0477] |
| `rgb_full59` | **PASS** | vs QOI 编 1.0686 [1.0560,1.0701]、解 1.1878 [1.1679,1.1906]；vs exp19 编 1.0339 [1.0221,1.0462]、解 1.0167 [0.9979,1.0287] |
| `rgba_strat` | **FAIL** | vs QOI 编 1.8546 [1.8217,1.9749]、解 1.5103 [1.4603,1.5519] PASS；vs exp19 编 0.9899 [0.9637,1.0586] **FAIL_CI**（CI 下界 0.964<0.97）、解 1.0125 PASS |
| `rgba_full148` | **FAIL** | vs QOI 编 **1.4458** [1.4039,1.5293] <1.70、解 **1.2634** [1.2291,1.3152] <1.45 均为 **FAIL_POINT**（均 >1.0）；vs exp19 编 1.0062、解 1.0826 PASS |
| `i420_strat` | **FAIL** | vs QOY3 编 1.1283 PASS、解 1.4312 [1.3457,1.4550] **FAIL_CI**（<1.35）；vs exp19 编 1.0098 [0.9730,1.0506]、解 1.0272 [0.9759,1.0519] **均 FAIL_CI**（CI 下界<0.98） |
| `i420_full320` | **FAIL** | vs QOY3 编 1.0664 [1.0457,1.0837] **FAIL_CI**（<1.05）、解 1.3822 PASS；vs exp19 编 0.9947 [0.9668,1.0291] **FAIL_CI**、解 **0.9574** [0.9464,0.9773] <0.98 **FAIL_POINT** |
| `yuva_strat` | **FAIL** | vs QOY4 编 1.2587、解 1.9562 PASS；vs exp19 编 0.9865 [0.9621,1.0079] **FAIL_CI**、解 **0.9644** [0.9419,1.0293] <0.98 **FAIL_POINT** |
| `yuva_full119` | **FAIL** | vs QOY4 编 **1.0690** [1.0470,1.1065] <1.10、解 **1.6782** [1.6380,1.7787] <1.75 均为 **FAIL_POINT**；vs exp19 编 1.0129 PASS、解 1.0251 [0.9701,1.0515] **FAIL_CI** |
| `422_subset` | **PASS** | I422/I420 编 1.0496 [1.0113,1.1408]、解 1.0119 [0.9639,1.0606]；YUVA422P/YUVA420P 编 0.9915 [0.9489,1.0019]、解 0.9557 [0.9482,0.9805]（≥0.85，4/4 PASS） |
| `444_reference` | RECORD_ONLY | I444 编 407.0 / 解 559.2 MB/s；YUVA444P 编 585.4 / 解 861.9 MB/s（无阈值；非原生上采样夹具、顺序 job） |

**全部 36 个 gated 单元明细（主分析 12/10 轮截断口径）**：

| # | 套件 | 候选/基线 | op | n | R 中位 | 95% CI | 阈值 | 判定 |
|---:|---|---|---|---:|---:|---|---:|---|
| 1 | rgb_strat | qpu21/qoi_c | encode | 7 | 1.1330 | [1.0985,1.1612] | >1.05 | PASS |
| 2 | rgb_strat | qpu21/qoi_c | decode | 7 | 1.1942 | [1.1614,1.2481] | >1.05 | PASS |
| 3 | rgb_strat | qpu21/qoi_plus19 | encode | 7 | 1.0775 | [1.0000,1.1163] | ≥0.97 | PASS |
| 4 | rgb_strat | qpu21/qoi_plus19 | decode | 7 | 1.0221 | [0.9826,1.0477] | ≥0.97 | PASS |
| 5 | rgb_full59 | qpu21/qoi_c | encode | 5 | 1.0686 | [1.0560,1.0701] | >1.05 | PASS |
| 6 | rgb_full59 | qpu21/qoi_c | decode | 5 | 1.1878 | [1.1679,1.1906] | >1.05 | PASS |
| 7 | rgb_full59 | qpu21/qoi_plus19 | encode | 5 | 1.0339 | [1.0221,1.0462] | ≥0.97 | PASS |
| 8 | rgb_full59 | qpu21/qoi_plus19 | decode | 5 | 1.0167 | [0.9979,1.0287] | ≥0.97 | PASS |
| 9 | rgba_strat | qpu21/qoi_c | encode | 12 | 1.8546 | [1.8217,1.9749] | >1.7 | PASS |
| 10 | rgba_strat | qpu21/qoi_c | decode | 12 | 1.5103 | [1.4603,1.5519] | >1.45 | PASS |
| 11 | rgba_strat | qpu21/qoi_plus19 | encode | 12 | 0.9899 | [0.9637,1.0586] | ≥0.97 | **FAIL_CI** |
| 12 | rgba_strat | qpu21/qoi_plus19 | decode | 12 | 1.0125 | [0.9769,1.0342] | ≥0.97 | PASS |
| 13 | rgba_full148 | qpu21/qoi_c | encode | 10 | 1.4458 | [1.4039,1.5293] | >1.7 | **FAIL_POINT** |
| 14 | rgba_full148 | qpu21/qoi_c | decode | 10 | 1.2634 | [1.2291,1.3152] | >1.45 | **FAIL_POINT** |
| 15 | rgba_full148 | qpu21/qoi_plus19 | encode | 10 | 1.0062 | [0.9767,1.0213] | ≥0.97 | PASS |
| 16 | rgba_full148 | qpu21/qoi_plus19 | decode | 10 | 1.0826 | [1.0334,1.1059] | ≥0.97 | PASS |
| 17 | i420_strat | ref21yuv/qoy_e2e | encode | 12 | 1.1283 | [1.0686,1.1608] | ≥1.05 | PASS |
| 18 | i420_strat | ref21yuv/qoy_e2e | decode | 12 | 1.4312 | [1.3457,1.4550] | ≥1.35 | **FAIL_CI** |
| 19 | i420_strat | ref21yuv/exp19yuv | encode | 12 | 1.0098 | [0.9730,1.0506] | ≥0.98 | **FAIL_CI** |
| 20 | i420_strat | ref21yuv/exp19yuv | decode | 12 | 1.0272 | [0.9759,1.0519] | ≥0.98 | **FAIL_CI** |
| 21 | i420_full320 | ref21yuv/qoy_e2e | encode | 10 | 1.0664 | [1.0457,1.0837] | ≥1.05 | **FAIL_CI** |
| 22 | i420_full320 | ref21yuv/qoy_e2e | decode | 10 | 1.3822 | [1.3688,1.4092] | ≥1.35 | PASS |
| 23 | i420_full320 | ref21yuv/exp19yuv | encode | 10 | 0.9947 | [0.9668,1.0291] | ≥0.98 | **FAIL_CI** |
| 24 | i420_full320 | ref21yuv/exp19yuv | decode | 10 | 0.9574 | [0.9464,0.9773] | ≥0.98 | **FAIL_POINT** |
| 25 | yuva_strat | ref21yuv/qoy_e2e | encode | 12 | 1.2587 | [1.2033,1.3218] | ≥1.1 | PASS |
| 26 | yuva_strat | ref21yuv/qoy_e2e | decode | 12 | 1.9562 | [1.9085,2.0354] | ≥1.75 | PASS |
| 27 | yuva_strat | ref21yuv/exp19yuv | encode | 12 | 0.9865 | [0.9621,1.0079] | ≥0.98 | **FAIL_CI** |
| 28 | yuva_strat | ref21yuv/exp19yuv | decode | 12 | 0.9644 | [0.9419,1.0293] | ≥0.98 | **FAIL_POINT** |
| 29 | yuva_full119 | ref21yuv/qoy_e2e | encode | 10 | 1.0690 | [1.0470,1.1065] | ≥1.1 | **FAIL_POINT** |
| 30 | yuva_full119 | ref21yuv/qoy_e2e | decode | 10 | 1.6782 | [1.6380,1.7787] | ≥1.75 | **FAIL_POINT** |
| 31 | yuva_full119 | ref21yuv/exp19yuv | encode | 10 | 1.0129 | [0.9812,1.0471] | ≥0.98 | PASS |
| 32 | yuva_full119 | ref21yuv/exp19yuv | decode | 10 | 1.0251 | [0.9701,1.0515] | ≥0.98 | **FAIL_CI** |
| 33 | 422_subset:i422/i420 | i422/i420 | encode | 7 | 1.0496 | [1.0113,1.1408] | ≥0.85 | PASS |
| 34 | 422_subset:i422/i420 | i422/i420 | decode | 7 | 1.0119 | [0.9639,1.0606] | ≥0.85 | PASS |
| 35 | 422_subset:yuva422p/yuva420p | yuva422p/yuva420p | encode | 7 | 0.9915 | [0.9489,1.0019] | ≥0.85 | PASS |
| 36 | 422_subset:yuva422p/yuva420p | yuva422p/yuva420p | decode | 7 | 0.9557 | [0.9482,0.9805] | ≥0.85 | PASS |

**各套件候选/基线 MB/s 中位数（raw 字节口径；CPU6 绑定）**：

| 套件 | 候选 编/解 | 上游 编/解 | 上轮基线 编/解 |
|---|---:|---:|---:|
| rgb_strat | 450.41 / 653.11 | QOI 391.46 / 551.69 | 410.42 / 639.60 |
| rgb_full59 | 385.15 / 533.38 | QOI 360.42 / 450.53 | 369.37 / 522.21 |
| rgba_strat | 1867.45 / 2358.29 | QOI 997.27 / 1574.34 | 1856.43 / 2352.48 |
| rgba_full148 | 1025.66 / 1293.61 | QOI 702.26 / 1016.20 | 1031.04 / 1189.41 |
| i420_strat | 447.43 / 742.04 | QOY3 393.40 / 520.57 | 440.47 / 739.25 |
| i420_full320 | 432.10 / 722.26 | QOY3 405.49 / 523.59 | 421.43 / 754.06 |
| yuva_strat | 956.61 / 1642.35 | QOY4 772.00 / 828.59 | 962.22 / 1653.50 |
| yuva_full119 | 746.25 / 1374.41 | QOY4 689.51 / 799.95 | 749.15 / 1350.22 |

- **422 与 444 补充**：422 四单元全 PASS（阈值 ≥0.85）；LZ4 记录（仅参考、无阈值）：i422/i420 编 1.0726、解 0.9337；yuva422p/yuva420p 编 0.8798、解 0.9350。444 参考：I444 qpu_i444 编 407.01 / 解 559.25 MB/s（同字节 QOI 参考 375.67 / 473.02）；YUVA444P qpu_yuva444p 编 585.44 / 解 861.91 MB/s（同字节 QOI 参考 567.49 / 742.93）；全部 hw_ok=1、CPU=6；夹具为最近邻上采样派生 4:4:4（I444 = `auto_cam00_f00` 3840×2160；YUVA444P = `r14n05` 2700×1800），job 顺序执行、非随机交错，仅参考无阈值。

### 4.4 14 个失败单元的根因分析（只读观察；不改实现/门槛）

1. **full 集 stretch 线照搬自 strat（4 FAIL_POINT + 2 FAIL_CI，涉及 rgba_full148 / yuva_full119 / i420_full320）**：预注册的 RGBA >1.70/>1.45 与 YUVA vs QOY4 ≥1.10/≥1.75 来自 strat 短筛口径；full 集内容分布不同（更多低压缩/高熵 RGBA、大截图/立绘），`qpu21` 与 `exp19` 字节/指令完全等价但相对 QOI 的 MB/s 优势收窄：rgba_full148 编 1.4458（1025.66 vs 702.26，instr/B 6.433 vs 11.451，cycles/B 3.929 vs 5.734）、解 1.2634（1293.61 vs 1016.20，instr/B 4.537 vs 7.171）；yuva_full119 vs QOY4 编 1.0690、解 1.6782（strat 为 1.2587/1.9562）；i420_full320 vs QOY3 编 1.0664 逼近 ≥1.05。据 post-round22 顾问分析，**上轮基线 `exp19` 自身也未通过这些 full stretch 线**（中位约 1.47/1.17、1.09/1.69，i420_full320 编约 1.04 < 1.05）。这是自设 stretch 线过紧，不是正确性/字节问题（verify 0 失败、与 exp19 字节等价）。
2. **扩展核相对 exp19 的真实 2–4% 解码代价（2 FAIL_POINT，并伴随多处相对 exp19 的 CI 失败）**：`i420_full320` 解 0.9574（CI 0.9464–0.9773；instr/B 11.399 vs 11.326 = +0.64%，cycles/B 5.500 vs 5.331 = +3.2%，MB/s 722.26 vs 754.06）；`yuva_strat` 解 0.9644（CI 0.9419–1.0293；instr/B 4.519 vs 4.486、cycles/B 2.447 vs 2.420）；编码 `i420_full320` 0.9947、`yuva_strat` 0.9865（instr/B +0.87%/+1.7% 以内）。根因是 420/422 共享采样 trait 的实现与收紧的保留位校验带来的指令 +0.6–0.9%，在 full 大集放大为约 3% 周期劣势；hw 计数稳定（极差 0），非计数漂移。这与第 21 轮短筛「YUVA 0.95–0.958」的担忧部分一致（静默位于约 0.96–1.03 区间），但 I420 full 的解码点估计确实 <0.98，如实 FAIL。
3. **WSL2 无锁频噪声跨紧 CI 线（6 FAIL_CI）**：点估计区间 0.986–1.027；如 `rgba_strat` vs exp19 编中位 0.9899，但 QPU 与 exp19 instr/B 完全相同（4.147）、cycles 更优（2.164 vs 2.189）、中位 MB/s 1867 vs 1856，仍因轮间 ±3–4% 波动得 CI 下界 0.964<0.97；`i420_strat` vs QOY3 解 1.4312（CI 下界 1.3457<1.35）、vs exp19 编/解 CI 下界 0.973/0.976<0.98；`i420_full320` vs QOY3 编 1.0664（CI 下界 1.0457<1.05）、vs exp19 编 0.9947（CI 下界 0.9668<0.98）；`yuva_strat` vs exp19 编 0.9865（CI 下界 0.9621<0.98）；`yuva_full119` vs exp19 解 1.0251（CI 下界 0.9701<0.98）。全部按预注册规则判 FAIL，不放宽阈值。

- **方向性核对**：36 个 gated 单元中相对真正上游（qoi_c / qoy_e2e）的 16 个点（8 方向 × strat/full）点估计全部 >1.0（1.066–1.956×），CI 下界全部 ≥1.046×（最低 i420_full320 编 1.0457）；**但 7 个单元点估计 ≤1.0 全部是相对 exp19 或 422/420 内部比较**：rgba_strat vs exp19 编 0.9899；i420_full320 vs exp19 编 0.9947、解 0.9574；yuva_strat vs exp19 编 0.9865、解 0.9644；422 内部 yuva422p/yuva420p 编 0.9915、解 0.9557（阈值 0.85 通过）。因此不能以「对上游 8 方向 >1.0」掩盖相对 exp19 的 0.6–4.3% 回退。

### 4.5 两处执行偏差（如实披露，不改总体判定）

1. **runner 静默尾迹等待修订**：首条计时尝试 `rgb_strat` attempt1（18:16:36–18:17:00，rc=0）运行结束时立即快照得 load1=0.53——原因是单线程计时进程本身在 23 s 满载运行期间计入系统 loadavg（由 0.29 升至 0.53），并非外部负载。为按冻结规则字面执行，runner 于 18:19:25 修改为每次运行结束后等待自身 loadavg 尾迹衰减（最多 24×5 s）直到满足同一静默判据再采 after 快照；**静默判据、阈值、统计、seed、轮数、套件成员均未改变**。`run_gate22.py` 冻结 SHA `652e5f29…20624` → 修订 SHA `5b031a00…cc94d`；记录见 `results/runner_amendment.json`；首个无效 attempt 的 raw/verify/sizes 完整保留在 `raw_samples/invalid/`，未进入判定。该修正也使每次运行后有 30–75 s 静默回落等待（总墙钟 26.5 min 的主要原因）。
2. **补跑轮数误用初始轮数（strat 补跑 7 轮而非 +5），主分析按预注册上限截断**：冻结 runner 的补跑复用套件初始 samples 配置，导致 3 个 strat 套件（rgba_strat、i420_strat、yuva_strat）补跑产生 7 轮（初始 7 + 补跑 7 = 14 > 预注册合并上限 12）；3 个 full 套件补跑 5 轮（5+5=10，符合）；422 未触发补跑。**主分析**按预注册规则 `+5 轮、合并上限 12` 确定性保留补跑文件第 0..4 轮（前 5 轮，非择优），与初始 7 轮合并 = 12；full 全部 5 个补跑轮（合计 10）。全部 14 轮未截断结果保存为敏感性分析 `*_final_uncapped14.*`；被截断的 2 轮样本仍在 `raw_samples/<suite>__rerun.csv`（未删除）。记录见 `results/rerun_deviation.json`、`gate_status.json.kept_rows`（total_rerun_rows → kept：rgba_strat 42→30、i420_strat 56→40、yuva_strat 56→40）。**敏感性**：未截断 14 轮 = PASS 23 / FAIL_POINT 6 / FAIL_CI 7；主分析 12 轮 = PASS 22 / FAIL_POINT 6 / FAIL_CI 8；唯一状态差异为 `i420_strat ref21yuv/qoy_e2e decode` 14 轮 PASS（1.4477，CI [1.3762,1.5000]）vs 12 轮 FAIL_CI（1.4312，CI [1.3457,1.4550]）；**两种口径总体判定均为 FAIL_POINT，结论不变**。

- **合规声明**：gate22 未修改任何实现/规范/数据、阈值、套件成员、seed 或统计方法；两处偏差均在结果文件中显式记录与量化；未发现事后挑选轮次或删除样本。失败项如实判 FAIL。

## 5. verify22：独立复核结论

- 复核者 agent `verify22`（`task-121`，不参与实现、规范、计时或打包）；写入范围仅 `research/qoi-next/round22-verify/` 与 ignored `bin/qoi-next-research/build-verify22/`；复核时间 2026-12-30 18:50–19:05（Asia/Shanghai）；未修改任何被审计文件/其他目录/`bin/data`/预注册或结果。
- **总判：技术证据总体 PASS；正式封板 gate22 FAIL_POINT 确认；E+ 只能在用户明示接受取舍后「带 FAIL 如实封板/封板」**。未发现正确性、字节、统计或规范造假/夸大；verdict 与全部关键数字可由原始样本复算。

| 复核块 | 独立结论 |
|---|---|
| QNC4 版本化 | **PASS**：头 SHA、计行、仅 4 行差异（2 注释 + 2 字面量）、420 的 506 项 payload 等价与 713,096,861 B、422 的 898 项回环 1,258,944,777 B、O2/ASan/QEMU（5,950/0、54/0、24/0）、规范 2 页 A4 与哈希闭环、crosscheck 504/108/10,500 全部独立复算一致 |
| wide22 | **PASS**：1,139 项 2,278 次回环 0 失败；2,016,990,320 vs 2,350,355,613 B（−14.183611%，1,111 胜/0 平/28 负）；派生 898 项 1,258,944,777 B；444 单调 449 项 `bad=0` 且与 round21 逐项一致；28 负项清单与逐布局/分组汇总全部复算一致；独立抽样重编 10 项 0 mismatch |
| gate22 审计 | **数值与过程如实，FAIL_POINT 确认**：36 单元 = 22/6/8/0；72 条 summary、48 条 pairs、752 条样本、CI、静默与冻结证据独立复算一致（48 条配对最大偏差 4.98e-7；全部 `hw_ok=1`、`cpu=6`、`mode=public`；instr/B 极差 2.73e-5；静默窗口前后 load1<0.30、CPU6<5%、foreign 全空）；两处执行偏差已披露 |
| release22 | **PASS（两处低严重性文档瑕疵）**：14 个文件 `sha256sum -c` 14/14 OK；9 个冻结复制件与源逐字节一致 9/9；两份 PDF 均 2 页 A4；gate22 FAIL_POINT、扩展核超预算、422 派生、strip64 延后、QNC3 作废均如实写明 |
| 用户 7 条约束 | **部分通过**：#1、#3（核心与规范）、#5、#7 PASS；#2 未闭合（相对 exp19 2–4% 回退与 CI 失败）；#4 方向性 PASS 但正式 gate FAIL；#6 仅块级 SIMD/SIMT 兼容证据成立，strip64 与 SIMT 端口延后 |
| E+ 封板建议 | **技术证据 PASS；封板 gate FAIL_POINT，不能宣称 gate 通过或 7 约束全过**；可在用户明示接受 14 个失败单元与取舍后带 FAIL 如实封板；否则需第 23 轮微调或用户重新确认验收线 |

**关键独立复算数字**：

- QNC4：`qoi_yuv.h` SHA `553f4bb6…50b3`；与 round21 提交 `2d710a3` 的头文件（SHA `7b226b67…8b426`）`diff -u` 仅 4 行；tools18 1,382 counted / 1,425 物理 / 916 分号 / 58,033 B；506 项 420 总 713,096,861 B（payload 713,094,837 B）、`stream[4:]` diffs=0；422 898 项 0 失败、1,258,944,777 B；独立严格编译运行 5,950/0（O2、ASan+UBSan、aarch64 QEMU 各）；独立 O2 全量 422 898 项 0 失败（113 s）、ASan 54/0、QEMU 24/0；独立重跑 crosscheck `ok=true`、`errors=[]`、504/108/10,500 与交付逐字段相等（仅 harness 路径差异）。
- wide22：1,139 = 449 QP 原生 + 557 QNC4 原生 + 133 NV12/NV12A 转换；候选 2,016,990,320 B vs 上游 2,350,355,613 B（−333,365,293 B，−14.183611%），1,111 胜/0 平/28 负；原生 1,006 项 1,837,124,984 vs 2,127,744,988 B（−13.659%）；独立从原始 TSV 复算逐项胜负/字节/哈希/分组/28 负项全部一致。
- gate22：36 单元 22/6/8/0；关键比值 RGBA full vs QOI 编 1.4458/解 1.2634；i420_full320 vs exp19 解 0.9574；yuva_strat vs exp19 解 0.9644；yuva_full119 vs QOY4 编 1.0690/解 1.6782；422 4/4 PASS；444 参考一致；预注册 18:16:00 早于首条计时 18:16:36；177 快照（41 quiet/136 非 quiet，foreign 恒空）；17 有效运行 + 1 无效 attempt；未截断 14 轮敏感性 23/6/7，唯一状态差异 i420_strat vs qoy decode，总体仍 FAIL_POINT。
- release22：`SHA256SUMS.txt` 14/14 OK；9 个冻结产物（core 5 + ext_yuv 4）与源逐字节一致 9/9；`core` 750/357/32,552、`ext_yuv` 1,382/916/58,033；两份 PDF 2 页 A4；`RELEASE_INFO.json` gate22 verdict=FAIL_POINT、counts、`upstream_8_directions.min_point_estimate=1.0664`、wide22 摘要与复算一致；打包时 `validation_22_doc.present_at_packaging=false` 已如实记录（本报告现已补齐）。
- **release22 两处低严重性文档瑕疵**：① README §5 与 REPORT §6 语句「8 套件中仅 rgb_strat、rgb_full59 与 422 子集通过」把独立 422 子集并入「8 套件」计数（实际 8 个 perf 套件通过 2 个，422 为另设 4 单元补充且全 PASS）；② 打包时本报告与 verify22 报告未落盘（本报告现已落盘、verify22 报告已落盘）。均不改变 gate FAIL 结论；本报告按要求不修改 release22 内文件，建议 lead 在提交前决定是否做纯文档措辞修正。
- **未重跑项**：verify22 未重跑全部 1,139 项完整 wide16 流水线（仅全量重算原始 TSV + 独立抽样重编 10 项，原始 TSV 由冻结 runner 生成）；未逐字节重算 6.97 GB raw；QEMU 仅功能验证。

## 6. release22 冻结发布包

- 执行者 agent `release22`（`task-120`）；写入范围仅 `research/qoi-next/release22/`；冻结时间 UTC `2026-12-30T10:53:28Z`（Asia/Shanghai 18:53:28）；性质为只读冻结发布包，不改实现；**本包不是 gate 通过声明**。
- **目录结构（E+）**：`core/`（主标准 QP v1：2 头 + `QP-spec.md`/`QP-spec.pdf` + `qp_decode.py` + README）、`ext_yuv/`（可选扩展 QNC4 v1：`qoi_yuv.h` + `QNC4-spec.md`/`QNC4-spec.pdf` + `qnc4_decode.py` + README）、顶层 `README.md`、`REPORT.md`、`RELEASE_INFO.json`、`SHA256SUMS.txt`；两套标准不是同一线格式（QP 12 B `QP` 容器 vs QNC4 14 B `QNC4` 容器），独立解码、互不兼容，无统一运行时分发 API。

| release22 内路径 | SHA-256 | 源一致 |
|---|---|---|
| `core/qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` | 是 |
| `core/qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` | 是 |
| `core/QP-spec.md` | `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5` | 是 |
| `core/QP-spec.pdf` | `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` | 是 |
| `core/qp_decode.py` | `da7fa196331e3e0dedb50400c56373f6fb7c59eb6f58a2e75ccb5e41545cf558` | 是 |
| `ext_yuv/qoi_yuv.h` | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` | 是 |
| `ext_yuv/QNC4-spec.md` | `25ef48005032ec6b09216ded90363d4a7e0aa8196987fc6b9d71a7dca5a735f5` | 是 |
| `ext_yuv/QNC4-spec.pdf` | `0eb18d0891b85d31b47962eb2c31bab8cbe2148f97ac1f60ab2bf79c026c2dfd` | 是 |
| `ext_yuv/qnc4_decode.py` | `00e66d10fb191ddf8ca1be451866d36fbae3f5630b5ee576c48070c859c8b209` | 是 |

- **完整性**：共 15 个文件（4 顶层 + core 6 + ext_yuv 5）；`SHA256SUMS.txt` 覆盖除自身外全部 14 个文件，`sha256sum -c` **14/14 OK**；9 个冻结产物与源目录逐字节一致 9/9；打包时仅复核复制后 SHA，不重跑编译/单测/计时。
- **预算与规范**：core `qoi_unified.h` 503 + `qoi_unified_core.h` 247 = **750 counted / 357 分号 / 32,552 B**（≤800/≤800/44 KiB，tools18 7/7 PASS）；ext_yuv **1,382 counted / 1,425 物理 / 916 分号 / 58,033 B**（超 800/800/44 KiB 三项，4/7 PASS、3/7 FAIL 如实保留，按独立扩展预算目标 ≤1,350 超 32、止损 ≤1,400）；两份 PDF 均严格 2 页 A4（QP 460,831 B、QNC4 561,628 B）。
- **README 边界声明**：不是 gate 通过声明；gate22 FAIL_POINT；E+ 双格式；扩展核超主预算；422 派生非原生无 QOY422 基线；`strip64` 未定义/延后；QNC3 旧草稿（spec16 与历史 qnc3-spec21）已被 QNC4 取代；4:4:4 无块内 SIMD、无上游 YUV 4:4:4 基线；wide22 数字与 28 负项（非正确性失败）；视图路径编码按像素除法（非热路径）；平面/视图解码无容量参数由调用方保证。
- **打包未包含**：`c99ref21_core/`/`c99ref21_yuv/` 的 tests/build/bench/插件/REPORT/results；`qp-spec21/`/`qnc4-spec22/` 的交叉/构建/校验脚本与结果；`gate22/`、`wide22/`、`round22-verify/`、本报告（只引用不复制）；旧 QNC3 草稿与被取代实现；上游 `third_party/qoi.h`/`qoy.h`；`bin/` 构建产物与派生语料。

## 7. 用户 7 条约束终判与需用户签收/知悉清单

### 7.1 用户 7 条约束终判（对照 `qoi-next-plan.md` 顶部约束）

| # | 约束 | 第 22 轮事实 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | QP/QNC4 均纯 C99 标量；x86-64 与 aarch64 严格 C99 零告警、ASan/UBSan、QEMU 全过（QNC4 5,950/0、422 898/0、54/0、24/0；QP 沿用 round21 28,351/0 且头未改）；性能与字节以上游 QOI/QOY3/QOY4 为基线；`release22/` 已集成冻结参考头+规范+独立 Python 解码器 | **PASS** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | QNC4 与 exp19 420 载荷逐字节等价（字节零进步亦零退步）；相对 QOI/QOY 字节大幅领先（wide22 −14.184%，1,111 胜/28 负）；**但相对上一轮 exp19，静默 gate 中 I420 full 解码 0.9574、YUVA strat 解码 0.9644、I420 full/YUVA strat 编码 0.9947/0.9865，7 个 gated 单元点估计 ≤1.0；相对 exp19 的 ≥0.98 线多点失败** | **FAIL / 未闭合，须诚实披露 2–4% 回退与 CI 失败** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；规范 ≤2 页 PDF | 主标准 2 头 750 counted / 357 分号 / 32,552 B，tools18 7/7 PASS；QP 规范 2 页 A4；扩展单头 1,382 >1,350 目标 32 行但 ≤1,400 止损，超 800/800/44 KiB 三项（4/7 PASS、3/7 FAIL）如实披露；QNC4 规范 2 页 A4 | **PASS（主核与规范）；扩展核超 800 预算，为需用户明示接受的可选扩展** |
| 4 | 核心目标：性能-压缩率在 C99 参考上均优于上游 | 对 QOI/QOY：静默 8 方向 / 16 比较点点估计全部 >1.0（最低 1.0664），CI 下界全部 ≥1.046；wide22 全量字节 −14.184%、1,111 胜/28 负；**但预注册自设 stretch 线多点未达**：RGBA full vs QOI 编 1.4458<1.70、解 1.2634<1.45；YUVA full vs QOY4 编 1.0690<1.10、解 1.6782<1.75；I420 full 解 vs exp19 0.9574<0.98；正式 gate FAIL_POINT | **方向性优于上游（PASS 方向）；正式验收 FAIL** |
| 5 | 方向与计划不符时以实际改进为准，文档为初始参考 | E+ 双标准方向、QNC4 版本化、wide22/422 派生数据口径、strip64 延后、扩展核超预算、gate22 失败项与两处执行偏差均如实记录；release22、gate22、wide22、verify22 报告与 README 交叉一致；QNC3 旧草稿明确作废 | **PASS** |
| 6 | 算法兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 扩展块核 AVX2/NEON 60,612 块逐字节等价（round21 证据，round22 仅魔数变化已验证）；`rowzero` 已内建于 420/422 默认语法；SIMT 架构兼容依据为既有 `simd17/CUDA_COMPAT.md`（warp-cooperative 前缀和映射与 PTX 冒烟）与 762 项 strip64 消融；但 `strip64` 未实现并明确延后，4:4:4 像素核无块内 SIMD，无独立 CUDA/多线程端口 | **部分 PASS；须用户接受 strip64 与 SIMT 端口延后** |
| 7 | 无 ARM 设备用 QEMU 验证 aarch64 编译运行，不作性能参考 | QNC4 头 x86-64/aarch64 严格 C99 编译 0 告警；aarch64 静态二进制 QEMU 单测 5,950/0；422 抽样 24/0；wide22 追加 aarch64 严格交叉编译对象 0 告警；QP 沿用 round21 QEMU 28,351/0；QEMU 仅功能验证，未用于性能 | **PASS** |

### 7.2 需用户明示签收/知悉清单

> **签收前提**：以下 1–4 项为「接受即封板」的实质取舍；5–11 项为必须知悉的边界与限制。若用户拒绝其中任一项（尤其 gate 必须 PASS 或约束 #2 必须闭合），则不按条件封板，转入第 23 轮。

1. **接受 gate22 FAIL_POINT**：36 单元 22 PASS / 6 FAIL_POINT / 8 FAIL_CI / 0 UNMEASURED；14 个失败单元如实保留；不宣称 gate 通过、不宣称 7 条约束全部通过；接受按 post-round22 方案 A 不降阈值重跑。
2. **接受扩展核超 800 行**：QNC4 单头 1,382 counted / 916 分号 / 58,033 B，超 ≤1,350 目标 32 行（≤1,400 止损），超 800/800/44 KiB 主标准三项门禁；仅主核 QP 750 行满足 ≤800；E+ 整体不得宣称 ≤800。若要求「所有组件 ≤800 行」，只能降级为纯 E（仅交付 QP 主标准，归档 QNC4）——需用户明示选择。
3. **接受相对 exp19 的 2–4% YUV 解码回退**：`i420_full320` 解 0.9574（cycles/B +3.2%、instr/B +0.64%）、`yuva_strat` 解 0.9644、`i420_full320` 编 0.9947、`yuva_strat` 编 0.9865；字节与 exp19 等价（无压缩率退步）；约束 #2「相对上一轮帕累托改进」未闭合。
4. **接受 full 集未达自设 stretch 线**：`rgba_full148` vs QOI 编 1.4458<1.70、解 1.2634<1.45（均 >1.0）；`yuva_full119` vs QOY4 编 1.0690<1.10、解 1.6782<1.75；`i420_full320` vs QOY3 编 1.0664 的 CI 下界 1.0457<1.05；同时确认对上游方向性胜出（16/16 点估计 >1.0，CI 下界 ≥1.046）。
5. **接受约束 #6 部分达成的边界**：`strip64` 延后（`QP model∈{0,1}`、`QNC4 hflags=0`，规范明确未定义，当前由外层独立帧/64 行条带切片并行）；4:4:4 像素核无块内 SIMD；无独立 CUDA/SIMT 端口；既有块核 SIMD 等价（AVX2/NEON 60,612 块）、rowzero 已内建、PTX 冒烟与 strip64 消融仅作架构兼容依据。
6. **知悉 422/444/NV12 数据口径**：422 的 898 项与 444 单调 449 项为 RGB 派生/上采样（非原生采集）；NV12/NV12A 133 项为转换语义（非原生码流）；均无 QOY 4:2:2 / 4:4:4 上游基线；422 计时仅 102 项子集；不得宣称对原生 422/444 或 QOY422/QOY444 的胜率。
7. **知悉 QNC3 作废**：`QNC3-spec16`（旧，tag15=ESCAPE3）与 `QNC3-spec21`（历史草稿）均被 QNC4 取代；旧 QNC3 流需首 4 字节重标为 QNC4 才可解（或使用历史草稿 Python）；QP 核心规范不变。
8. **知悉 28 个小图标负项与其他已知差距**：wide22 28 负项均为压缩率微差（1–3,293 B），0 正确性失败；wide22 相对 wide16 EX16 的 RGB 字节 +12.832%/+2.942% 是速度优先 QP 与压缩优先 EX16 原型的代际预期差异（QNC4 YUV 四布局均下降）；旧 QP 相对非合规 `ref16` RGB 字节仍 +14.69%（对 QOI −11.635%/−19.230%）；r10a50 +72 B 等不做过拟合。
9. **知悉测量局限与两处执行偏差**：WSL2 无 cpufreq 锁频（宿主负载不可见）；gate22 两处偏差（runner 静默尾迹等待修订 SHA 变更并保留首个无效 attempt；strat 补跑误用 7 轮后按预注册上限确定性截断 12 轮，未截断 14 轮敏感性 23/6/7，总体仍 FAIL_POINT）；阈值/成员/seed 未事后改；444 顺序 job 仅参考；422 仅子集。
10. **知悉验证范围**：仅 GCC x86-64/aarch64(QEMU) 小端；未测 Clang/MSVC/32 位/大端；QEMU 不作性能参考；规范 Python 解码器与 crosscheck 由规范作者自写（经 verify22 独立重跑一致，非第三方实现）；wide22 的 aarch64 仅交叉编译对象。
11. **知悉封板与 Goal 状态**：本报告按「有条件封板」表述；**Goal 待用户明示接受上述取舍后正式关闭**；release22 README/REPORT 对「8 套件」的措辞瑕疵（422 子集被并入计数）与 verify22 报告现已可链接，由 lead 在提交前决定是否纯文档修正。

## 8. 限制、风险与后续可选第 23 轮方案

### 8.1 限制与风险

1. **正式 gate FAIL**：14 个失败单元（6 FAIL_POINT + 8 FAIL_CI）未闭合；任何「gate 通过」「7 约束全通过」的表述均不允许。
2. **相对 exp19 的帕累托未闭合**：QNC4 相对 exp19 有约 0.6–4.3% 的 YUV 性能代价（解码点估计 0.9574/0.9644），字节等价；扩展到 4:2:2 与收紧保留位是真实开销，非计数误差或噪声。
3. **自设 stretch 线过紧**：full 集 stretch 线照搬 strat 短筛口径，连 exp19 自身也未过（据 post-round22 分析）；RGBA full vs QOI 需约 +17% 编、+15% 解才能达标，非微调可补；建议由用户决定接受「full 未达 stretch、对上游方向性胜出」或仅以对上游为验收，不要为追线破坏与 exp19 的字节等价。
4. **扩展核超预算**：1,382 > 800/800/44 KiB（仅 ≤1,400 止损保留）；若严格按主标准，只能纯 E；若第 23 轮微调，距 1,400 止损仅余 18 行，改动易触碰行数/规范/发布包连锁重验。
5. **422/444/NV12 口径**：派生/上采样/转换语义，无原生采集，无 QOY 422/444 基线；422 计时仅 102 项子集，444 为顺序 job 参考；不得外推。
6. **strip64/SIMT 延后**：无帧内条带、无独立 rowzero 标志、无多线程/CUDA 端口；约束 #6 依赖用户接受延后；块核 AVX2/NEON 仅块级等价。
7. **wide22 28 个小图标负项与代际差异**：均为压缩率微差、0 正确性失败；已逐项披露、未过拟合；wide22 相对 wide16 EX16 的 RGB 字节差异是原型代际差异，非缺陷。
8. **测量与平台**：WSL2 无锁频、宿主负载不可见；CI 对 ±3–4% 轮间波动敏感；仅 GCC x86-64/aarch64 QEMU 小端；未测 Clang/MSVC/32 位/大端；QEMU 不报性能。
9. **规范/复核证据边界**：独立 Python 解码器与 crosscheck 由规范作者自写（经独立重跑一致），非第三方全新实现；release22 打包未复制交叉脚本（保留源目录）；verify22 未重跑全部 1,139 项 wide 流水线与 6.97 GB raw。
10. **低严重性文档瑕疵**：release22 README/REPORT 将 422 子集并入「8 套件」措辞；打包时本报告/verify22 报告未落盘（现已落盘）；read-only 范围内不改 release22。

### 8.2 后续可选方案（post-round22 顾问建议）

| 方案 | 内容 | 成本/风险 | 结论 |
|---|---|---|---|
| **A（推荐，本报告采用）** | 诚实接受 gate22 FAIL_POINT，不改冻结实现、不降阈值重跑 gate23；补齐 verify/release/报告并「有条件封板」呈交用户签收；Goal 待用户明示接受后关闭 | 零代码扰动、零返工；守住预注册公信力 | **首选** |
| B（仅用户明确拒绝接受取舍时） | 限时 **≤2.5 h**：仅对 `qoi_yuv.h` 做 1–2 次零语法变动的 `QN_INLINE`/函数布局微调（≤1,400 行，不改线格式/算子/容器/枚举）；重验 tools18、严格 C99/ASan/QEMU、`verify_420` 506 项 `stream[4:] diffs=0`、`qnc4-spec22` 源头 SHA/2 页 PDF/10.5k fuzz、`wide22` QNC4 段；新预注册 gate23 仅测受影响 YUV 4 套件，修正补跑严格 +5 轮实现，并按与 exp19 同基准校准 full 阈值后重跑静默 | 1.5–3 h（时间盒 2.5 h）、风险大、距 1,400 仅余 18 行、连锁重验成本高；即便追平 exp19，仍过不了 rgba_full/yuva_full stretch 且 WSL2 下 0.98 CI 风险高 | 仅用户授权触发 |
| C（不推荐/否决） | 不改代码仅把阈值降至 >1.0 重跑 gate23 | 看结果后调门属典型事后放宽；gate22 已有完备静默 CI 证明 16/16 下界 ≥1.046，重跑不增加技术信息；削弱预注册严肃性 | 否决 |

- **若必须 gate PASS**：RGBA full148 vs QOI 的差距（1.4458 vs 1.70、1.2634 vs 1.45）不是微调可补（约 +17% 编、+15% 解）；pre-round 已说明 stretch 线来自 strat 短筛口径、full 未达。建议由用户决定接受「full 未达 stretch」或仅以 QOI 方向性胜利为验收，而不要为追线破坏与 exp19 的字节等价。I420/YUVA 的 0.6–4.3% 小回退可按 B 的零语法微调；若仍不足，需用户接受或调整「≥0.98× exp19」线。YUVA full vs QOY4 需约 3–4% 提升，需先确认 full 内容分布影响。
- **若进入第 23 轮的重跑要求**：必须修正补跑轮数实现（严格 +5 轮，不得复用初始 7 轮），保留本轮 runner 修订与补跑截断记录；不得修改本轮已冻结的阈值/成员/seed 后宣称通过；若调整验收线，需新预注册并明确说明是「用户重新确认验收线」而非「同一门槛事后放宽」；不得改动线格式/算子/容器/枚举；任何头文件变更触发计行、严格编译、单测、ASan/QEMU、420/422 字节等价、规范/Python/SHA/PDF/fuzz、wide22 QNC4 段与 release22 连锁重验。
- **Goal 关闭条件**：工程交付、独立复核与发布包已闭环；**待用户明示接受 §7.2 的取舍后**把总 Goal 标为正式完成（Conditionally Closed → Closed）；在此之前按「有条件封板」呈现，不擅自替用户豁免。

## 9. Git 状态

- 第 22 轮**尚未提交**；本报告写作时 HEAD 为 `c966913` `docs: record twenty-first-round commit reference`，分支 `feat-qoi-next`。
- 工作树当前改动（本轮相关）：`research/qoi-next/c99ref21_yuv/` 下 `REPORT.md`、`qoi_yuv.h`、`tests_c99ref21_yuv.c`、`verify_420.py`、`bench_yuv.c`、`build.sh`、`results/` 下 timing/verify/monotonic/sha 等更新、新增 `xdec_qnc3.c`/`xdec_qnc4.c` 与两份 strict_compile 日志；未跟踪 `research/qoi-next/round22/`、`qnc4-spec22/`、`wide22/`、`gate22/`、`round22-verify/`、`release22/`；本报告 `docs/qoi-next-validation-22.md`（新增）与 `research/qoi-next/README.md`（修改）为本任务写入。另有未跟踪 `research/bin/qoi-next-research/build-verify22/qnc4/qnc4_harness_build.log`（复核产物落在错误的相对路径下），**不应纳入提交**，建议 lead 清理或移入 ignored 目录。
- 按约定**未执行 `git add`/`commit`/`stage`**。
- 提交将包含：本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round22,c99ref21_yuv（更新）,qnc4-spec22,wide22,gate22,round22-verify,release22}`。
- **§Commit**：`b579e2c` `docs: add twenty-second-round E+ conditional seal, QNC4, quiet gate and full validation`（205 files changed, 98,033 insertions(+), 336 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/c99ref21_yuv` 更新、`research/qoi-next/{round22,qnc4-spec22,wide22,gate22,round22-verify,release22}`；另有补提交记录本 hash。复核产物误落路径 `research/bin/` 已清理。
