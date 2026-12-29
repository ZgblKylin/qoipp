# QOI Next 第十九轮验证：上报前最小速度补证、合并口径纠偏与用户 A/B/C/D 裁决

> **EXPERIMENTAL_OVER_BUDGET**：本轮两轨均为隔离副本，未集成、未排规范 PDF、未跑正式静默 gate；两轨未合并的计行合计已达 **1,849 counted / 1,208 分号**（qoi_plus 366、qoi_yuv core 1,357、qoi_yuv_api 126），远超 800 正常行预算，仅作用户裁决证据，不构成达标交付。
> **状态**：第 19 轮“上报前最小速度补证”达成 **PASS（保留既有限制）**；已停止代码迭代、不开启第 20 轮，等待用户在 A/B/C/D 中裁决。全部计时均为**非最终短筛**，无 95% CI。

本轮延续用户 2026-12-29 写入 [qoi-next-plan.md](../qoi-next-plan.md) 顶部的 7 条约束与迭代流程，执行第 18 轮后验收建议的“上报前最小高信息量速度补证”：仅修两轨副本的标量性能短板，不集成、不写规范、不跑正式静默 gate。本轮前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）讨论与交叉验收；后验收判定本轮 **PASS**，并纠偏了两处上报口径（合并压缩率、选项 A 的行数下界）。结论：**短筛口径下纯 C99 标量 8/8 方向（RGB/RGBA/I420/YUVA × 编/解）全部 >1.0× 上游；压缩四布局总量优于上游、逐项 749/762 严格胜，但对非合规 ref16 总字节 +4.69%；800 正常行仍是唯一硬阻断**。用户 7 条约束整体仍为 **FAIL**；未集成 `c99ref19`，未运行 `gate19` / `spec19` / `simd19` / `verify19` / `wide16`。

子报告：[exp19_rgb](../research/qoi-next/exp19_rgb/REPORT.md) · [exp19_yuv](../research/qoi-next/exp19_yuv/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round19/agy/pre_round19_response.md) / [post](../research/qoi-next/round19/agy/post_round19_response.md)

## 0. 结论摘要

- **第 19 轮目标与后验收（PASS）**：两轨均在零压行、零逗号串行、严苛 C99/ASan/UBSan 零失败、零语法漂移（exp18 交叉解码 256/256 与 506/506 全通）下，补齐第 18 轮最后两处标量短板：RGB 解码 **10.87 instr/B、1.181× QOI**（5×120 ms 1.201×）；I420 编码 **18.23 instr/B、1.118× QOY3**。后验收结论为达成“上报前最小速度补证”目标，保留既有限制；立即停止代码迭代。
- **Track 1（`exp19_rgb/qoi_plus.h`，目标达成）**：SHA-256 **`e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`**；counted **366** / physical 390 / 分号 **216** / bytes **15,282** / max 126 / >120 2 行 / 0 逗号串联 / 0 压行 / tools18 硬检 **PASS 7/7**（较 exp18 339 计行 **+27**）。主变体 `QOI_PLUS_DIFF_G=0` **零语法、零字节变化**：256 项与 exp18 逐字节 `diffs=0`，总 **504,117,674 B**；exp18 解码器交叉解码 **256/256 OK**。严格 C99 x86-64/aarch64 0 告警；AVG **84,578/0**、AVG-Edge **83,636/0**；ASan/UBSan 0 失败；真实 256 项 0 失败。短筛（CPU11、3×80 ms、public、seed 1607、hw_ok=1、loadavg 1.39–1.60）：RGB 编 **419.14 MB/s / 16.68 instr/B = 配对 1.106× QOI**，解 **643.61 / 10.87 = 1.181×**（分别达到 ≥1.05× 与 ≤11.2 目标）；RGBA 编 **1,692.75 / 4.15 = 1.721×**，解 **2,322.57 / 2.67 = 1.472×**；5×120 ms 复核 RGB 编/解 **1.076×/1.201×**、RGBA 编/解 **1.869×/1.484×**（对 exp18 配对 1.01–1.24×）。`DIFF_G` 消融 RGB −0.269%、RGBA −0.144%，使 `r10a50` 21,740→21,542 B（对 QOI 从 +72 翻正为 −126，RGBA 185/185），但指令数无收益，**不采纳**。
- **Track 2（`exp19_yuv/qoi_yuv.h`，目标达成）**：SHA-256 **`6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200`**；counted **1,357** / physical 1,393 / 分号 **906** / bytes **52,780**（较 exp18 **+255 counted**）；`qoi_yuv_api.h` 126 / 86 / 5,175 B；合计 **1,483 counted / 992 分号 / 57,955 B**；0 逗号串联 / 0 压行 / max 120；tools18 **3 项 FAIL**（counted、分号、bytes 超预算，如实标注）。实现：`qn_enc16` 专路/内联、`wl==wu>=5` 改 `c` 决胜、恢复 `wl>=5 && wu>=5 && |wl-wu|==1` 双评（否则 `bear_i420` +0.763% 突破 ≤+0.5% 门禁）、`HALF` 零损门控 9 项表、关闭 `w==3` ESC2。字节：I420 **686,749,942 vs exp18 684,798,095（+0.285%，达 ≤+0.5%）**；`bear_i420` **+0.076%** 仍胜 QOY3；**I420 350/350 胜**；YUVA **+0.195%**、**111/119**；全 YUV 506 项 vs ref16 **−0.5867%**。正确性：合成 **3,820/0**（O2+SAN）；真实 I420/YUVA **506 项回环 0 失败（713,096,861 B）**；exp18 解码器交叉解码 **506/506 OK**；严格 C99 x86-64/aarch64 0 告警；**QEMU aarch64 3,820/0**；762 项全回环 0 失败。短筛（CPU9、3×80 ms、public、seed 1607、hw_ok=1、loadavg≈1.4–1.96）：I420 编 **437.00 / 18.23 instr/B / 9.42 cyc/B = 1.118× QOY3**（达标），解 **717.39 / 10.78 = 1.476×**；YUVA 编 **923.00 / 8.31 = 1.247×**，解 **1,582.18 / 4.49 = 1.878×**。
- **合并口径（post-agy 纠偏后）**：短筛口径纯 C99 标量 **8/8 方向 >1.0× 上游**（最小 1.076×，RGB 编 5×120 ms）。压缩合并 762 项（14 manifests，含 `strat` 与 `full` 重叠项）对上游总省 **−14.73%**，**749/762 严格胜**（RGB 71/71 −10.80%；RGBA 184/185 −25.76%；I420 350/350 −15.98%；YUVA `full119` 111/119 −21.25%）；对不合规 `ref16` 总量 **+4.69%（+54,511,038 B）**（YUV −0.59%，RGB +14.69%）。**特别注明**：`exp19_yuv/REPORT.md` §4 末与 `bytes_summary_exp19yuv.json` 的“762 全量 −0.362% vs ref16”仅替换 YUV、RGB/RGBA 仍代用 `ref16`，是错误口径，不应引用；正确合并为 **+4.69%**（详见 §4.2）。
- **行数硬阻断**：两轨未合并合计 **366 + 1,483 = 1,849 counted / 1,208 分号 / 73,237 B**；`tools18` 与第 18 轮后验收已证明 800 正常行物理不可行（格式无关分号下界；当时仅 YUV+API 已 828 分号）。本轮 `qn_enc16` 又使 YUV +255 计行，**单头无损重构底线升至 ~1,550–1,650 counted（~1,050–1,100 分号）**，不再是第 18 轮预估的 ~1,333；若拆双头/双规范，约为 `qoi_plus.h` **280–320 行/1 页** + `qoi_yuv.h`（含 API）**1,250–1,350 行/2 页**。
- **停机与裁决**：post-agy 明确“立即停止代码迭代，不开启第 20 轮，立刻提交 A/B/C/D 裁决”。**推荐 A（双头/双规范，或单头 ≤1,700 正常行）**；选项与代价见 §6。用户 7 条约束现状：性能短筛 8/8 已优；压缩四布局总字节优上游但逐项 749/762 且 RGB 较 ref16 回退；正常格式化行数 FAIL；帕累托 FAIL（相对 ref16 总量 +4.69%）；仅四布局；SIMD/SIMT 证据有但 RGB 无块级 SIMD；QEMU 功能通过（Track 2 实跑，Track 1 仅交叉编译）。

## 1. 流程与 pre/post agy

- 用户 7 条约束见 [qoi-next-plan.md](../qoi-next-plan.md#L5-L11)；迭代流程与数据集/讨论要求见第 13–17 行。第 18 轮内容提交为 `ee984b4`，其后 `84dc53b` `docs: record eighteenth-round commit reference` 为本轮开始前 HEAD；起跑时工作树 `feat-qoi-next` 仅在 `research/qoi-next/` 下新增未跟踪的 `exp19_rgb/`、`exp19_yuv/`、`round19/`。
- 本轮 Timeline 为 `tree=tree-9b4cd17f81663ca1`，tasks=`finalize`；本报告对应共享任务板 **`task-108`**（已 claim，见 §9）。写入范围仅 `docs/qoi-next-validation-19.md` 与 `research/qoi-next/README.md`。各实现者只写 `research/qoi-next/exp19_rgb/`、`research/qoi-next/exp19_yuv/` 与 ignored `bin/qoi-next-research/build-exp19-{rgb,yuv}/`；`exp18_rgb/`、`exp18_yuv/`、`c99ref16/`、`perf14/`、`third_party/`、`tools18/` 保持只读；未执行 `git add`/`commit`/`stage`。
- **迭代前讨论**：2026-12-30 04:06–04:10（+08，约 3.3 min），`gemini-4-neon-xhigh`，conversation **`99a717d7-9b58-4377-b35e-b1acb18fa0ea`**；提示词与响应保存在 [pre_round19_prompt.md](../research/qoi-next/round19/agy/pre_round19_prompt.md)、[pre_round19_response.md](../research/qoi-next/round19/agy/pre_round19_response.md)，另有 `pre_round19_result.json`、`pre_round19_agy.log`、`pre_round19_stderr.log`。
- **迭代后交叉验收**：2026-12-30 04:28–04:30（+08，约 1.9 min），conversation **`5fbcde8a-7943-48a4-a6b5-d819e623c5c9`**；提示词与响应保存在 [post_round19_prompt.md](../research/qoi-next/round19/agy/post_round19_prompt.md)、[post_round19_response.md](../research/qoi-next/round19/agy/post_round19_response.md)，另有 `post_round19_result.json`、`post_round19_agy.log`、`post_round19_stderr.log`。
- **预讨论要点**：确认第 19 轮为新建隔离副本、≤3 小时时间盒、不集成/不写 PDF/不跑正式静默 gate 的最小速度补证。Track 1 保留 exp18、主变体零语法/零字节，只做 RUN 除法消除、解码指针化、`WIDE_LUMA`/`LUMA_A` 分支拆分、SWAR 差分打包与 10 min `DIFF_G` 消融；Track 2 建 `exp19_yuv` 副本，做 `qn_enc16` 编译期 `n==16` 专路与内联、收紧双评、零损 `HALF_FIXED` 门控与 `w==3` ESC2 轻剪；目标 I420 编码 ≤19.0 instr/B 且 ≥1.05× QOY3、字节相对 exp18 ≤+0.5%、I420 350/350，行数增加如实报告。预讨论明确**不必再并行尝试“行数极限验证”**：post_round18 已用格式无关分号下界反证，仅在用户选 B 后再定向裁剪。验收清单要求合规卫生、正确性与字节门禁、短筛达标；任一项在时间盒内未达线同样冻结上报，不开启第 20 轮。
- **后验收要点**：整体 **PASS**；Track 1 目标达成（RGB 解 1.181×/10.87 instr/B，256 项 diffs=0，`DIFF_G` 否决正确）；Track 2 目标达成（I420 编 18.23/1.118×，恢复 `|wl-wu|==1` 双评属守住字节门禁的合理偏离，I420 +0.285%、350/350，QEMU 3820/0）。后验收发现两处必须先纠偏再上报的口径：①“762 全量 −0.362% vs ref16”仅替换 YUV，正确合并为对上游 −14.73%、对 ref16 +4.69%；② `qn_enc16` +255 行使选项 A 的单头无损下界上移至 ~1,550–1,650 counted，拆双头约 280–320 + 1,250–1,350 行。后验收列出 6 项诚实边界（§5.2）并确认停机。
- **范围与缺口**：本轮实际完成 `exp19_rgb`（Track 1）与 `exp19_yuv`（Track 2）两条工作流；**未启动 `c99ref19` 集成**，未写规范 PDF、未排 `spec19`、未跑正式静默 `gate19`、未做 `simd19` 对拍、未建立 `round19-verify` 独立复核、未跑 `wide16` 1,006 项、未做 ≥10k 独立 Python 解码器差分 fuzz。全部性能数字为短筛选，不能作为最终验收。

### 1.1 预讨论验收清单与实测对照

| 验收项（pre-round19） | 结果（短筛） | 判定 |
|---|---|---|
| RGB 解码 ≥1.05× QOI 且 instr/B ≤11.2 | 1.181×（5×120：1.201×）、10.87 instr/B | **PASS** |
| RGB 编码不退化 | 1.106× QOI（5×120：1.076×）、16.68 vs 17.45 instr/B、对 exp18 1.000/1.024× | **PASS** |
| RGBA 解码不退化 | 1.472×（5×120：1.484×）、2.67 vs 2.93 instr/B | **PASS** |
| RGBA 编码不退化 | 1.721×（5×120：1.869×）、4.15 vs 4.30 instr/B、对 exp18 1.010/1.023× | **PASS（3×80 ms 低于 1.8× 预期，属短筛边缘）** |
| I420 编码 ≤19.0 instr/B 且 ≥1.05× QOY3 | 18.23 instr/B、1.118× | **PASS** |
| I420 相对 exp18 ≤+0.5%、350/350 胜 | +0.285%、350/350（`bear_i420` +0.076%） | **PASS** |
| YUVA 编/解与胜率维持、零语法漂移 | 编 1.247×、解 1.878×、111/119；exp18 交叉解码 506/506 | **PASS** |
| 正确性/卫生（严格 C99、Sanitizer、回环、QEMU） | 两轨 0 失败/0 告警；Track 2 QEMU 3820/0 | **PASS** |
| 行数预算（正常格式化 ≤800） | 单轨即超：qoi_plus 366、qoi_yuv core 1,357；两轨合计 1,849 | **FAIL（预期，标 EXPERIMENTAL_OVER_BUDGET）** |

## 2. Track 1（exp19_rgb）：QOI-Plus 标量解码快核

### 2.1 交付、SHA 与行数

- `research/qoi-next/exp19_rgb/qoi_plus.h` SHA-256 **`e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`**；插件 `qoi_plus_plugin.c`、测试 `tests/tests_qoi_plus.c`、`build.sh`、`bench.py`、`byte_compare.py`、`time5.py`、`count_lines.py` 均随目录交付；`qoi_plus_plugin.c` 与 tests 同 exp18（SHA 见子报告 §1）。
- 权威审计（`tools18/count_lines18.py`，本报告写作时复跑）：physical **390** / counted **366** / bytes **15,282** / semicolons **216**；line width max **126**，>120 共 **2** 行（L10 API 声明、L170 UP_RUN 扫描条件），>140 **0**；逗号串联 **0**、2+ 语句/分号行 **0**、3+ **0**；**静态硬检 PASS 7/7**。相比 exp18（339 counted）**+27 行**，来自 `WIDE_LUMA`/`LUMA_A` 分支拆分、`QOI_PLUS_DIFF_G` 隔离条件编译、SWAR 差分打包解码与 RUN 快加分支；未压行凑数。
- **主变体 `QOI_PLUS_DIFF_G=0` 保持 exp18 语法、编码顺序与 AVG 预测器不变**：编码/解码 RUN 末列更新由 `pos % w` / `pos / w` 改为行内快加 `x += n; if (x >= w) { if (x < 2u*w) x -= w; else x %= w; }`（`w ≤ 400M` 无 32 位溢出）；解码改用 `dp`/`dend`/`last_px`/`sp`/`send` 字节指针与 `qp_load(dp - stride)` 上行预测，`ch==3` 专化版编译期消除 alpha 分支；拆分 `WIDE_LUMA`/`LUMA_A`；`qp_pack_add` 改为无跨字节进位 SWAR 加，解码端按原始位打包差分后减偏置，再与 `qp_pred` 合并；UP_RUN 末尾仅 `if (dp < dend) prev = qp_load(dp - ch, ch)`，避免 RGB 末像素 `dp+4` 越界读。
- **容器/码流**：与 exp18 完全相同（`QP` + fmt 3/4 + reserved + LE32 w/h，共 12 B；无 trailer/CRC；严格恰好消费；64 槽 INDEX、AVG 预测、RUN/UP_RUN/DIFF/LUMA/WIDE_LUMA/INDEX/RGB 等码字与 `0xFD` 保留拒绝）。主变体与 exp18 码流**逐字节相同**，可直接替换。

### 2.2 正确性与字节等价

- **严格 C99**：x86-64 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警（主变体、`-DQOI_PLUS_DIFF_G=1`、Edge 变体、全部插件）；aarch64 `aarch64-linux-gnu-gcc`（GCC 16.2.0）同选项零告警（主变体与 `DIFF_G=1` TU，仅交叉编译，**未跑 QEMU**）。
- **O2 单测**（与 exp18 相同的完整合成/负向/spec 测试）：AVG **checks=84,578, failures=0**；AVG-Edge **checks=83,636, failures=0**。**ASan/UBSan**（`-fsanitize=address,undefined -fno-sanitize-recover=all`）下 AVG 与 Edge 均 0 失败。
- **真实集回环**：perf14 `perf_driver` 对 6 个 manifest 的 **256 项（71 RGB + 185 RGBA）**执行 public+prealloc 校验：**failures=0，cross_failures=0**；`qoi_plus` 流可被 exp18 解码器跨解码 **256/256 OK**。
- **逐字节等价**：`byte_compare.py` 对 256 项用独立 ctypes 插件编码后与 fresh 编译的 exp18 参考逐字节比较，**diffs=0**；RGB 总字节 457,278,833、RGBA 总字节 46,838,841，合计 **504,117,674 B** 两侧相同，逐项 SHA-256 相同（`results/byte_equal.json`、`results/logs/byte_compare.log`）。
- 未做：随机字节变异 fuzz、独立 Python 解码器、aarch64 QEMU、400M 像素极值真实分配。

### 2.3 DIFF_G 消融（仅消融，未混入主变体）

`DIFF_G=1` 将 1B DIFF 语义改为绿通道相关差分（`dg∈[-1,2]`，`dr-dg`、`db-dg∈[-2,1]`）；LUMA/WIDE_LUMA 不变。该变体改变格式，与主变体流不互操作，仅由独立构建的 `qoi_plus_diffg.so` 测量。

| 组 | items | exp18/主变体 bytes | DIFF_G bytes | 差值 | 相对 | 逐项 胜/平/负（对主变体） |
|---|---:|---:|---:|---:|---:|---|
| RGB | 71 | 457,278,833 | 456,047,943 | −1,230,890 | **−0.269%** | 53/1/17 |
| RGBA | 185 | 46,838,841 | 46,771,354 | −67,487 | **−0.144%** | 103/60/22 |
| 合计 | 256 | 504,117,674 | 502,819,297 | −1,298,377 | **−0.258%** | 156/61/39 |

- RGB 仅省 0.269%，**未达“多省 ≥1%”**；`r10a50` 由 21,740 B → 21,542 B（−198 B），相对 QOI 21,668 B 从 +72 B 翻正为 **−126 B**，RGBA 对 QOI 逐项变为 **185/185**（RGB 68/71，3 项变差）。
- 指令数（同台 3×80 ms，public）：DIFF_G vs 主变体 instr/B = RGB 编 16.68 vs 16.68、解 11.00 vs 10.87；RGBA 编 4.18 vs 4.15、解 2.70 vs 2.67——**无指令收益**。
- 结论：`DIFF_G` 需改格式/规范且仅换 −0.26% 总量，**不采纳**，主变体保持零字节变化；`r10a50` +72 B 留作已知折中。

### 2.4 性能短筛（非最终）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；`perf_event_open` 用户态 instructions/cycles；全部 **hw_ok=1、CPU 11**；主测窗口 loadavg **1.39/1.60/1.08**（`results/environment.json`）；无其他 `perf_driver` 并行。**非静默短筛，不构成最终验收证据。**

**标准短筛：3×80 ms（主表，CPU11，public，seed 1607）**

| manifest | label | op | MB/s | instr/B | cyc/B | 配对 vs QOI | 配对 vs exp18 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 379.13 | 18.31 | 9.90 | — | — |
| rgb_strat | qoi_c | decode | 541.55 | 12.77 | 7.45 | — | — |
| rgb_strat | qoi_plus18 | encode | 398.82 | 17.45 | 9.73 | 1.141 | — |
| rgb_strat | qoi_plus18 | decode | 500.72 | 11.80 | 7.86 | 0.925 | — |
| rgb_strat | **qoi_plus（exp19）** | encode | 419.14 | **16.68** | 9.21 | **1.106** | 1.000 |
| rgb_strat | **qoi_plus（exp19）** | decode | 643.61 | **10.87** | 6.23 | **1.181** | 1.278 |
| rgba_strat | qoi_c | encode | 1,046.63 | 9.48 | 4.08 | — | — |
| rgba_strat | qoi_c | decode | 1,560.43 | 5.29 | 2.54 | — | — |
| rgba_strat | qoi_plus18 | encode | 1,718.74 | 4.30 | 2.31 | 1.663 | — |
| rgba_strat | qoi_plus18 | decode | 1,984.85 | 2.93 | 2.03 | 1.274 | — |
| rgba_strat | **qoi_plus（exp19）** | encode | 1,692.75 | **4.15** | 2.35 | **1.721** | 1.010 |
| rgba_strat | **qoi_plus（exp19）** | decode | 2,322.57 | **2.67** | 1.77 | **1.472** | 1.175 |

**补充降噪短筛：5×120 ms（仍非最终，`results/time5.json|csv`）**

| manifest | op | MB/s | instr/B | 配对 vs QOI | 配对 vs exp18 |
|---|---|---:|---:|---:|---:|
| rgb_strat | encode | 428.28 | 16.68 | 1.076 | 1.024 |
| rgb_strat | decode | 651.80 | 10.87 | 1.201 | 1.237 |
| rgba_strat | encode | 1,883.35 | 4.15 | 1.869 | 1.023 |
| rgba_strat | decode | 2,363.03 | 2.67 | 1.484 | 1.212 |

- **目标核对**：RGB 解码 1.181×（5×120：1.201×）≥1.05×、10.87 ≤11.2，**达标**；RGB 编码不退化（16.68 vs 17.45，对 exp18 1.000/1.024×），**达标**；RGBA 解码不退化（2.67 vs 2.93、对 exp18 1.175/1.212×），**达标**；RGBA 编码指令数下降（4.30→4.15）、5×120 ms 配对 1.869×，但 3×80 ms 配对 **1.721×**（同轮 QOI 自身偏快 1,046.63 MB/s），属短筛噪声/阈值边缘，**不应当作最终 95% CI 结论**。四操作 instr/B 4/4 全降（vs exp18：RGB 编 −4.4%、解 −7.9%；RGBA 编 −3.5%、解 −8.9%）。

### 2.5 限制

- 行数 366 counted 超 200 软目标；与 Track 2 合入统一头即超 800 硬约束；标注 **EXPERIMENTAL_OVER_BUDGET**。
- RGB 压缩总量 −10.803% 未达 −14% 软目标；`r10a50` +72 B 使 RGBA 逐项 184/185；相对 `ref16` RGB +14.69%。
- 计时为非最终短筛；RGBA 编码阈值边缘；无 95% CI。
- 未做随机变异 fuzz、独立 Python 解码器、aarch64 QEMU、400M 像素极值真实分配；RGB 无块级 SIMD（仅 64 行 strip 并行）。

## 3. Track 2（exp19_yuv）：qn_enc16 编译期 n==16 专路

### 3.1 交付文件、SHA 与行数

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `qoi_yuv.h` | YUV 快核（新增 `qn_halfmask`、`qn_plan16`、`qn_emit16`、`qn_enc16` 与满组 6 块分派） | **`6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200`** |
| `qoi_yuv_api.h` | QNC3 容器 + 公共 API 包装（与 exp18 逐字节相同复制） | **`eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb`** |
| `tests_exp19_yuv.c` | 合成 + 负向 + 块级/A 子头/容器测试（3,820 checks） | `113f1fdffa9f22741efb215fd5e098a1957f33aacb0835acd39a50eda0962d5c` |
| `exp19_plugin.c` | perf14 插件（仅 I420/YUVA420P mask，label `exp19yuv`） | `9449f93cadca9f89a177bb8d5c9b84d6c8c40c326917efb944b5ae42b6b13b9d` |
| `real_check.c` | manifest 逐项回环（YUV，仅注释改名） | `13a2ab43c131e3210aff9546a8e36be8f18d06d088f38d0ba32e67b898095f86` |

**行数（`tools18/count_lines18.py`，本报告写作时复跑一致）**：

| 文件 | counted | physical | 分号 | bytes | >120 行 | >140 行 | 逗号串联 | 硬检 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| `qoi_yuv.h`（exp19 core） | **1,357** | 1,393 | 906 | 52,780 | 0 | 0 | 0 | **FAIL（3/7）** |
| `qoi_yuv_api.h` | 126 | 134 | 86 | 5,175 | 0 | 0 | 0 | PASS 7/7 |
| **Track 2 core+API** | **1,483** | **1,527** | **992** | **57,955** | 0 | 0 | 0 | **FAIL** |
| `qoi_yuv.h`（exp18 core，对照） | 1,102 | 1,134 | 742 | 43,870 | 0 | 0 | 0 | FAIL |

- 新增行数如实报告：core counted **+255**（1,102→1,357），physical +259，分号 +164，bytes +8,910；**0 压行、0 逗号串行、最长行 120**。新增主体为 `qn_halfmask`（5 计行）、`qn_plan16`（约 60）、`qn_emit16`（约 130）、`qn_enc16`（约 100）与 `qy_yuv_encode` 满组分派（约 +14）；原 `qn_plan`/`qn_emit`/`qn_enc_block` 保留给短尾/A 块未删。
- 超预算如实报告：core 1,357 counted / 906 分号 / 52,780 B 三项 800/800/44 KiB 门禁未过（第 18 轮已冻结的行数硬阻断）；本轮按要求只做性能补证，不为凑行数删功能或压行。其余 4 项排版审计全部 PASS。
- 语法：仍为小端主机 C99 标量实现，无 `__int128`/builtin/可写全局（仅 `static const` 只读表）；按任务书使用 GCC/Clang 的 `__attribute__((always_inline))` 于 `qn_plan16`/`qn_emit16`，x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 的 `-std=c99 -Wall -Wextra -Wpedantic -Werror` 下 0 告警。**选 A 后集成时须改为编译期宏守卫**（见 §6.3）。

### 3.2 本轮实现与一处偏离

1. **`qn_enc16` 编译期 `n==16` 专路**：在 `qy_yuv_encode` 的内部满宏组（`pw == 32 && rows == 2`，此时 6 个 YUV 块均 n==16）分派 `qn_enc16`，边缘尾块/短块继续走原 `qn_enc_block` 与 `qn_dec_tail` 对应编码路径；`qn_enc16` 删除每块 4 次 `lomask/himask`、动态 `chunks`/`nb` 与 `n==16?` 分支，`best=2w`、`chunks=2`、`SPARSE8=2+c`、`ESC2/4=4/8+count_ge2`、`HALF=1+w0+w1` 全部常量化；`qn_plan16`/`qn_emit16` 标 `always_inline` 并入 `qn_enc16`（消除 out-of-line `qn_plan` 调用与 `QnBlk` 栈结构传递）；`qn_emit16` 对 `tag<=8 && w==8` 跳过 `qn_pack8` 直写两 8B。`qn_enc16` 自身保留 `static inline`（非强制内联，6 个调用点由 GCC 决定；实测未触发 L1i 退化：I420 编 instr/B 23.79→18.23）。
2. **收紧双评（含一处按字节门禁的偏离，如实说明）**：`wl == wu >= 5` 取消二次 `qn_plan16`，改非零计数 `c` 决胜（`cu < cl` 选 UP），`c` 传入 `plan16` 不再重算；`wl == wu <= 2` 维持原 `c` 决胜；`wl == wu == 3..4` **未**改 `c` 决胜，保留原双评（因实测 18.23 instr/B 已 ≤19.0，无需触发条件项）。**偏离**：`wl >= 5 && wu >= 5 && |wl-wu| == 1` 的双评曾按预讨论删除并实测（17.58 instr/B、I420 strat +0.407%、**bear_i420 +0.763%**），但 `bear_i420` 突破“相对 exp18 ≤+0.5%”门禁；因仍有 ~1.4 instr/B 余量，**恢复该条件分支的双评**（只此一处），最终 18.23 instr/B、`bear_i420` +0.076%。其余收紧均按预讨论保留。
3. **零损 `HALF_FIXED` 门控 + 轻剪 `ESC2`**：新增 9 项 `qn_halfmask[9]`（w=0..2 为 0x7F…、w=3..8 为 0x7F/7E/7C/78/70/60 × `QN_ONE`），`plan16` 用 `!(m0 & hm) || !(m1 & hm)` 预判 `1+w0+w1 < 2w`，跳过约 80% 块的两次 `qn_width_or`；**实测 HALF 强制全算 vs 门控字节差 = 0**（i420_strat/bear_i420/new4_i420 全部 0 B）。关闭 `w == 3` 的 ESC2 检测（仅 `w == 4 && c > 6` 仍试 ESC2）。
- **字节差分解**（`ablate_enc16.py`）：最终差值完全由两项授权剪枝构成——关闭 `w==3` ESC2：+7,917 / +1 / +182 B；`wl==wu>=5` 改 `c` 决胜：+86,786 / +128 / +1,301 B（合计恰为 +94,703 / +129 / +1,483）。`|wl-wu|==1` 双评恢复后字节与 exp18 一致（删去时曾 +21,878 / +1,159 / +410 B）；HALF 门控 0 B；`qn_enc16` 专路 0 B。码流语法与 exp18_yuv 完全一致，无语法漂移。

### 3.3 正确性与零语法漂移

- **严格编译**：x86-64 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 tests/plugin 0 告警；aarch64 `aarch64-linux-gnu-gcc 16.2.0` 同选项 0 告警（tests 静态、plugin）。
- **合成**：`tests_exp19_yuv` **checks=3,820 failures=0**（O2）；ASan/UBSan **3,820/0**（leak 检测开启）。真实抽样 `real_san_yuv67` **67 项 0 失败（34,093,872 B）**、`real_san_rgb49` **49 项 0 失败（57,872,807 B，ref16 代跑，未改动）**。
- **真实 manifest（O2）**：8 个 YUV manifest **506 项全回环 0 失败**，流 **713,096,861 B**。
- **14 manifests / 762 项**：`verify_all.py` 全部 `own_public_ok=1`，**failures=[]、762/762 通过**；同时加载 exp18yuv 插件对 **exp19 全部 506 条 YUV 码流交叉解码**，**cross_decode_failures=[]**（100% 被 exp18_yuv 解码器解码）。
- **QEMU aarch64**：binfmt_misc 直接运行静态 aarch64 tests，**SUMMARY checks=3,820 failures=0**；仅功能验证，不作性能参考。

### 3.4 压缩率与门禁（perf14 public）

| manifest | items | exp19 B | exp18 B | Δ vs exp18 | ref16 B | QOY3/4 B | 胜/平/负 vs QOY |
|---|---:|---:|---:|---:|---:|---:|---|
| i420_full320 | 320 | 657,297,114 | 655,441,582 | +0.2831% | 661,237,201 | 782,840,259 | **320/0/0** |
| i420_strat | 25 | 28,747,082 | 28,652,379 | +0.3305% | 28,923,970 | 33,749,197 | **25/0/0** |
| new4_i420 | 4 | 536,744 | 535,261 | +0.2771% | 543,596 | 644,203 | **4/0/0** |
| bear_i420 | 1 | 169,002 | 168,873 | **+0.0764%** | 169,039 | 170,480 | **1/0/0**（余量 1,478 B） |
| **I420 合计** | **350** | **686,749,942** | **684,798,095** | **+0.2850%** | **690,873,806** | **817,404,139** | **350/350** |
| yuva_full119 | 119 | 21,705,875 | 21,660,011 | +0.2117% | 21,773,939 | 27,562,904 | **111/0/8**（同 exp18） |
| yuva_strat | 32 | 3,697,133 | 3,693,466 | +0.0993% | 3,703,203 | 5,573,189 | 28/0/4（同 exp18） |
| new4_yuva | 4 | 722,601 | 721,118 | +0.2056% | 732,874 | 887,706 | 4/0/0 |
| bear_yuva | 1 | 221,310 | 221,181 | +0.0583% | 221,385 | 228,958 | 1/0/0 |
| **YUVA 合计** | **156** | **26,346,919** | **26,295,776** | **+0.1945%** | **26,431,401** | **34,252,757** | — |

- **验收**：I420 总字节 **+0.2850% ≤ +0.5%** ✓；`bear_i420` **+0.0764% ≤ +0.5%** ✓（仍胜 QOY3 1,478 B）；**I420 350/350 严格胜 QOY3** ✓；I420 350 项相对 ref16 **−4,123,864 B（−0.5969%）**。YUVA 相对 exp18 **+0.1945%**，胜率保持 111/119、28/32、4/4、1/1（未引入新败项）。
- **全 YUV 506 项** 713,096,861 B，较 ref16 717,305,207 B **−4,208,346 B（−0.5867%）**（exp18 为 −0.8659%）。
- **口径警告**：`exp19_yuv/REPORT.md` §4 末与 `results/bytes_summary_exp19yuv.json` 的“762 全量 −0.3619% vs ref16 / 对上游 −18.8393%”在计算时仅替换 YUV，RGB/RGBA 仍使用 `ref16` 字节（1,162,703,497 = ref16 全量），**不是真实合并**。post-agy 已明确纠偏：真实合并见 §4.2，正确结果为对上游 **−14.73%**、对 ref16 **+4.69%**；本报告不引用 −0.3619%。

### 3.5 性能短筛（非最终）

环境：WSL x86-64，gcc 16.2.1，`-O2` 无 `-march=native`；**共享机 loadavg≈1.87→1.96（I420）/1.96（YUVA）**；全部样本 `hw_ok=1`、CPU9、public API、3×80 ms、20 ms warmup、seed 1607。**短筛不可作最终验收。**

| suite | label | op | MB/s | instr/B | cyc/B | 配对 MB/s 倍率 vs QOY | hw_ok |
|---|---|---|---:|---:|---:|---:|---|
| i420_strat | **exp19yuv** | enc | **437.00** | **18.23** | **9.42** | **1.118×**（QOY3 390.81） | 1 |
| i420_strat | **exp19yuv** | dec | **717.39** | **10.78** | **5.40** | **1.476×**（QOY3 486.00） | 1 |
| i420_strat | ref16 | enc / dec | 288.12 / 588.89 | 31.47 / 16.27 | 13.58 / 6.81 | 0.737× / 1.212× | 1 |
| i420_strat | qoy_e2e | enc / dec | 390.81 / 486.00 | 19.33 / 17.00 | 10.26 / 7.75 | 1× | 1 |
| yuva_strat | **exp19yuv** | enc | **923.00** | **8.31** | **4.37** | **1.247×**（QOY4 740.46） | 1 |
| yuva_strat | **exp19yuv** | dec | **1,582.18** | **4.49** | **2.58** | **1.878×**（QOY4 842.30） | 1 |
| yuva_strat | ref16 | enc / dec | 716.57 / 1,287.19 | 12.12 / 6.81 | 5.72 / 3.19 | 0.968× / 1.528× | 1 |
| yuva_strat | qoy_e2e | enc / dec | 740.46 / 842.30 | 12.25 / 9.50 | 5.51 / 4.94 | 1× | 1 |

- **对目标判定**：I420 编码 instr/B **18.23 ≤ 19.0**（较 exp18 的 23.79 降 5.56 instr/B、−23.4%）、配对 **1.118× ≥1.05×**，**达标**；I420 解码 10.78 instr/B、**1.476× ≥1.40×**，维持达标；YUVA 编码 8.31 instr/B、**1.247× ≥1.10×**，维持达标；YUVA 解码 4.49 instr/B、**1.878× ≥1.75×**，维持达标。
- 注：I420 解码比值在本次 loadavg 0.2–1.9 的多次短筛中于 1.34×–1.53× 波动（instr/B 10.78 稳定），静默窗口需复测。

### 3.6 限制

- 行数硬阻断仍在：core 1,357 counted / 906 分号 / 52,780 B（+API 1,483 / 992 / 57,955 B），远超 800/800/44 KiB 门禁；未压行、未删功能。
- 字节余量被本轮剪枝收窄：I420 相对 exp18 +0.285%（+1.95 MB），相对 ref16 的领先从 −0.8659% 降到 −0.5867%；YUVA 111/119 缺口未补（同 exp18 8 项）。
- 与 pre-round 的一处偏离（恢复 `|wl-wu|==1` 双评）；若严格删除需接受 `bear_i420` +0.763% 或另寻补偿。
- 计时非最终；小端主机；仅 I420/YUVA420P；行首 LEFT 前驱固定 0（rowzero，与 exp18 相同）；`always_inline` 为编译器属性，集成需宏守卫。

## 4. 合并口径、8/8 速度与压缩/行数边界

### 4.1 短筛口径：纯 C99 标量 8/8 方向 >1.0× 上游

| 布局 | 编码配对 vs 上游 | 解码配对 vs 上游 | 依据 |
|---|---:|---:|---|
| RGB24 | **1.106×**（5×120：1.076×） | **1.181×**（5×120：1.201×） | QOI C 基线，CPU11 3×80/5×120 ms |
| RGBA32 | **1.721×**（5×120：1.869×） | **1.472×**（5×120：1.484×） | QOI C 基线，CPU11 |
| I420 | **1.118×** | **1.476×** | QOY3 e2e，CPU9 |
| YUVA420P | **1.247×** | **1.878×** | QOY4 e2e，CPU9 |

- 8/8 方向均 >1.0×，最小为 **1.076×**（RGB 编码 5×120 ms）。**注意**：这是纯 C99 标量快核的短筛证据，非静默窗口、无 95% CI，不构成最终验收；I420 解码倍数受负载波动（1.34×–1.53×）。

### 4.2 压缩合并口径（post-agy 纠偏）

**四布局 full 套件对上游（含各自头/尾）**：

| 布局 | items | exp19 B | 上游 B | vs 上游 | 逐项严格胜 |
|---|---:|---:|---:|---:|---|
| RGB24 | 71 | 457,278,833 | 512,661,001（QOI） | **−10.80%** | **71/71** |
| RGBA32 | 185 | 46,838,841 | 63,091,624（QOI） | **−25.76%** | **184/185**（`r10a50` +72 B） |
| I420 | 350 | 686,749,942 | 817,404,139（QOY3） | **−15.98%** | **350/350** |
| YUVA `full119` | 119 | 21,705,875 | 27,562,904（QOY4） | **−21.25%** | **111/119**（8 项共 +1,574 B） |
| **762 项（14 manifests，含重叠）** | **762** | **1,217,214,535** | **1,427,409,521** | **−14.73%** | **749/762** |

- 762 项 = 14 个 manifest 的记录总数（含 `rgb_strat`/`rgba_strat`/`yuva_strat` 等与 full 重叠项；四布局 full 独立项合计 725 项、716 胜）；749/762 为逐记录严格胜数，独立败项去重后为 9 张。
- **对不合规基线 ref16**：合并总字节 1,217,214,535 vs ref16 1,162,703,497 = **+54,511,038 B（+4.69%）**。拆分：YUV 506 项 **−0.5867%**；RGB+RGBA 256 项 **+13.18%**，其中 RGB 71 项 **+14.69%**（457,278,833 vs 398,712,404）、RGBA 185 项 **+0.33%**。
- **纠偏声明**：`exp19_yuv/REPORT.md` 与 `bytes_summary_exp19yuv.json` 的“762 全量 −0.3619% vs ref16”是仅替换 YUV 的错误口径（RGB/RGBA 仍代用 ref16），**不应引用**；post-agy 与本节给出的 **+4.69%** 是正确合并。任何对外汇报都须使用“对上游 −14.73%、对 ref16 +4.69%”，并同时说明 RGB +14.69%。
- 压缩软目标：RGB −10.80% **未达 −14%**（受逐像素单遍 1 B/px 信息论地板制约）；RGBA −25.76% 达标；I420 350/350 与总 −15.98% 达标；YUVA full119 111/119（8 项缺口未补，按防过拟合止损不追小图）；762 合计对上游大幅胜出但逐项 749/762 非全胜。

### 4.3 逐项失败与压缩边界

- **9 张独立败项**：RGBA `r10a50` +72 B（120×120，`new_reaction_small`）；YUVA `full119` 8 项共 **+1,574 B** —— `r10a52` +475、`r10a37` +304、`r10a44` +254、`r10a42` +210、`r10a41` +203、`real_icon_family` +116、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5（其中 `r10a42`、`real_icon_family`、`syn_flat_semitransparent`、`syn_flat_transparent` 在 `yuva_strat` 重复计数）。源头是第 18 轮按预算删除的 `yconst` 短组、稀疏组头与 `am=0` 表，本轮**严禁**为小图加回约 85 行过拟合。
- **RGB 相对 ref16 回退**：+14.69%（+58.57 MB），源于 QOI-Plus 逐像素单遍格式；`DIFF_G` 仅 −0.26% 且改格式，不采纳；`r10a50` +72 B 留作已知折中。
- **YUVA 相对 ref16**：26,346,919 vs 26,431,401 = **−0.32%**（exp18 为 −0.51%）；YUVA 逐项 111/119。

### 4.4 行数硬阻断与 800 正常行

| 项目 | counted | physical | 分号 | bytes | tools18 硬检 |
|---|---:|---:|---:|---:|---|
| `exp19_rgb/qoi_plus.h` | 366 | 390 | 216 | 15,282 | **PASS 7/7** |
| `exp19_yuv/qoi_yuv.h` | 1,357 | 1,393 | 906 | 52,780 | **FAIL 3/7**（counted/分号/bytes） |
| `exp19_yuv/qoi_yuv_api.h` | 126 | 134 | 86 | 5,175 | PASS 7/7 |
| **Track 2 core+API** | **1,483** | **1,527** | **992** | **57,955** | **FAIL** |
| **两轨未合并合计** | **1,849** | **1,917** | **1,208** | **73,237** | **FAIL** |

- **已证明 800 正常行物理不可行**（第 18 轮 `tools18` + 逐函数审计）：仅 YUV+API 实际源码即 **828 分号 / 1,228 counted / 49,045 B**（尚未计 Track 1），分号与字节门禁直接击穿；无损重构底线当时约 1,333 counted / 903 分号；即使破坏性砍掉 `HALF_FIXED`、`ESC2/4`、`SPARSE2`、`am=3/1`、`kind=10`、`WIDE_LUMA` 仍约 992 counted 且压缩/性能崩盘；再合并快/慢解码仍约 872 counted。
- **第 19 轮下界上移**：`qn_enc16` 使 `qoi_yuv.h` 净增 **+255 counted / +164 分号 / +8,910 B**；单头无损重构底线升至 **~1,550–1,650 counted（~1,050–1,100 分号）**，不再是第 18 轮预估的 ~1,350–1,500。
- **拆双头/双规范**：约 `qoi_plus.h` **280–320 行/1 页** + `qoi_yuv.h`（含 API）**1,250–1,350 行/2 页**；需用户明示批准突破原 [qoi-next-plan.md](../qoi-next-plan.md#L31-L43) “RGB/RGBA ≤600 行、加入 YUV 后累计 ≤800 行、共用 ≤2 页 PDF”的约束。若用户硬卡 ≤1,500 正常行，还需额外对 `qn_plan`/`qn_emit` 做宏去重并复测不掉速（post-agy）。
- **结论边界**：上述下界来自实测源码审计与 tools18/后验收的预算表，是对当前实现与已评估重构的工程判断，不是对所有可能重构的穷举证明；但当前文件的 counted 1,849 / 分号 1,208 / 73,237 B 以及单文件超门禁是**格式无关硬事实**。

## 5. 用户 7 条约束审计与诚实边界 6 项

### 5.1 约束审计

| # | 约束 | 第 19 轮现状 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | 两轨原型均纯 C99，x86-64/aarch64 严格零告警、无禁用物；Track 2 使用 GCC/Clang `__attribute__((always_inline))`（选 A 后集成须改编译期宏守卫）；压缩对比直接以上游 QOI/QOY3/QOY4 为基准；但**未集成 `c99ref19`、无冻结参考头** | **PASS（原型层面；集成未完成）** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | 短筛 8/8 速度优于上游；相对第 18 轮四方向 instr/B 全降、RGB 字节持平；但 YUV 字节较第 18 轮 +0.285%，且对非合规 ref16 合并总字节 **+4.69%**（RGB +14.69%），非帕累托 | **FAIL** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | 两轨未合并合计 **1,849 counted / 1,208 分号 / 73,237 B**；仅 YUV core 即 1,357/906/52,780 B；未排规范 PDF | **FAIL** |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 短筛 8/8 全部 >1.0×；压缩四布局总字节优于上游、749/762 逐项严格胜；但 RGB −10.80% 未达 −14% 软目标、9 张独立小图略逊、两轨未集成、无正式静默 gate | **FAIL（性能短筛已优；整体未结项）** |
| 5 | 计划与方向不符时以实际改进方向为准；文档为初始参考 | pre/post agy 已记录方案与失败处置；但计划中的八布局（I422/YUVA422P/I444/YUVA444P）与 NV12/NV12A 未实现，本轮仍仅四布局 | 方向记录 **PASS**；范围 **FAIL** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | YUV 保留 16 样本块核语义且有 `simd17` 既有证据，但本轮未跑 `simd19` 对拍；RGB 无块级 SIMD，仅靠 64 行 strip 并行；CUDA/SIMT 本轮未复跑 | **部分 / 未完成** |
| 7 | 无 ARM 设备可用 QEMU 验证 aarch64 编译运行，不作性能参考 | Track 2 aarch64 合成 3,820 checks 经 QEMU **0 失败**；Track 1 仅 aarch64 严格交叉编译、**未运行 QEMU**；均未用于性能结论 | **PASS（Track 2；Track 1 未跑）** |

- **布局缺口**：仅覆盖 RGB24/RGBA32/I420/YUVA420P；八布局与 NV12/NV12A 原生支持未实现；`wide16` 1,006 项未运行。
- **闸门缺口**：未集成 `c99ref19`，未跑正式静默 `gate19`、未排 `spec19` 2 页 PDF、未做 `simd19` 块核对拍、未建立 `round19-verify` 独立复核、未做 ≥10k 独立 Python 解码差分 fuzz。
- **总结**：本轮速度补证与两轨正确性/压缩证据可以保留，但按用户 7 条约束衡量整体仍为 **FAIL**；“只差 800 行”仅适用于性能短筛与四布局总压缩已证的前提下，且必须同时披露 §5.2 的 6 项边界；未经用户裁决前不得宣称达标。

### 5.2 诚实边界 6 项（post-agy 必列）

1. **非静默短筛**：3×80 ms/5×120 ms 均在共享负载（loadavg 1.39–1.96）下测得，无 95% CI，不构成最终验收；RGBA 编码 3×80 ms **1.721×** 低于 1.8× 预期，5×120 ms 回升至 **1.869×** 且 instr/B 实降（4.30→4.15），属短筛噪声，须在静默 gate 复核。
2. **逐项胜率缺口**：**749/762** 严格胜，对应 **9 张独立败项**：RGBA `r10a50` +72 B；YUVA `full119` 8 项共 **+1,574 B**（其中 4 项在 `strat` 重复计数）；已止损不做小图过拟合。
3. **RGB 压缩软目标未达**：−10.80% 未达 −14%（受单遍 1 B/px 地板制约），且 RGB **无块级 SIMD**。
4. **两轨未集成**：当前仍为隔离副本，尚未合入统一容器/API；`exp19_rgb` 未跑 aarch64 QEMU（仅严格交叉编译）。
5. **YUV 小端主机**：YUV 快核与 exp18 相同，限定小端主机；仅 I420/YUVA420P。
6. **行数硬阻断**：标 `EXPERIMENTAL_OVER_BUDGET`；单 YUV core（1,357 counted / 906 分号 / 52.8 KB）即破 800 正常行红线，两轨未合并合计 1,849 counted / 1,208 分号。

## 6. 后验收结论、选项 A/B/C/D 与封板顺序

post-agy 的分项结论：第 19 轮整体 **PASS（保留既有限制）**；两轨均达成预讨论目标；**确认立即停止代码迭代，不开启第 20 轮，立刻提交 A/B/C/D 裁决**。汇报措辞不得笼统称“仅行数阻止完美交付”，而应表述为：**“在纯 C99 标量 8/8 速度全胜上游且四布局大幅压缩胜上游的前提下，800 正常行是唯一硬阻断；同时明示 3 项既有折中：① 本轮仍属非静默短筛，最终 95% CI gate 留待裁决后封板；② RGB −10.80% 未达 −14% 软目标且较 `ref16` +14.69%、无块级 SIMD；③ 逐项胜率 RGBA 184/185、YUVA 111/119，且两轨尚未合入统一容器。”**

### 6.1 后验收分项判断

- **Track 1：达标**。RGB 解码 10.87 instr/B（≤11.2）、1.181× QOI（5×120 ms 1.201×）；RGB 编码不退化；RGBA 编/解不退化；256 项与 exp18 逐字节 `diffs=0`；`DIFF_G` 仅 −0.258%、无指令收益且 RGB 退至 68/71，否决正确。
- **Track 2：达标**。I420 编码 18.23 instr/B（≤19.0）、1.118× QOY3；aarch64 QEMU 3,820/0；为守住 `bear_i420 ≤+0.5%` 门禁恢复 `|wl-wu|==1` 双评属合理偏离，保住 I420 +0.285% 与 350/350 胜率。
- **两处纠偏**：① 真实合并口径为对上游 −14.73%、对 ref16 **+4.69%**（+54.51 MB），其中 YUV −0.59%、RGB +14.69%；不得引用 −0.362%。② `qn_enc16` 使选项 A 单头下界上移至 ~1,550–1,650 counted；拆双头约 280–320 + 1,250–1,350 行。

### 6.2 用户取舍选项（四选一）

| 选项 | 内容 | 收益 | 代价 / 风险 |
|---|---|---|---|
| **A（推荐）** | 放宽为**双头/双规范**（`qoi_plus.h` ≤320 行/1 页 + `qoi_yuv.h` ≤1,350 行/2 页，含 API）或**单头 ≤1,700 正常行** | 唯一同时守住“纯 C99 标量 8/8 速度全胜上游 + 四布局大幅压缩胜上游 + YUV 满血 SIMD + 零压行可读性”的路径；第 19 轮已消除性能悬念，双头拆分天然匹配两套架构，按单轮流水线即可确定性封板 | **突破原 800 行/2 页规范上限**；放弃单核统一四布局与 **RGB 块级 SIMD**（RGB 仅行带并行）；相对非合规 `ref16` RGB **+14.69%**（762 总量 **+4.69%**）；**9 张独立小图败项**；静默 gate CI 擦边或需**一次局部微调** |
| B | 死守单头 ≤800 正常行 + 全 SIMD/SIMT | 保持行数约束与块级 SIMD 方向 | 砍 RGB 仅交付精简 YUV 标准（需再剪并接受压缩微让）；或保留 RGB 但放弃纯 C99 标量 RGB 速度胜上游（约 0.5–0.8× QOI，交由 AVX2/NEON 补齐） |
| C | 死守 ≤800 行 + 四布局高压缩 | 守住行数与压缩率 | 回退 `c99ref15`（QNC2），明示放弃标量速度优于上游（0.3–0.5×） |
| D | 研究收官 | 保留两项独立技术成果 | 冻结 `exp19_rgb` 与 `exp19_yuv` 作为独立技术成果，不强行合入单一标准 |

### 6.3 若选 A：封板流水线（6 步）

1. **无损重构与集成**：删 `DIFF_G`/Edge/未用 `qn_tagtab`；将 [qoi_yuv.h](../research/qoi-next/exp19_yuv/qoi_yuv.h) 的 `__attribute__((always_inline))` 改为编译期宏守卫；补齐 RGB 侧 aarch64 QEMU；按新预算通过 `count_lines18.py`（单头 ≤1,700 正常行；或双头/双规范 ≤320 + ≤1,350 行）。
2. **762 项逐字节对拍（单轨）+ `wide16` 1,006 项 + ASan/UBSan/QEMU**。
3. **独占静默 `gate`（95% CI，重点核验 RGBA 编码与 I420 编解码下界）并冻结 SHA**。
4. **`simd`（YUV 块核）与冻结标量逐字节对拍**。
5. **规范 PDF + 独立 Python 解码器 ≥10k 差分 fuzz**。
6. **独立 `verify` 封板结项**。

- 若用户硬卡 ≤1,500 行，还需额外对 `qn_plan`/`qn_emit` 做宏去重并复测不掉速；若选双头，规范与预算须按两套文档分别授权。
- **裁决后收敛判据**：一旦用户选定选项与硬阈值，仅在“严苛 C99/Sanitizer/QEMU 0 失败 + tools18 0 压行/0 逗号且符合新预算 + 762 与 `wide16` 达标 + 静默 gate 95% CI 达标 + 规范 PDF 与 ≥10k 独立 Python 差分 fuzz 0 差异 + 独立 verify 结项”后立即冻结，不再开启新一轮微调。

### 6.4 必须提醒用户的代价（来自 post-agy）

1. 突破原 800 行/2 页规范上限；
2. 放弃单核统一四布局与 RGB 块级 SIMD（RGB 仅支持行带并行）；
3. 接受相对非合规 `ref16` 的 RGB **+14.69%**（762 总量 **+4.69%**）、RGB 软目标未达与 9 张独立小图败项；
4. YUV 仍限定小端主机；静默 gate 若出现 CI 擦边，需允许一次局部微调。

## 7. 限制与风险

1. **计时全部非最终**：Track 1 为 CPU11、3×80 ms（补充 5×120 ms）；Track 2 为 CPU9、3×80 ms；均无锁频、静默窗口与 95% CI，共享机 loadavg 1.39–1.96，不能作为 `gate19` 结论。
2. **未集成、无独立复核与规范**：没有 `c99ref19` 参考头、`round19-verify`、`simd19` 块核对拍、`spec19` PDF、`wide16` 1,006 项；用户 7 条约束仍 FAIL，任何原型正确性通过都不构成达标声明。
3. **压缩边界**：逐项 749/762（9 张独立败项）；YUVA `full119` 111/119、8 项共 +1,574 B；RGB −10.80% 未达 −14%，较 ref16 +14.69%；合并 762 项较 ref16 +4.69%；YUVA 缺口按防过拟合止损，不加回被删语法。
4. **Track 2 的字节/速度取舍**：为守住 `bear_i420 ≤+0.5%` 恢复 `|wl-wu|==1` 双评；I420 总字节较 exp18 +0.285%、YUV 相对 ref16 由 −0.8659% 收窄至 −0.5867%；若严格删该双评需接受 `bear_i420` +0.763% 或另寻补偿。
5. **子报告口径错误**：`exp19_yuv` 的“762 全量 −0.362% vs ref16”不应引用；本报告 §4.2 与 post-agy 已纠偏为 +4.69%；对外统一以本报告合并口径为准。
6. **DIFF_G 未采纳**：仅 −0.258% 总字节且改格式；`r10a50` +72 B 保留；如未来要修需独立走规范/兼容/测试（DIFF_G 流与主变体不互操作）。
7. **行数结论是工程判断**：§4.4 的下界来自当前源码审计与 tools18 测量，不是对所有可能重构的数学证明；但 1,849 counted / 1,208 分号 / 73,237 B 与单文件超门禁是格式无关事实。据第 18 轮记录 WSL/Windows 无 `clang-format`，tools18 采用静态检查回退；括号分组逗号运算符与宏展开后逗号链不检测，不是完整 C 解析器。
8. **平台与测试边界**：仅 GCC x86-64/aarch64 小端验证，未测 Clang/MSVC/32 位/大端；四布局之外不支持；Track 1 未跑 aarch64 QEMU；未做随机变异 fuzz、独立 Python 解码器、400M 像素极值真实分配；QEMU 结果仅证明功能，不作性能结论。
9. **报告数据来源**：本报告写作时独立复跑了三份源码 SHA-256、`count_lines18.py`，并从 `bytes_summary*.json` 复算合并字节/百分比与 YUVA 8 项差值；其余正确性/性能数字引自两子报告与 post-agy，未在本报告重新执行完整测试与计时。

## 8. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-19.md](qoi-next-validation-19.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 的第 19 轮索引/摘要更新。
- [round19/agy/](../research/qoi-next/round19/agy/)：`pre_round19_prompt.md`、`pre_round19_response.md`、`pre_round19_result.json`、`pre_round19_agy.log`、`pre_round19_stderr.log`；`post_round19_prompt.md`、`post_round19_response.md`、`post_round19_result.json`、`post_round19_agy.log`、`post_round19_stderr.log`。
- [exp19_rgb/REPORT.md](../research/qoi-next/exp19_rgb/REPORT.md)、`qoi_plus.h`（SHA-256 **`e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`**）、`qoi_plus_plugin.c`、`tests/tests_qoi_plus.c`、`build.sh`、`bench.py`、`byte_compare.py`、`time5.py`、`count_lines.py`、`results/`（`bytes_summary.json|csv`、`bytes_per_item.csv`、`byte_equal.json`、`timing.json|csv`、`time5.json|csv`、`ablation.json|csv`、`environment.json`、`verify_runs.json`、`time_runs.json`、`logs/`）。
- [exp19_yuv/REPORT.md](../research/qoi-next/exp19_yuv/REPORT.md)、`qoi_yuv.h`（SHA-256 **`6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200`**）、`qoi_yuv_api.h`（SHA-256 **`eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb`**）、`tests_exp19_yuv.c`、`exp19_plugin.c`、`real_check.c`、`bench.py`、`verify_all.py`、`ablate_enc16.py`、`build.sh`、`check.sh`、`finalize.sh`、`results/`（`line_count_core.txt`、`line_count_api.txt`、`tests_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`、`real_o2_yuv.txt`、`real_san_yuv67.txt`、`real_san_rgb49.txt`、`verify_final.txt`、`verify_all_items.csv`、`bytes_summary_exp19yuv.json`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_i420_stdout.txt`、`timing_yuva_stdout.txt`、`check_final.txt`、`sha256_inputs.txt`）。
- 大型构建物、原始流与计时样本位于 ignored `bin/qoi-next-research/build-exp19-{rgb,yuv}/`，不纳入版本控制。

**关键证据（本报告写作时复跑）**

- SHA-256：`qoi_plus.h` = `e6dc7c27…9048c`；`qoi_yuv.h` = `6565ca36…1b6200`；`qoi_yuv_api.h` = `eee6fac3…127cfb`，与子报告一致。
- `count_lines18.py`：`qoi_plus.h` **366/216/15,282 B，PASS 7/7**；`qoi_yuv.h` **1,357/906/52,780 B，FAIL 3/7**；`qoi_yuv_api.h` **126/86/5,175 B，PASS 7/7**。
- 合并复算：1,217,214,535 B vs 上游 1,427,409,521 B = **−14.7256%**；vs ref16 1,162,703,497 B = **+4.6883%（+54,511,038 B）**；YUVA `full119` 8 项失败差值合计 **1,574 B**。
- Track 1：`results/logs/tests_o2.log`（84,578/0）、`tests_edge_o2.log`（83,636/0）、`tests_san.log`、`results/verify_runs.json`（256 项 0 失败 + 跨解码）、`results/byte_equal.json`（`diffs=0`、504,117,674 B）、`results/bytes_summary.json`（RGB −10.803%、RGBA −25.761%）、`results/timing.json|csv`、`results/time5.json|csv`、`results/ablation.json|csv`。
- Track 2：`results/tests_o2.txt` / `tests_san.txt`（3,820/0）、`tests_aarch64_qemu.txt`（3,820/0）、`real_o2_yuv.txt`（506 项 0 失败、713,096,861 B）、`verify_final.txt`（762/762、cross_decode_failures=[]）、`bytes_summary_exp19yuv.json`、`timing_*.json`、`timing_*_stdout.txt`、`check_final.txt`。

**复现（WSL，工作树根目录）**

```sh
# Track 1
bash research/qoi-next/exp19_rgb/build.sh
python3 -B research/qoi-next/exp19_rgb/byte_compare.py
python3 -B research/qoi-next/exp19_rgb/bench.py verify
python3 -B research/qoi-next/exp19_rgb/bench.py time
python3 -B research/qoi-next/exp19_rgb/time5.py
python3 -B research/qoi-next/exp19_rgb/count_lines.py research/qoi-next/exp19_rgb/qoi_plus.h
# Track 2
bash research/qoi-next/exp19_yuv/build.sh
bash research/qoi-next/exp19_yuv/check.sh
python3 -B research/qoi-next/exp19_yuv/verify_all.py
python3 -B research/qoi-next/exp19_yuv/bench.py i420_strat 3 80 20
python3 -B research/qoi-next/exp19_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/exp19_yuv/ablate_enc16.py
# 行数硬检
python3 -B research/qoi-next/tools18/count_lines18.py research/qoi-next/exp19_rgb/qoi_plus.h \
  research/qoi-next/exp19_yuv/qoi_yuv.h research/qoi-next/exp19_yuv/qoi_yuv_api.h
```

## 9. Git 状态

- 第 19 轮**尚未提交**；本报告写作时 HEAD 为 `84dc53b` `docs: record eighteenth-round commit reference`（第 18 轮内容提交为 `ee984b4`）。工作树 `feat-qoi-next` 当前为：`docs/qoi-next-validation-19.md` 与 `research/qoi-next/{round19,exp19_rgb,exp19_yuv}` 未跟踪，`research/qoi-next/README.md` 已修改未暂存；按约定未执行 `git add`/`commit`/`stage`。
- 按本轮约定，提交将包含本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round19,exp19_rgb,exp19_yuv}`。
- **§Commit：`fda9cc8`** `docs: add nineteenth-round 8/8 scalar speed proof and constraint boundary`（76 files changed, 12,203 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round19,exp19_rgb,exp19_yuv}`。另有补提交记录本 hash。
- 未改写历史、未修改或删除 `bin/data/`、`third_party/`、`c99ref15/`、`c99ref16/`、`exp18_rgb/`、`exp18_yuv/`、`tools18/`；本轮新增仅上述三个调研目录、本报告与 README 更新。
