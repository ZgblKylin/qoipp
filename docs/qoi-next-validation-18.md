# QOI Next 第十八轮验证：QOI-Plus RGB 单遍快核、精简 YUV 快核与 800 行正常格式化约束边界

本轮依据用户 2026-12-29 写入 [qoi-next-plan.md](../qoi-next-plan.md) 顶部的 7 条约束与迭代流程，在迭代前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）完成方案讨论与交叉验收。第 18 轮采用第 17 轮后验收确定的**架构解耦方案 A**，包含三条并行工作流：`exp18_rgb`（Track 1，QOI-Plus 单遍 RGB/RGBA 快核）、`exp18_yuv`（Track 2，精简正常格式 YUV 快核）与 `tools18`（`count_lines18.py` 正常格式化与零逗号串行硬检器）。结论：**`tools18` 达标（PASS）；Track 1 架构突破但行数与 RGB 压缩软目标未达；Track 2 性能 3/4 达标，但行数、I420 编码、YUVA 胜率三项未达；800 正常格式化行被后验收判定为结构性约束冲突，已触发第 17 轮停机判据 4**。本轮未集成 `c99ref18`，未运行 `gate18` / `spec18` / `simd18` / `verify18` / `wide16`；用户 7 条约束仍为 **FAIL**；全部计时均为短筛选，非最终验收。

子报告：[exp18_rgb](../research/qoi-next/exp18_rgb/REPORT.md) · [exp18_yuv](../research/qoi-next/exp18_yuv/REPORT.md) · [tools18](../research/qoi-next/tools18/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round18/agy/pre_round18_response.md) / [post](../research/qoi-next/round18/agy/post_round18_response.md)

## 0. 结论摘要

- **`tools18`（PASS）**：`count_lines18.py` 通过 **24 项**单测，硬检 7 项（counted ≤ 800、分号 ≤ 800、bytes ≤ 45,056、顶层逗号串联 = 0、>140 字符行 = 0、>120 字符行 ≤ 10、≥3 语句/分号行 = 0）。实测历史文件均 FAIL：`c99ref16` counted **724** / 分号 **1,306** / bytes **65,726** / 逗号串联 **0**；`c99ref17` counted **1,172** / 分号 **945** / bytes **66,502** / 逗号串联 **169 条语句（281 个逗号运算符）**；`c99ref17/results/qoi_next_stageAB.h` counted **1,648** / 分号 **1,019** / 逗号串联 **183 条**。WSL 与 Windows 均无 `clang-format`，本轮采用静态检查回退（mock 单测覆盖格式化路径）。本轮两轨源码均 **0 逗号串联、0 压行**，行数口径首次完全真实。
- **Track 1（`exp18_rgb/qoi_plus.h`，部分达标：架构成功，行数 / RGB 软目标未达）**：SHA-256 **`4fcc12aac93ef1bbf953484602bbbac72970e70026def4081e1eb35dc329dfc9`**；counted **339**（目标 ≤ 200 未达；physical 361、分号 203、bytes 14,072、max 126、0 逗号串联、0 压行）。严格 C99（x86-64/aarch64）零告警，AVG 合成 **84,578 checks / 0 失败**、AVG-Edge **83,636 / 0**，O2 + ASan/UBSan 0 失败，660 合成与截断/尾随负向通过，perf_driver 6 manifest **256 项（71 RGB + 185 RGBA）failures=0**。压缩（AVG）：RGB 71 项 **457,278,833 vs QOI 512,661,001 = −10.803%，71/71 逐项严格小**（目标 ≤ −14% 未达；`rgb_full59` −10.198%、`rgb_strat` −14.801%）；RGBA 185 项 **46,838,841 vs 63,091,624 = −25.761%，184/185**（唯一失败 `r10a50` 120×120 +72 B）；Bear **−14.357%** 1/1；new4 **−31.289%** 4/4；AVG-Edge 可达 RGB −10.966% 71/71、RGBA −25.884% 185/185，但 RGB 解码跌至 **0.874×**。短筛（CPU11，非最终）：QOI RGB 18.31 / 12.77 instr/B，qoi_plus AVG 17.45 / 11.80 instr/B、423.67 / 516.97 MB/s，配对 **1.024× / 0.952×**；RGBA QOI 9.48 / 5.29，qoi_plus 4.30 / 2.93 instr/B、1,806.77 / 1,907.56 MB/s，配对 **1.810× / 1.273×**；**4/4 ≥ 0.95×、3/4 ≥ 1.00×**。帕累托代价：Track 1 RGB 字节较不合规基线 `c99ref16` **+14.69%（+58.57 MB）**。
- **Track 2（`exp18_yuv/qoi_yuv.h` + `qoi_yuv_api.h`，FAIL）**：`qoi_yuv.h` SHA-256 **`92bf6ec07c2c69832642b9393ac551b488b3386236fdd88ea622e8f2a738bc21`**，counted **1,102** / 分号 **742** / bytes **43,870** / physical 1,134 / 0 逗号串联 / 0 压行 / max 120；`qoi_yuv_api.h` SHA-256 **`eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb`**，counted **126** / 分号 **86** / bytes **5,175**；合计 **1,228 counted / 828 分号 / 49,045 B**（目标 ≤ 460 未达，且仅 YUV+API 已超集成 800/800/44 KB 门禁）。正确性全过：x86-64/aarch64 严格 C99 零告警；合成 **3,820 checks**（O2 + ASan/UBSan）0 失败；真实 YUV 506 项 O2 0 失败（711,093,871 B）；ASan/UBSan 116 项 0 失败；14 manifests / **762 项**回环 0 失败；QEMU aarch64 **3,820 checks 0 失败**。字节：I420 **350/350 胜 QOY3**（full320 320/320、strat 25/25、new4 4/4、bear 1/1），I420 较 ref16 −0.8794%；YUVA full119 **111/119**（未达 ≥ 114；strat 28/32、new4 4/4、bear 1/1），较 ref16 −0.5131%；YUV 合计较 ref16 **−0.8659%**（达 YUV 口径 ≤ −0.8%）；762 项全量（RGB 保持 ref16）**−0.5342%**（未达全量 −0.8%）；bear 3/3。YUVA 失败 8 项为 `r10a52` +445、`r10a37` +247、`r10a44` +189、`r10a41` +161、`r10a42` +133、`real_icon_family` +113、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5。短筛（CPU9，非最终；loadavg 1.4–1.8，hw_ok=1）：I420 编 **359.49 MB/s / 23.79 instr/B = 0.941× QOY3**（目标 ≤ 19.0 且 ≥ 1.05× 未达），解 **738.56 / 10.84 = 1.448×**（达标）；YUVA 编 **898.07 / 9.36 = 1.182×**（达标），解 **1,643.34 / 4.49 = 1.960×**（达标）。
- **800 正常格式化行：结构性约束冲突**：仅 YUV+API 已 **828 分号 / 1,228 counted / 49 KB**；后验收逐函数审计给出的**无损重构底线约 1,333 counted / 903 分号 / ~51 KB**；即使破坏性砍掉 `HALF_FIXED` / `ESC2/4` / `SPARSE2` / `am=3/1` / `kind=10` / `WIDE_LUMA`，仍约 **992 counted** 且压缩/性能崩盘；再合并 16 样快/慢解码仍约 **872 counted**。拆两份独立参考头受 [qoi-next-plan.md](../qoi-next-plan.md#L25-L42)“RGB/RGBA ≤ 600 行、加入 YUV 后累计 ≤ 800 行、共享代码只计一次、共用 ≤ 2 页规范”约束，需用户明示批准。
- **停机判定**：第 15–18 轮四轮实测已形成不可同时达成的物理边界证据链（§5.3），**严格命中第 17 轮约定停机判据 4（约束边界触底）**。后验收明确建议：**立即停止以“硬塞进 800 正常行”为目标的集成/语法迭代，向用户呈报定量边界并请求裁决**；用户取舍选项 A/B/C/D 见 §6.3；可选第 19 轮 2–3 h 最小速度补证（Track 1 RUN 除法/解码指针修复、Track 2 `qn_enc16` 专路），证明只要放宽行数即可纯 C99 标量 **8/8 速度全胜上游**。
- **用户 7 条约束仍 FAIL**：正常格式化行数、性能 8/8、帕累托（Track 1 RGB 较 ref16 +14.69%）、布局仅四布局；SIMD/SIMT 已有 `simd17` 块核但 Track 1 不再块级 SIMD；QEMU 通过（Track 2 实跑，Track 1 仅交叉编译未运行）。本轮未集成 `c99ref18`、未跑 `gate18` / `spec18` / `verify18`。

## 1. 迭代流程与 pre/post agy

- 用户 7 条约束见 [qoi-next-plan.md](../qoi-next-plan.md#L5-L11)；迭代流程与数据集/讨论要求见第 13–17 行。第 17 轮内容提交为 `6775567`，其后 `8ee268a` `docs: record seventeenth-round commit reference` 为本轮开始前 HEAD；工作树 `feat-qoi-next` 干净起跑。
- 本轮 Timeline 为 `tree=tree-3763857aab3d2630`，本报告对应 `finalize` 与共享任务板 **`task-105`**（已 claim，见 §9）；写入范围仅 `docs/qoi-next-validation-18.md` 与 `research/qoi-next/README.md`。各实现者只写各自目录与 ignored `bin/qoi-next-research/build-exp18-{rgb,yuv}/`，未执行 `git add`/`commit`/`stage`；`c99ref16/`、`c99ref17/`、`third_party/`、`bin/data/` 保持只读。
- **迭代前讨论**：2026-12-30 03:11–03:17（+08，约 5.3 min），`gemini-4-neon-xhigh`，conversation **`501af9b3-2884-432a-8052-6e32c5e600d5`**；提示词与响应保存在 [pre_round18_prompt.md](../research/qoi-next/round18/agy/pre_round18_prompt.md)、[pre_round18_response.md](../research/qoi-next/round18/agy/pre_round18_response.md)，另有 `pre_round18_result.json` 与 `pre_round18_agy.log`。
- **迭代后交叉验收**：2026-12-30 03:47–03:51（+08，约 4.0 min），conversation **`ea4d8e90-91fd-4722-b1d6-8b78fac3948d`**；提示词与响应保存在 [post_round18_prompt.md](../research/qoi-next/round18/agy/post_round18_prompt.md)、[post_round18_response.md](../research/qoi-next/round18/agy/post_round18_response.md)，另有 `post_round18_result.json` 与 `post_round18_agy.log`。其结论与第 19 轮建议见 §6。
- **预讨论要点**：Track 1 以单字节前缀 256 码空间实现 QOI-Plus（`INDEX64`/`DIFF`/`LUMA`/`RUN`/`UP_RUN`/`WIDE_LUMA`/`LUMA_A`/`OP_A`/`RGB`/`RGBA`，`0xFD` 保留拒绝），AVG 为默认预测器、AVG-Edge 仅作 10 分钟消融；目标 ≤ 200 正常行、RGB ≤ −14%、RGBA ≤ −24%、Bear 1/1、编解 4/4 ≥ 0.95×（目标 ≥ 1.00×）。Track 2 保留 16 样本 SWAR 块核与 `HALF_FIXED(tag15 替 ESC3)`，删 `yconst` 短组、YUV 稀疏组头、`am=0` 16 项表，合入 `rowzero` 与 `am=3` 严格校验，恢复 `n==16` 快解码与单 escape/宽度预判编码；目标 ≤ 460 计行，I420 编 ≤ 19.0 / 解 ≤ 11.0、YUVA 编 ≤ 9.5 / 解 ≤ 4.8，I420 350/350、YUVA ≥ 114/119、总字节较 ref16 ≤ −0.8%。两轨均过关后才集成 `c99ref18`；未过硬门禁不跑 `gate18`/PDF/`verify18`。
- **范围与缺口**：本轮实际完成 `tools18`、`exp18_rgb`、`exp18_yuv` 三条工作流；**未启动 `c99ref18` 集成**（Track 1 行数超、Track 2 行数/I420 编码/YUVA 胜率未过，且后验收判定 800 行结构性冲突），未运行正式静默 `gate18`、未排 `spec18` PDF、未做 `simd18` 块核对拍、未建立 `round18-verify` 独立复核、未跑 `wide16` 1,006 项。全部性能数字为短筛选，不能作为最终验收。

## 2. tools18：正常格式化与零逗号串行硬检

### 2.1 交付与口径

`research/qoi-next/tools18/count_lines18.py` 实现 counted 口径（去注释后非空非纯注释，预处理行计入）、按 marker 的模块统计、物理行/bytes/分号/行宽统计，以及**顶层逗号运算符串联语句**检测；默认即硬检，7 项全过 exit 0，否则 exit 1；支持多文件、`--json`、`--max-excerpts`、`--clang-format`。单测 [test_count_lines18.py](../research/qoi-next/tools18/test_count_lines18.py) **24 项全过**。

硬门禁（7 项全过才 exit 0）：

| 检查 | 阈值 |
|---|---:|
| counted lines | ≤ 800 |
| semicolons | ≤ 800（较旧脚本 850 更严） |
| file bytes | ≤ 44 × 1024 = 45,056 |
| 顶层逗号串联语句 | = 0 |
| > 140 字符行 | = 0 |
| > 120 字符行 | ≤ 10 |
| ≥ 3 语句/分号行 | = 0 |

### 2.2 实测结果（三份历史文件均 FAIL，符合预期）

| 指标 | 阈值 | c99ref16 | c99ref17 | stageAB |
|---|---:|---:|---:|---:|
| physical lines | — | 772 | 1,189 | 1,665 |
| counted lines | ≤ 800 | **724** | **1,172** | **1,648** |
| file bytes | ≤ 45,056 | 65,726 | 66,502 | 73,220 |
| semicolons | ≤ 800 | 1,306 | 945 | 1,019 |
| max line chars | ≤ 140 | 346 | 126 | 261 |
| > 120 字符行 | ≤ 10 | 181 | 1 | 40 |
| > 140 字符行 | = 0 | 125 | 0 | 11 |
| ≥ 3 语句/分号行 | = 0 | 172 | 0 | 0 |
| **逗号串联语句** | **= 0** | **0** | **169** | **183** |
| 顶层逗号运算符个数 | — | 0 | 281 | 305 |
| 2+ 语句/行 的行数 | — | 274 | 85 | 0 |
| 隐藏额外语句（一行一条口径） | — | 683 | 366 | 305 |
| **硬检结果** | PASS | **FAIL** | **FAIL** | **FAIL** |

- 结论：`c99ref17` 的“正常格式化”仍用**逗号运算符串联**规避单行 ≥3 分号检查（旧脚本 0 行 ≥3 分号、0 行 >140，但新检测器抓到 169 条 / 281 个逗号）；`c99ref16` 虽压行严重但无逗号串联，其 683 条隐藏额外语句、1,306 分号、65,726 B 说明旧判据不能证明合规。`c99ref18` 必须同时通过全部 7 项。
- **关于任务书“约 380 条”**：语义定义下 ref17 的逗号串联语句是 **169 条**（281 个逗号运算符），不是 380；380 是 `c99ref17` REPORT §8“目标需再减 ~380 行（含分号 95 个）”的**减少 counted 行目标量**。若把隐藏语句还原为一行一条：281 个逗号子句 + 85 行“2 条语句/行”各行拆开 = **366 条**，接近 380；工具将 `hidden_extra_statements_if_one_per_line=366` 作为压行程度参考，不代替零逗号串联硬门禁。
- **本轮两轨**：`qoi_plus.h` 339 counted / 203 分号 / 14,072 B、`qoi_yuv.h` 1,102 / 742 / 43,870 B、`qoi_yuv_api.h` 126 / 86 / 5,175 B，均 **0 逗号串联、0 个 2+ 语句/行**；硬检逐项见 §3.1、§4.1（本报告写作时已复跑核实）。

### 2.3 clang-format 可用性与限制

- WSL 无 `clang-format`（`which`/`command -v` 退出 1、`--version` 退出 127、`/usr/lib/llvm-*/bin/clang-format` 无匹配）；Windows PATH 也没有，仓库无 `.clang-format`。`--clang-format` 探测不到时明确报告并**回退静态检查**（`audited=original source`），不会因缺工具假 PASS；格式化模式已用 mock 单测覆盖成功/失败路径，本机无真实 binary 可实跑。
- 已知盲区：括号分组内逗号运算符（如 `x = (a, b);`）与宏展开后逗号链不检测；声明启发式可能把极少数表达式逗号当声明漏报；不是完整 C 解析器；硬阈值固定不可用命令行放宽。当前 ref16/ref17 分组括号逗号运算符实测为 0。

## 3. Track 1（exp18_rgb）：QOI-Plus 单遍 RGB/RGBA 快核

### 3.1 交付与码流

- `research/qoi-next/exp18_rgb/qoi_plus.h` SHA-256 **`4fcc12aac93ef1bbf953484602bbbac72970e70026def4081e1eb35dc329dfc9`**；权威审计（`tools18/count_lines18.py`，本报告复跑一致）：physical **361** / counted **339** / bytes **14,072** / semicolons **203**；line width max **126**，>120 共 **2** 行（L10 API 声明、L162 UP_RUN 扫描条件），>140 **0**；逗号串联 **0**，3+ 分号行 **0**，2+ 分号行 **0**；静态硬检 **PASS 7/7**。**Track 1 软目标 counted ≤ 200 未达**（超 139 行）；未用压行/逗号串联凑数。
- 容器：`"QP"`(0x51,0x50) + fmt(3=RGB24 / 4=RGBA32) + reserved=0 + LE32 width + LE32 height，共 **12 B**；无 trailer/CRC；解码必须恰好消费完输入（尾随/截断/坏头/保留位/像素数 > 400,000,000 均拒绝）。
- 像素状态 `uint32_t`（R|G<<8|B<<16|A<<24），`prev=(0,0,0,255)`，`cache[64]` 先清零再预置 `cache[h(prev)] = prev`；`h(px) = ((px ^ (px >> 16)) * 0x45D9F3B) >> 26`。
- 预测器：默认冻结为 **AVG**（`QOI_PLUS_EDGE=0`）。`y==0` 时 `P=L_rgb`；`y>0` 时 `P_rgb=floor((L_rgb+U_rgb)/2)`（SWAR 无跨字节进位）。`AVG-Edge`（`P=(U==UL)?L:(L==UL)?U:avg(L,U)`，行首 `UL=L`）仅编译期消融，不写入码流、与 AVG 流不互操作。
- 操作码：`00..3F INDEX`（不刷 cache）；`40..7F DIFF`（dr,dg,db∈[-1,2] 相对 P，A=L.a）；`80..BF LUMA`（2 B，dg∈[-32,31]、drg/dbg∈[-8,7]）；`C0..DE RUN 1..31` / `DF+ext 32..287`（不刷 cache，可跨行）；`E0..EE UP_RUN 1..15` / `EF+ext 16..271`（仅 y>0、受行内剩余限制、非重叠 `memcpy`、不刷 cache）；`F0..F7 WIDE_LUMA`（3 B，dg∈[-64,63]、drg/dbg∈[-32,31]）；`F8..FB LUMA_A`（3 B，仅 RGBA：dg∈[-8,7]、drg/dbg∈[-4,3]+8b A）；`FC OP_A`（2 B，仅 RGBA：RGB=L.rgb+8b A）；`FD` 保留拒绝；`FE RGB`（4 B，保持 L.a）；`FF RGBA`（5 B，RGB 流拒绝 F8..FC 与 FF）。
- 实现要点：编译期通道特化（`ch=3/4` 常量化消除每像素通道分支）；非末像素 4B 读与重叠写、RGB24 末像素严格 3B 读写；编码顺序 RUN → UP_RUN → INDEX → 差分阶梯（DIFF→LUMA→WIDE_LUMA→字面量；RGBA 变 alpha 时 OP_A→LUMA_A→RGBA）；cache 仅在非 INDEX 且非 RUN/UP_RUN 的操作后写入；解码对 UP_RUN 做行内剩余校验。

### 3.2 正确性

- **严格 C99**：x86-64 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警；aarch64 `aarch64-linux-gnu-gcc`（GCC 16.2.0）同选项零告警（仅交叉编译，**未跑 QEMU**）。
- **O2 合成/负向/语义**：AVG **checks=84,578, failures=0**；AVG-Edge **checks=83,636, failures=0**（检查数差异来自不同码流的截断前缀数量）。**ASan/UBSan** 下 AVG 与 Edge 均 **0 失败**。覆盖 30 尺寸 × 11 图样 × RGB/RGBA = 660 个回环（1×1、奇宽高、2×2、31/32/33、271/272、287/288、300、400×3、129×65、513×1、1×513、255×3、随机等），含纯色、逐行相同（UP_RUN）、渐变、随机、调色板、A=0 隐藏 RGB、alpha 步进、条纹、上行拷贝+噪声、长 RUN；逐项校验 encode→decode 逐字节、容器头、编码确定性、out_cap 边界、尾随字节、截断前缀失败；负向覆盖坏头/保留位/FD、y0 UP_RUN、RUN 越界、各 op 截断、UP_RUN 跨行、RGB 流拒绝 RGBA 相关 op、输出容量不足、空指针等。
- **真实集回环**：perf14 `perf_driver` 对 6 个 manifest 的 **256 条记录（71 RGB + 185 RGBA）**执行 public+prealloc 编码/解码校验：**failures=0**（每个 manifest 的 failures 均为空；qoi_plus 的 own_public_ok/own_prealloc_ok 全为 1）。
- **未做**：随机字节变异 fuzz、独立 Python 解码器、QEMU 运行（仅 aarch64 严格交叉编译）、400M 像素极值真实分配。

### 3.3 压缩率（对上游 QOI C；全码流字节，含各自头/尾）

| manifest | items | QOI B | qoi_plus AVG B | vs QOI | AVG 胜/平/负 | AVG-Edge vs QOI |
|---|---:|---:|---:|---:|---|---:|
| rgb_full59 | 59 | 445,288,855 | 399,878,127 | **−10.198%** | 59/0/0 | −10.364% |
| rgb_strat | 12 | 67,372,146 | 57,400,706 | **−14.801%** | 12/0/0 | −14.942% |
| rgba_full148 | 148 | 54,569,269 | 41,389,261 | **−24.153%** | 147/0/1 | −24.267% |
| rgba_strat | 32 | 5,891,328 | 3,593,152 | **−39.010%** | 32/0/0 | −39.147% |
| bear_rgba | 1 | 287,187 | 245,956 | **−14.357%** | 1/0/0 | −16.068% |
| new4_rgba | 4 | 2,343,840 | 1,610,472 | **−31.289%** | 4/0/0 | −31.394% |
| **RGB 合计** | **71** | **512,661,001** | **457,278,833** | **−10.803%** | **71/0/0** | −10.966% |
| **RGBA 合计** | **185** | **63,091,624** | **46,838,841** | **−25.761%** | **184/0/1** | −25.884% |

- 目标核对（final AVG）：**RGB ≤ −14% 未达**（合计 −10.803%；`rgb_full59` 仅 −10.198%，`rgb_strat` −14.801%），71/71 逐项严格小于 QOI 但总字节目标仍差约 3.6%（需再省约 16.4 MB）；**RGBA ≤ −24% 达标**（−25.761%）；**Bear 1/1 胜达标**；**100% 逐项严格小未达**，AVG 为 **255/256**，唯一失败项 `r10a50`（120×120 RGBA，category=new_reaction_small）：21,740 B vs QOI 21,668 B，**+72 B（+0.33%）**；AVG-Edge 为 256/256（185/185 RGBA）。
- **AVG-Edge 消融**：RGB 71 项总字节 457,278,833 → 456,443,011（−835,822 B，−0.183%）；RGBA 46,838,841 → 46,760,930（−77,911 B，−0.166%）；RGB 编/解 instr/B 17.45/11.80 → 20.47/13.82（+17.3%/+17.1%）；RGBA 编/解 4.30/2.93 → 4.72/3.12（+9.8%/+6.5%）；RGB 解码配对 MB/s 0.952 → **0.874**（失败）。选择 **AVG**：Edge 仅带回约 0.18%/0.17% 总字节和 `r10a50` 一项，却使 RGB 解码跌出 0.95 门，且各项指令数增加 6–17%。后验收指出 `rgb_full59` 上 `c99ref16` 已达 0.894 B/px（7.15 bpp），而逐像素字节对齐码流对非 `RUN`/`INDEX` 像素存在 **≥ 1.00 B/px** 的信息论地板；AVG-Edge 也只到 −10.966%，差距不是预测器选择。
- **帕累托代价（相对不合规基线 `c99ref16`）**：Track 1 RGB 71 项 457,278,833 B vs ref16 398,712,404 B = **+58,566,429 B（+14.69%）**；RGBA 46,838,841 vs 46,685,886 = +152,955 B（+0.33%）；RGB/RGBA 合计 504,117,674 vs 445,398,290 = +58,719,384 B（+13.18%）。与 Track 2 YUV 简单相加（**未集成**）的 762 项为 **1,215,211,545 B**，较 ref16 1,162,703,497 B **+4.52%**，对上游 1,427,409,521 B 仍 **−14.87%**。

### 3.4 性能短筛（非最终；CPU11、public、3 轮 × 80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；`perf_event_open` 用户态 instructions/cycles；全部 **hw_ok=1、绑核 CPU11**；无其他 perf_driver；loadavg 约 0.99–1.27。**非静默窗口、非最终验收证据。**

| 套件 | 方向 | QOI instr/B | qoi_plus instr/B | QOI MB/s | qoi_plus MB/s | 配对 MB/s 倍率 |
|---|---|---:|---:|---:|---:|---:|
| rgb_strat | encode | 18.31 | **17.45** | 404.22 | 423.67 | **1.024×** |
| rgb_strat | decode | 12.77 | **11.80** | 540.59 | 516.97 | **0.952×** |
| rgba_strat | encode | 9.48 | **4.30** | 995.09 | 1,806.77 | **1.810×** |
| rgba_strat | decode | 5.29 | **2.93** | 1,567.82 | 1,907.56 | **1.273×** |

- 最终插件 `qoi_plus`（默认 AVG）达到 **编/解 4/4 ≥ 0.95× QOI**：RGB 编 1.024、解 0.952；RGBA 编 1.810、解 1.273；冲刺 **≥ 1.00× 为 3/4**。RGB 解码 0.952（同代码 `qoi_plus_avg` 为 0.973）在 0.95 阈值附近波动，**不能当作静默窗口证据**；指令数层面 RGB 编 17.45 < 18.31、解 11.80 < 12.77，但解码 cycles/B 7.81 仍略高于 QOI 7.37。
- **后验收根因定位**（[qoi_plus.h](../research/qoi-next/exp18_rgb/qoi_plus.h)）：编码器在 **每次 RUN**（哪怕长度 1）与解码 RUN 中做 64 位整数除法 `pos % w` / `pos / w`（[L151–L152](../research/qoi-next/exp18_rgb/qoi_plus.h#L151-L152)、[L278–L279](../research/qoi-next/exp18_rgb/qoi_plus.h#L278-L279)）；解码每像素乘 `pos * ch` 并含运行时 `is_a` 分支（[L305–L331](../research/qoi-next/exp18_rgb/qoi_plus.h#L305-L331)）。改为同行快加 `x += n; if (x >= w) ...` 并维护字节指针，即可不改语法把 RGB 解码推过 1.05×；后验收同时建议拆分 `WIDE_LUMA`/`LUMA_A` 分支、顺手做 10 min `DIFF_G` 零行数消融（预计仅再省 ~1–2%，无法补足 −14% 缺口）。

### 3.5 限制

- 行数 339 counted 超 ≤ 200 目标；RGB 总量 −10.803% 未达 ≤ −14%；`r10a50` +72 B 使 100% 逐项胜未达；RGB 解码 0.952× 余量很小；所有计时为短筛。
- AVG 与 AVG-Edge 是**格式级选择**（不写入码流），两者流不可交叉解码；集成只能选一个默认，规范必须写明。RGB 流状态 A 恒为 0xFF（INDEX 未初始化槽按 0,0,0,255 归一化）；RGBA 流 A 可为 0 并保留隐藏 RGB。
- 未做随机字节变异 fuzz、独立 Python 解码器、QEMU 运行；`qoi_plus_encode` 要求 `out_cap ≥ 12 + w*h*(ch+1)`（最坏上界），`qoi_plus_decode` 要求 `out_cap ≥ w*h*ch`；容器无 CRC/trailer，严格依赖恰好消费。
- 与 `c99ref16` 相比 RGB 字节显著回让，且 Track 1 不再具备块级 SIMD/SIMT 内核，只能依靠 64 行 strip 并行。

## 4. Track 2（exp18_yuv）：精简正常格式 YUV 快核

### 4.1 交付文件、SHA 与行数

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `qoi_yuv.h` | YUV 快核（块核 + 宏组 + 平面调度；`#ifdef QOI_YUV_IMPLEMENTATION`） | **`92bf6ec07c2c69832642b9393ac551b488b3386236fdd88ea622e8f2a738bc21`** |
| `qoi_yuv_api.h` | QNC3 容器 + 公共 API 包装（`QOI_NEXT_IMPLEMENTATION`，与 ref16 同签名/错误码/flag） | **`eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb`** |
| `tests_exp18_yuv.c` | 合成 + 负向 + 块级/A 子头/容器测试（3,820 checks） | `70a03d7ef363ace6c188a63716ae548728af7ae6fc5e854ff677e1a3840b029f` |
| `exp18_plugin.c` | perf14 插件（仅 I420/YUVA420P mask） | `cebd3ccb2643a735a54d5cfa3b7759e14de9073e57f8d1837ba992eaa81e1c7c` |
| `real_check.c` | manifest 逐项回环（YUV） | `63cf8df337f3aaf542accb8487ba4aaf1d7b1e5d523348357543ef9c510318a6` |

**行数（`tools18/count_lines18.py`，本报告复跑一致）**：

| 文件 | counted | physical | semicolons | bytes | >120 行 | >140 行 | 逗号串联 | 2+ 语句/分号行 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `qoi_yuv.h`（core） | **1,102** | 1,134 | 742 | 43,870 | 0 | 0 | 0 | 0 |
| `qoi_yuv_api.h`（容器/API） | 126 | 134 | 86 | 5,175 | 0 | 0 | 0 | 0 |
| **合计（Track2 core+API）** | **1,228** | **1,268** | **828** | **49,045** | 0 | 0 | 0 | 0 |

- 严格遵守“不压行、零逗号串行、一语句一行”：0 个 2+ 语句/分号行、0 个顶层逗号操作符，最长行 120 字符。**未达 ≤ 460 counted 目标（实际 1,102，超 2.4×）**；即使不计容器/API 也是 1,102。超预算结构原因：块核双通路（`qn_dec16` 与 `qn_dec_tail` 必须分开，约 180 + 115 行）、编码 `qn_enc_block` / `qn_plan` / `qn_emit`（约 290 行）、SWAR/表/helper（约 150 行）、10 个 tag 的解析/发射；宏组/平面层约 330 行（kind00/01/10/11、跨行 run、4 种 A 子头 `am=0..3` 含 `am=3` mask/k 校验、6 个块调用点的 LEFT/UP 前驱与 A 子头 slot 逻辑）。按分配删除 `yconst`/稀疏组头/`am=0` 表估计只省约 85 行，无法弥补约 640 行差额。本实现诚实最小正常格式行数为 **1,102 counted（742 分号）**。
- 其他约束：纯 ISO C99，无 `__int128`/builtin/可写全局（仅 `static const` 只读表），单次上界 malloc，无 CRC；小端主机假设（SWAR `memcpy` 64-bit load/store）。
- 备注：`exp18_yuv/REPORT.md` §1 第 3 点称 Track 1 实测 `qoi_plus.h` 为 365 counted / 239 分号；该数字与并行快照有关，**本报告以 `exp18_rgb/REPORT.md` 与本次复跑的权威结果 339 counted / 203 分号 / 14,072 B 为准**。

### 4.2 正确性与负向验证

- **严格编译**：x86-64 与 aarch64（GCC 16.2.0）`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 对 tests/plugin 零告警。
- **合成（O2 / ASan+UBSan）**：`tests_exp18_yuv` **checks=3,820 failures=0**（ASan/UBSan 同样 3,820 / 0）。覆盖 1×1、2×1、1×2、…、513×11 等 24 尺寸 × I420/YUVA × 9 图样（渐变、随机、条带、小残差、A=0 隐藏非零 YUV、全常量、全零、稀疏脉冲、长 run 512×32/1024×64/600×3/1920×8），含奇宽奇高、长 LEFT/UP run；块级随机 n=1..16 × 残差宽度 × LEFT/UP 回环；显式触发 tag 0/1..8(2..8)/9/10/11/12/13/14/15（含 `HALF_FIXED` w0>0,w1>0 与 w0=0,w1>0）；n=9..16 × w0,w1=0..8 共 **720 组 HALF_FIXED** 手工载荷解码对拍；A 子头 `am=3` k=1/k=2 回环。
- **负向 0 失败**：HALF_FIXED n≤8 / w0>8 / w1>8 / 截断拒绝；`am=3` mask=0（k=0）、k>2、k=1 未用高位非零拒绝；`am=0` 无上行、`am=1` 非 0x01、`am=2` 截断；kind10 bit2/bit5 置位、I420 achg、gy=0 yup、run count=0/过长/缺 ext；kind3 on I420 拒绝；SP1 pos≥n、SPARSE 位图 0/越界、SP2 p1≤p0/p1≥n、ESC 截断；容器坏 magic/flags/hflags/短流/尾随字节/out_format 不匹配/零尺寸/RGB 拒绝；FIXED w=1 手工流。`A=0` 隐藏非零通过 round-trip 逐字节验证。
- **真实 manifest（O2）**：8 个 YUV manifest **506 项全回环 0 失败**，总流 **711,093,871 B**。**ASan/UBSan**：真实抽样 116 项（YUV 67 项 + RGB/RGBA 49 项由只读 c99ref16 代跑）**0 失败**，ASan leak 检测开启。
- **14 manifests / 762 项**：perf14 driver public 逐项 encode→decode：YUV 506 项（exp18yuv）+ RGB/RGBA 256 项（ref16 原样）全部 `own_public_ok=1`，**failures=[]，762/762 回环通过**。
- **aarch64 QEMU**：静态 aarch64 tests 经 binfmt_misc/QEMU 运行 `SUMMARY checks=3820 failures=0`。QEMU 仅功能验证，不报性能。

### 4.3 压缩率（perf14 public encode；`results/bytes_summary_exp18yuv.json`）

| manifest | items | exp18_yuv B | ref16 B | 上游 QOY B | vs ref16 | 胜/平/负 vs 上游 |
|---|---:|---:|---:|---:|---:|---|
| i420_full320 | 320 | 655,441,582 | 661,237,201 | 782,840,259（QOY3） | −0.877% | **320/0/0** |
| i420_strat | 25 | 28,652,379 | 28,923,970 | 33,749,197（QOY3） | −0.939% | **25/0/0** |
| new4_i420 | 4 | 535,261 | 543,596 | 644,203（QOY3） | −1.534% | **4/0/0** |
| bear_i420 | 1 | 168,873 | 169,039 | 170,480（QOY3） | −0.098% | **1/0/0** |
| yuva_full119 | 119 | 21,660,011 | 21,773,939 | 27,562,904（QOY4） | −0.523% | **111/0/8** |
| yuva_strat | 32 | 3,693,466 | 3,703,203 | 5,573,189（QOY4） | −0.263% | **28/0/4** |
| new4_yuva | 4 | 721,118 | 732,874 | 887,706（QOY4） | −1.604% | **4/0/0** |
| bear_yuva | 1 | 221,181 | 221,385 | 228,958（QOY4） | −0.092% | **1/0/0** |

- **I420：350/350 严格胜 QOY3**；I420 合计 684,798,095 B，较 ref16 690,873,806 B **−6,075,711 B（−0.8794%）**。**YUVA：full119 仅 111/119（未达 ≥ 114/119，差 3 项）**；strat 28/32、new4 4/4、bear 1/1；YUVA 合计 26,295,776 B，较 ref16 26,431,401 B **−135,625 B（−0.5131%）**；ref16 原本失利的 `r10a33`(+14) 本实现翻正。
- **合计**：YUV 506 项 711,093,871 B，较 ref16 YUV 717,305,207 B **−6,211,336 B（−0.8659%）** → 按 YUV 口径达到 ≤ ref16 −0.8%；按 14 manifests 762 项全量（RGB 保持 ref16）为 1,162,703,497 → 1,156,492,161 B，**−0.5342%**，未达全量 −0.8%（若集成需 Track 1 RGB 再较 ref16 省 ≥ 3.09 MB）。对上游全量 −18.98%。**bear 3/3 胜**（bear_i420 168,873 < 170,480；bear_yuva 221,181 < 228,958；bear_rgba 在 Track 2 的 762 口径中取 ref16 265,089 < 287,187，Track 1 实际为 245,956 B 更优）。
- **YUVA full119 失败 8 项（exp18−QOY4）**：`r10a52` +445、`r10a37` +247、`r10a44` +189、`r10a41` +161、`r10a42` +133、`real_icon_family` +113、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5；`yuva_strat` 失败 4 项与其中部分重叠（`r10a42` +133、`real_icon_family` +113、`syn_flat_semitransparent` +7、`syn_flat_transparent` +5）。**归因**：`syn_flat_*` 依赖已按要求删除的 **`yconst` 短组**；`r10a41`/`r10a42`/`real_icon_family`/`r10a44` 等 120×120 reaction/icon 的大头差值来自已删除的 **kind10 稀疏组头** 与 **`am=0` 16 项单槽表**（`exp17 B_b2r_open` 带这些特性时为 115/119）。在本轮授权语法内未找到可补回 ~100 B 的合法机制；消融表明即使打开全套预测器/escape 评估也不能翻转这 8 项（§4.5）。

### 4.4 性能短筛（非最终；CPU9 绑核，public API，3 轮 × 80 ms，20 ms warmup，seed 1607）

环境：WSL x86-64，gcc 16.2.0，`-O2` 无 `-march=native`；loadavg 1.4–1.8（共享机有其他负载）；全部 `hw_ok=1`。**短筛不可作最终验收。**

| 套件 | 方向 | exp18 instr/B | 目标 | exp18 cyc/B | exp18 MB/s | 上游 instr/B / MB/s | 配对 MB/s 倍率 | 判定 |
|---|---|---:|---|---:|---:|---|---:|---|
| i420_strat | 编 | **23.79** | ≤ 19.0 且 ≥ 1.05× | 11.04 | 359.49 | 19.33 / 381.92（QOY3） | **0.941×** | **未达** |
| i420_strat | 解 | **10.84** | ≤ 11.0 且 ≥ 1.40× | 5.53 | 738.56 | 17.00 / 509.99（QOY3） | **1.448×** | **达标** |
| yuva_strat | 编 | **9.36** | ≤ 9.5 且 ≥ 1.10× | 4.59 | 898.07 | 12.25 / 759.74（QOY4） | **1.182×** | **达标** |
| yuva_strat | 解 | **4.49** | ≤ 4.8 且 ≥ 1.75× | 2.56 | 1,643.34 | 9.50 / 838.54（QOY4） | **1.960×** | **达标** |

- **对目标判定**：I420 解码达标（10.84 ≤ 11.0、1.448× ≥ 1.40×）；YUVA 编/解达标；**I420 编码未达标**（23.79 > 19.0，差 4.79 instr/B；0.941× < 1.05×，差 0.109×）。相对 ref16（31.47 instr/B、297.74 MB/s）本实现 I420 编指令数降 24.4%、MB/s 1.207×；YUVA 编码 MB/s 与 instr/B 方向一致但属边界值（前几轮短筛 1.072–1.081×，静默窗口需复测）。
- **I420 编码根因（后验收复核）**：`qn_enc_block`（[qoi_yuv.h#L300](../research/qoi-next/exp18_yuv/qoi_yuv.h#L300)）out-of-line、6 个调用点，未专化 `n==16`（每块 4 次 `lomask/himask` 与动态 `nb`）；`qn_plan` 4 个调用点，所有 `w≥3` 块都试 `HALF_FIXED`，`wl==wu≥3` 全部双评；`qn_dec16`/`qn_dec_tail` 每块调用仍 out-of-line。实现侧记录：37 个 helper 改 `static inline` 使 I420 编 27.98 → 27.32 instr/B、解码 12.26 → 10.84；`qn_plan` 由 `costs[8]` 数组+循环改顺序 if（去数组循环、字节不变）带来 **−3.5 instr/B**（27.32 → **23.79**）的最大单项收益。
- **可救性评估（后验收）**：拆分 `qn_enc16` 编译期 `n==16` 专路并强制内联、收紧 `wl≥5` 双评与 `HALF_FIXED` 触发，可压入 **~17.5–19.0 instr/B**（≥ 1.05× QOY3，字节微让约 +0.3–0.5%，保 I420 350/350），但会**再增约 80–100 行**；本轮时间盒内未做。

### 4.5 关键消融

**编码器剪枝的字节代价**（`ablate_encoder.py`，7 个 YUV manifest、163 项；base 55,652,289 B）：

| 变体 | 7-manifest 总字节 | 相对 base | yuva_full119 胜 QOY4 |
|---|---:|---:|---:|
| base（单档 escape + 双评剪枝） | 55,652,289 | 0 | 111/119 |
| fullesc（w≥5 c≥4 同时试 ESC2+ESC4） | 55,597,130 | **−55,159 B（−0.099%）** | 111/119 |
| fullpred（所有块双评预测器） | 55,460,652 | **−191,637 B（−0.344%）** | 111/119 |
| fullboth（两者全开） | 55,404,298 | **−247,991 B（−0.446%）** | 111/119 |

- 预测器双评剪枝与单档 escape 合计让抽样 YUV 字节回让 0.446%，但**不改变 8 个 YUVA 失败项**：fullboth 后 `r10a41` 仍 +38、`r10a42` +29、`real_icon_family` +67，`syn_flat_*` 不变。因此 114/119 缺口来自被删除的 `yconst`/稀疏组头/`am=0` 表，而非剪枝。I420 full320 未纳入本次消融（时间所限），只做 7 个较小 manifest。
- **后验收决定**：YUVA 111/119 按**防过拟合止损**，严禁为这 8 条失败加回 `yconst`/稀疏组头/`am=0` 表（约 85 行）；I420 编码可救但会进一步恶化行数。

### 4.6 限制

- 行数硬目标未达（core 1,102 counted 超 ≤ 460 2.4×；+API 合计 1,228 counted / 828 分号 / 49 KB），且尚未计 Track 1。
- I420 编码性能未达（23.79 vs ≤ 19.0；0.941× vs ≥ 1.05×）；YUVA 编码/解码 MB/s 处于边界，需静默窗口复测。
- YUVA 111/119 未达 ≥ 114/119；完整 762 项在 RGB 保持 ref16 下仅 −0.5342%，未达 −0.8%；集成后 Track 1 RGB 相对 ref16 增大，全量 −0.8% 目标将无法达成。
- 语法严格性新增点：`am=3` 除 `mask=(a0>>2)&15, 拒 k==0/k>2` 外，额外拒绝 k==1 时未用高位（`ah>>11`）非零；ref16/exp17 未拒绝此情形，编码器只产生高位 0，合法流不受影响；若 `spec18` 需容错可删该 1 行检查。`am=2` 仍按 ref16 不检查保留高位。
- 小端主机假设；raw 仅 I420/YUVA420P（四布局之外不支持）；行首 LEFT 前驱固定 0（`rowzero`，与 simd17 消融 +0.0047% 一致）；`HALF_FIXED=tag15` 与 simd17 早期 HALF tag 12 语义一致（n>8、`w0|(w1<<4)`、w0/w1≤8、两半各自 bias）。未做独立 Python 解码、2 页 spec、AVX2/NEON 内核本轮对拍（属后续 `spec18`/`simd18`）。

## 5. 用户 7 条约束审计与 800 行边界证据

### 5.1 约束审计

| # | 约束 | 第 18 轮现状 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | 两轨原型均纯 C99，x86-64/aarch64 严格零告警、无禁用物；压缩对比直接以上游 QOI/QOY3/QOY4 为基准；但**未集成 `c99ref18`、无冻结参考头** | **PASS（原型层面；集成未完成）** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | Track 1 RGB 字节较 `c99ref16` **+14.69%（+58.57 MB）**、RGB/RGBA 合计 +13.18%；Track 1 虽相对上游 RGB −10.803%、RGBA −25.761%，但相对上一轮不合规基线明显回让；Track 2 YUV 较 ref16 −0.8659%；两轨简单相加（未集成）762 项较 ref16 **+4.52%**；性能 8/8 未全胜 | **FAIL** |
| 3 | 无需兼容上游；KISS；核心 ≤ 800 行；spec ≤ 2 页 PDF | 正常格式化 339 + 1,102 + 126 = **1,567 counted / 1,031 分号 / 63,117 B**；仅 YUV+API 即 1,228 / 828 / 49,045 B；无损重构底线约 1,333 / 903；语法未冻结，未产出 `spec18` PDF | **FAIL** |
| 4 | 核心目标：性能-压缩率在 C99 参考实现上均优于上游 | 压缩：Track 1 RGB 71/71 但 −10.803% 未达 ≤ −14%、RGBA 184/185 −25.761%、Bear 1/1；Track 2 I420 350/350、YUVA 111/119（未达 ≥ 114）、YUV 合计 −0.8659%、762 全量 −0.5342%（未达 −0.8%）。性能短筛：8 个方向中 6 个 > 1.00×（RGBA 编/解、YUVA 编/解、RGB 编、I420 解），**RGB 解 0.952×、I420 编 0.941×**；未集成、无静默 gate | **FAIL** |
| 5 | 计划与方向不符时以实际改进方向为准；文档为初始参考 | pre/post agy 已记录方案 A 架构解耦与失败处置；方向记录完整；但计划中的八布局 + NV12 未实现，本轮仍仅四布局 | 方向记录 **PASS**；范围 **FAIL** |
| 6 | 算法同时兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | `simd17` 已有 AVX2/NEON 16 样本块核证据（60,612 块 0 失败），Track 2 保留块核语义（`HALF_FIXED=tag15`、`rowzero`），但**未集成**、无 `simd18` 新对拍；Track 1 QOI-Plus **不再有块级 SIMD/SIMT 内核**，仅靠 64 行 strip 并行；CUDA/SIMT 本轮未复跑 | **部分 / 未完成** |
| 7 | 无 ARM 设备时可用 QEMU 验证 aarch64 编译运行，不作性能参考 | Track 2 的 aarch64 合成 3,820 checks 经 QEMU **0 失败**；Track 1 仅 aarch64 严格交叉编译、**未运行 QEMU**；均未用于性能结论 | **PASS（Track 2；Track 1 未跑）** |

- **布局缺口**：仍只覆盖 RGB24/RGBA32/I420/YUVA420P；八布局（I422/YUVA422P/I444/YUVA444P）与 NV12/NV12A 原生支持未实现；`wide16` 的 1,006 项未运行。
- **闸门缺口**：本轮未集成 `c99ref18`，未跑正式静默 `gate18`、未排 `spec18` 2 页 PDF、未做 `simd18` 块核对拍、未建立 `round18-verify` 独立复核、未做 ≥10k 独立 Python 解码差分 fuzz。
- **总结**：`tools18` 与两轨原型的正确性/性能/压缩证据可以保留，但按用户约束衡量本轮仍为 **FAIL**；任何未过硬门禁的版本都不得宣称达标。

### 5.2 800 行约束：实测与削减预算表

后验收逐函数审计两轨源码，纠正预讨论“195 + 460 + 85 = 740 行”的过乐观估算：**在零逗号串行、一语句/行的正常格式下，将双架构合入单文件 ≤ 800 行物理上不可行**。最硬的格式无关反证是分号数：仅 `qoi_yuv.h`（742）+ API（86）已达 **828 分号 / 1,228 counted / 49,045 B**，尚未计 Track 1 就全面突破 800 / 800 / 44 KB。

| 阶段 / 削减项 | 预计省行 | 剩余集成合计（counted / 分号） | 性能与压缩代价 |
|---|---:|---:|---|
| 现状（`qoi_plus` 339 + `qoi_yuv` 1,102 + API 126） | 0 | **1,567 / 1,031** | — |
| **第一档：无损集成重构** | | | |
| 1. `qoi_plus` 去独立头/API/Edge、复用 `qn_rd32/wr32`、精简 `qp_fill` | −84 | 1,483 / 983 | 无损（`qoi_plus` → ~255 行） |
| 2. `qoi_yuv` 抽取 A-slot 4 槽寻址（消去编/解两侧重复） | −75 | 1,408 / 943 | 无损 |
| 3. `qn_dec_tail` 冷路径改通用逐 bit 解包 + 删未用 `qn_tagtab`/冗余分支 | −75 | **1,333 / 903** | **无损重构底线**（仍超 533 行、103 分号、~51 KB） |
| **第二档：破坏性砍语法（反证）** | | | |
| 4. 同时砍 `HALF_FIXED`(−85)、`ESC2/4`(−95)、`SPARSE2`(−36)、`am=3/1`(−65)、`kind=10`(−35)、`WIDE_LUMA`(−25) | −341 | **992 / 706** | **全线崩盘**：Bear 失败、失 −1.2% 不帕累托、I420 +1.93%、YUVA ~105/119、RGB ~−7%，**仍 > 800** |
| 5. 再合并 `qn_dec16` 与 `qn_dec_tail`、废除 16 样快路径 | −120 | **872 / ~630** | **仍 > 800**，且 YUV 解码退回 ~15–16 instr/B |

- **拆成两个独立参考头**：[qoi-next-plan.md](../qoi-next-plan.md#L25-L42) 规定“RGB/RGBA ≤ 600 行，加入 YUV 后累计 ≤ 800 行，共享代码只计一次，共用 ≤ 2 页规范”。单方面拆头属于规避硬约束，必须经用户明示批准；且即便拆分，`qoi_yuv.h` 单独仍需 ~950–1,050 行，同样需用户授权放宽。
- **结论的边界**：上述预算是基于实测源码审计与正常格式计数的工程判断，不是对所有可能重构的数学证明；但分号数 828、bytes 49,045、counted 1,228 是当前源码的**格式无关硬事实**，且已证明按现有语法做无损去重仍有 ~1,333 正常行。

### 5.3 四轮证据链与停机判据

第 15–18 轮实测形成的不可同时达成证据链：

1. **R15（QNC2）**：守住 800 正常行与高压缩 → 速度仅上游 **0.28–0.53×**；
2. **R16/R17（QNC3 统一块核 + B1/B2R）**：保住压缩率与 SIMD → 真实行数 1,300–1,500，RGB 标量转置墙锁死在 **0.41–0.74×**；[qoi-next-validation-17.md](qoi-next-validation-17.md) 证实强改双轨导致字节/性能双退；
3. **R18（方案 A 解耦）**：打破标量速度墙 → `tools18` 暴露无损重构底线仍达 **~1,333 正常行**（单 YUV 核即 1,102 > 800）；RGB 单遍触及 1 B/px 压缩下界且失去块级 SIMD。

- 该证据链**严格命中第 17 轮约定的停机判据 4**（“约束边界触底”，见 [qoi-next-validation-17.md](qoi-next-validation-17.md) §6.5）。
- 后验收列出的“立即停机上报判据”已全部触发：① 连续 3 轮（R16–R18）无法在工具化硬检下同时满足全部刚性约束；② `count_lines18.py` 已证明格式无关分号下界（> 900）与无损正常行下界（~1,333）均显著高于 800；③ 语法边际收益枯竭（`AVG-Edge` −0.18% 毁解码、`exp17` 变体 C −0.10% 占 85 行、YUVA 8 项共差 1,300 B）。
- **明确建议**：立即停止以“硬塞进 800 正常行”为目标的集成/语法迭代，准备向用户上报定量边界并请求裁决（§6）。

## 6. 后验收结论与第 19 轮 / 用户取舍

`post_round18_response.md` 的分项验收结论：整体 **FAIL**；`tools18` **PASS**；Track 1 **部分达标**（架构成功，软目标/行数未达）；Track 2 **FAIL**。

### 6.1 后验收分项判断

- **判断①（Track 1：接受 AVG，不硬追 −14%，集成前只修解码热点）**：`rgb_full59` 上 `c99ref16` 为 0.894 B/px（7.15 bpp），而逐像素字节对齐码流对非 `RUN`/`INDEX` 像素存在 ≥ 1.00 B/px 的信息论地板；加 2D `AVG-Edge` 仅从 −10.80% 移至 −10.97%（−0.18%）却令 RGB 解码跌至 0.874×。强加 2 像素 3 B 短码等复杂前缀违背 KISS 与行数预算，并会压垮刚过线的编码速度。唯一零行数/零速度代价可验证的是 `DIFF_G`（绿通道相关差分），预计仅再省 ~1–2%，无法补足 −14% 缺口。**集成前仅修 RUN 64 位除法（[qoi_plus.h#L151–L152](../research/qoi-next/exp18_rgb/qoi_plus.h#L151-L152)、[#L278–L279](../research/qoi-next/exp18_rgb/qoi_plus.h#L278-L279)）与解码字节指针/`is_a` 分支（[#L305–L331](../research/qoi-next/exp18_rgb/qoi_plus.h#L305-L331)），即可不改语法把 RGB 解码推过 1.05×**。同时必须如实记录帕累托代价：Track 1 RGB 字节比不合规基线 `c99ref16` 增大 **+14.69%（+58.57 MB）**，使两轨合计 762 项较 ref16 回退 **+4.52%**（对上游仍 −14.87%）。
- **判断②（Track 2：I420 编码可救但恶化行数；YUVA 111/119 止损；行数不可靠重构解决）**：I420 编码 23.79 instr/B（0.941× QOY3）源于 `qn_enc_block` out-of-line、未专化 `n==16`、所有 `w≥3` 块都试 `HALF_FIXED`、`wl==wu≥3` 全部双评；拆分 `qn_enc16` 专路并收紧 `wl≥5` 双评与 `HALF_FIXED` 触发，可压入 ~17.5–19.0 instr/B（≥ 1.05×，字节微让 ~+0.3–0.5%，保 I420 350/350），但会**再增 ~80–100 行**。YUVA 8 条失败合计仅超 QOY4 **1,300 B**（全量 YUVA full119 已胜 −21.4%），消融证实源头是被删的 `yconst`/稀疏组头/`am=0` 表，**严禁为这 8 条（尤其小图）加回 ~85 行搞过拟合**。

### 6.2 停机建议与可选第 19 轮

- **立即停机上报**：已触发停机判据 4 与全部立即停机判据（§5.3）；建议停止把两轨硬塞进 800 行的集成/语法迭代，向用户呈报定量边界并请求在 A/B/C/D 中裁决。
- **可选第 19 轮（严格 ≤ 2–3 小时，不集成、不跑静默 gate、不写 PDF）**：唯一高信息量的最小速度补证——① 用 30 分钟修 Track 1 RUN 64 位除法与解码指针，证实 RGB 解码稳定 ≥ 1.05× QOI；② 用 90 分钟给 Track 2 加 `qn_enc16` 专路与双评/`HALF` 剪枝，证实 I420 编码稳定 ≤ 19.0 instr/B（≥ 1.05× QOY3）。价值：向上汇报时可给出**无悬念的实证承诺**——“只要批准放宽行数或拆头，纯 C99 标量即可 **8/8 全面超越上游速度**并保持四布局大幅压缩优势”；若连放开行数都无法让 I420 编码过 1.05×，也能避免用户基于错误预期放宽约束。
- **P1（仅在用户批准新约束后启动）**：按 §5.2 第一档执行无损重构（Track 1 → ~255 行、Track 2 → ~950–1,050 行、API → ~130 行），保持 0 逗号串行、0 压行。
- **P2（用户批准后的封板顺序）**：集成并与单轨原型流 762 项逐字节对拍 → `wide16` 1,006 项 + ASan/UBSan/QEMU → 独占静默 `gate19`（95% CI）→ 冻结 SHA → 同步 `simd19`（YUV 块核）→ 排规范 PDF + ≥10k Python 差分 fuzz → 独立 `verify19`。
- **必须放弃项**：放弃硬凑 800 正常行（严禁压行/逗号串行）；放弃回滚 `yconst`/稀疏组/`am=0` 修 YUVA 剩余 8 项；放弃 RGB `AVG-Edge` 与 2 像素短码；放弃 I420 追平 QNC2；四布局未冻结前放弃扩 4:2:2/4:4:4/NV12。
- **超 800 行候选跑 gate/规范的合规性**：按现行 [qoi-next-plan.md](../qoi-next-plan.md#L7) 约束，超 800 行直接判定约束 3 **FAIL**（且方案 A 存在相对 ref16 RGB +14.7% 与 RGB 无块级 SIMD 两处偏离）。**未经用户批准前，严禁将其宣称为达标参考或花费精力排正式 PDF**；若仅为收集证据而跑集成/静默 gate，必须在源码头、报告标题与摘要顶部强制标注 **`EXPERIMENTAL_OVER_BUDGET（违反 800 行硬约束，非达标交付，仅作用户取舍证据）`**，并附上 `count_lines18.py` 完整 FAIL 明细。

### 6.3 用户取舍选项（四选一）

| 选项 | 内容 | 收益 | 代价 / 风险 |
|---|---|---|---|
| **A（推荐）** | 放宽正常格式化预算至 **~1,350–1,500 行**，或拆为两份独立参考头/规范（`qoi_plus.h` ≤ 300 行/1 页 + `qoi_yuv.h` ≤ 1,050 行/2 页） | 第 19 轮补证后纯 C99 标量 **8/8 速度全胜上游** + 四布局大幅胜上游（后验收预估口径 753/762；当前两轨实测 749/762）；YUV 侧保持 100% SIMD/SIMT | 明示接受 RGB 较非合规 `ref16` 回让 14.7% 字节；RGB 侧仅靠 64 行 strip 并行，无块级 SIMD |
| **B** | 坚守单文件 ≤ 800 正常行 + 全 SIMD/SIMT | 保持行数约束与块级 SIMD 方向 | 砍掉 RGB 仅交付精简 YUV 专用标准（需再剪 ~150 行并接受压缩微让）；或保留 RGB 但放弃纯 C99 标量 RGB 速度优于上游（约 0.5–0.8× QOI，交由 AVX2/NEON 补齐） |
| **C** | 坚守 ≤ 800 行 + 四布局共用高压缩 | 守住行数与压缩率 | 回归 `c99ref15`（QNC2）路线，明示放弃标量速度优于上游（0.3–0.5×） |
| **D** | 研究收官 | 保留两项独立技术成果 | 冻结 `exp18_rgb` 与 `exp18_yuv` 作为独立技术成果，不强行合入单一 800 行头文件 |

**裁决后一轮封板收敛判据**：一旦用户选定选项与对应硬阈值，仅在满足“严苛 C99/Sanitizer/QEMU 0 失败 + `count_lines18.py` 0 压行/0 逗号且符合新预算 + 762 项与 `wide16` 达标 + 静默 `gate` 95% CI 达标 + 规范 PDF 与 ≥10k 独立 Python 差分 fuzz 0 差异”后**立即冻结结项，不再开启新一轮微调**。

## 7. 限制与风险

1. **计时全部非最终**：Track 1 为 CPU11、3×80 ms；Track 2 为 CPU9、3×80 ms；均无锁频、静默窗口与 95% CI，共享机 loadavg 1.4–1.8 波动，不能作为 `gate18` 结论。本轮未跑正式静默 `gate18`。
2. **未集成、无独立复核与规范**：没有 `c99ref18` 参考头、`round18-verify`、`simd18` 块核对拍、`spec18` PDF、`wide16` 1,006 项；用户 7 条约束仍 FAIL，任何原型正确性通过都不构成达标声明。
3. **行数口径工具限制**：WSL 无 `clang-format`，本轮用静态检查回退；括号分组逗号运算符与宏展开后逗号链不检测；声明启发式有极少数歧义；不是完整 C 解析器；硬阈值固定。当前两轨均 0 逗号串联/0 压行，但工具无法证明未来不会出现括号内逗号规避。
4. **Track 1 风险**：行数 339 > 200；RGB 总量 −10.803% 未达 −14%；`r10a50` +72 B；RGB 解码 0.952× 余量很小；AVG/AVG-Edge 格式级互斥；无随机 fuzz/独立 Python 解码/QEMU 运行；无 CRC/trailer、严格恰好消费；`out_cap` 上界要求；RGB 侧无块级 SIMD。
5. **Track 2 风险**：行数 1,102 core / 1,228 合计超 460；I420 编码 23.79 instr/B、0.941× 未达；YUVA 111/119 未达且 8 项共差 1,300 B；完整 762 项 −0.5342% 未达 −0.8%；剪枝让抽样字节回让 0.446%；`am=3` 额外严格校验可能与 ref16/exp17 合法流有差异；小端假设；仅四布局；无独立 Python 解码/规范/AVX2/NEON 对拍。
6. **结构冲突结论是工程判断**：§5.2 的削减预算来自后验收对工作树源码的逐函数审计，不是对所有可能重构的穷举证明；但当前文件的分号 828、bytes 49,045、counted 1,228 是格式无关事实，且无损重构底线 ~1,333 行已足以否定“仅靠去重即可进 800 行”。后验收判断基于工作树实测代码与报告核查，不是全新独立复跑；本报告写作时仅独立复跑了三份源码的 `count_lines18.py` 计数与 SHA-256，其余数字引自各子报告。
7. **报告间小差异**：`exp18_yuv/REPORT.md` §1 第 3 点的 Track 1 行数（365 counted / 239 分号）与本报告采用的权威结果（339 / 203）不一致；以 `exp18_rgb/REPORT.md` + `tools18/count_lines18.py` 复跑为准（详见 §4.1 备注）。
8. **平台与上游**：`third_party/qoy.h` 在 ASan 下有自身越界读/数组越界，sanitizer 运行时跳过上游，不属于本头缺陷；仅 GCC x86-64/aarch64 小端验证，未测 Clang/MSVC/32 位/大端；四布局之外不支持；未测 400M 像素极值真实分配。

## 8. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-18.md](qoi-next-validation-18.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 的第 18 轮索引/摘要更新。
- [round18/agy/](../research/qoi-next/round18/agy/)：`pre_round18_prompt.md`、`pre_round18_response.md`、`pre_round18_result.json`、`pre_round18_agy.log`、`pre_round18_stderr.log`；`post_round18_prompt.md`、`post_round18_response.md`、`post_round18_result.json`、`post_round18_agy.log`、`post_round18_stderr.log`。
- [tools18/REPORT.md](../research/qoi-next/tools18/REPORT.md)、[count_lines18.py](../research/qoi-next/tools18/count_lines18.py)、[test_count_lines18.py](../research/qoi-next/tools18/test_count_lines18.py)、[README.md](../research/qoi-next/tools18/README.md) 与 `results/`（`ref16_qoi_next.{txt,json}`、`ref17_qoi_next.{txt,json}`、`stageAB_qoi_next.{txt,json}`、`clang_format_probe.txt`、`clang_format_fallback_ref16.json`、`test_run.txt`）。
- [exp18_rgb/REPORT.md](../research/qoi-next/exp18_rgb/REPORT.md)、`qoi_plus.h`（SHA-256 **`4fcc12aac93ef1bbf953484602bbbac72970e70026def4081e1eb35dc329dfc9`**）、`qoi_plus_plugin.c`、`tests/tests_qoi_plus.c`、`build.sh`、`bench.py`、`count_lines.py`、`results/`（`bytes_summary.json|csv`、`bytes_per_item.csv`、`timing.json|csv`、`ablation.json|csv`、`environment.json`、`verify_runs.json`、`time_runs.json`、`logs/`）。
- [exp18_yuv/REPORT.md](../research/qoi-next/exp18_yuv/REPORT.md)、`qoi_yuv.h`（SHA-256 **`92bf6ec07c2c69832642b9393ac551b488b3386236fdd88ea622e8f2a738bc21`**）、`qoi_yuv_api.h`（SHA-256 **`eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb`**）、`tests_exp18_yuv.c`、`exp18_plugin.c`、`real_check.c`、`bench.py`、`verify_all.py`、`check.sh`、`build.sh`、`finalize.sh`、`ablate_encoder.py`、`results/`（`line_count_core.txt`、`line_count_api.txt`、`tests_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`、`real_o2_yuv.txt`、`real_san_yuv67.txt`、`real_san_rgb49.txt`、`verify_all_items.csv`、`bytes_summary_exp18yuv.json`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_i420_stdout.txt`、`timing_yuva_stdout.txt`、`ablation_encoder.json`、`check_final.txt`、`verify_final.txt`、`sha256_inputs.txt`）。

**关键证据**

- 本报告写作时复跑 `count_lines18.py`：`qoi_plus.h` 339/203/14,072 B（PASS 7/7）；`qoi_yuv.h` 1,102/742/43,870 B（FAIL counted）；`qoi_yuv_api.h` 126/86/5,175 B（PASS 7/7）；并复算上述三份头文件 SHA-256。
- `tools18/results/test_run.txt`（24 项单测全过）；`tools18/results/{ref16,ref17,stageAB}_qoi_next.{txt,json}`（历史文件 FAIL 明细）。
- Track 1：`results/logs/tests_o2.log` / `tests_edge_o2.log`（84,578 / 83,636 checks、0 failures）、`tests_san.log` / `tests_san_edge.log`（0 失败）、`results/verify_runs.json`（6 manifest / 256 项 failures=0）、`results/bytes_summary.json`（RGB −10.803%、RGBA −25.761%）、`results/timing.json`、`results/ablation.json`、`results/logs/count_lines.txt`。
- Track 2：`results/tests_o2.txt` / `tests_san.txt`（3,820 / 0）、`tests_aarch64_qemu.txt`（3,820 / 0）、`real_o2_yuv.txt`（506 项 0 失败、711,093,871 B）、`real_san_yuv67.txt` / `real_san_rgb49.txt`（116 项 0 失败）、`verify_all_items.csv` / `bytes_summary_exp18yuv.json`（762/762 回环，YUV 合计 −0.8659%）、`timing_*.json`、`ablation_encoder.json`、`line_count_core.txt` / `line_count_api.txt`。
- 大型构建物、原始流与计时样本位于 ignored `bin/qoi-next-research/build-exp18-{rgb,yuv}/`，不纳入版本控制。

**复现（WSL，工作树根目录）**

```sh
# tools18
python -m unittest -v research/qoi-next/tools18/test_count_lines18.py
python research/qoi-next/tools18/count_lines18.py research/qoi-next/exp18_rgb/qoi_plus.h \
  research/qoi-next/exp18_yuv/qoi_yuv.h research/qoi-next/exp18_yuv/qoi_yuv_api.h
# Track 1
bash research/qoi-next/exp18_rgb/build.sh
python3 -B research/qoi-next/exp18_rgb/bench.py all
python3 -B research/qoi-next/exp18_rgb/count_lines.py research/qoi-next/exp18_rgb/qoi_plus.h
# Track 2
bash research/qoi-next/exp18_yuv/build.sh
bash research/qoi-next/exp18_yuv/check.sh
python3 -B research/qoi-next/exp18_yuv/verify_all.py
python3 -B research/qoi-next/exp18_yuv/bench.py i420_strat 3 80 20
python3 -B research/qoi-next/exp18_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/exp18_yuv/ablate_encoder.py
```

## 9. Git 状态

- 第 18 轮**尚未提交**；本报告写作时 HEAD 为 `8ee268a` `docs: record seventeenth-round commit reference`（第 17 轮内容提交为 `6775567`）。工作树 `feat-qoi-next` 中 `research/qoi-next/{round18,exp18_rgb,exp18_yuv,tools18}` 为未跟踪目录，README 与本报告为待提交改动；按约定未执行 `git add`/`commit`/`stage`。
- 按本轮约定，提交将包含本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round18,exp18_rgb,exp18_yuv,tools18}`。
- **§Commit：`ee984b4`** `docs: add eighteenth-round QOI-Plus RGB, lean YUV fast core and line-budget boundary analysis`（81 files changed, 12,164 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round18,exp18_rgb,exp18_yuv,tools18}`。另有补提交记录本 hash。
- 未改写历史、未修改或删除 `bin/data/`、`third_party/`、`c99ref15/`、`c99ref16/`、`c99ref17/`；本轮新增仅上述四个调研目录、本报告与 README 更新。
