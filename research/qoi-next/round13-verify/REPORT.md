# verify13 第十三轮独立复核报告

任务：共享 task-76；Timeline tree=`tree-0d5c83f0c4888f01`；分支 `feat-qoi-next`；日期 2026-12-28（Asia/Shanghai）。只写 `research/qoi-next/round13-verify/` 与 ignored `bin/qoi-next-research/round13-verify/`，未改实现者/旧目录，未 stage/commit。本报告全部数字来自本轮独立运行；未用实现者测试作为独立证据。

口径：全部素材是旧设计/回归集，**不是新留出**；本轮不新增解码操作码/压缩机制；性能最终结论只由 perf13 给出，本复核只审计其方法与结果，未独立重测计时。

## 0. 结论摘要

1. **规范成品通过**：`qnc2-spec12/QNC2-spec.pdf` SHA-256 `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec`，2 页 A4（594.96×841.92 pt）。PyPDF 文本抽取与 LibreOffice 逐页渲染确认 Rice `u=(q<<k)|low`/`u>255→ERR_BITS`、REF17 `slot=(b0&31)|(hi<<5)`/`v=(color[slot].RGB, A)`、INDEX2 `idx=(b0&15)|(hi<<4)`/`idx==bucket(v)`/`bucket(0)=0≠idx`、头长 `L=5+len(LEB W)+len(LEB H)`、RUN 组末 `left`、`49152` 均在成品中；Markdown 198 个行内代码片段全部可在 PDF 文本找到（去空白、还原转义竖线后）；两页渲染未见缺字/截断。原版798解 examples 7/7；自写规范 RGB/RGBA 解码器通过 5 个 RGB/RGBA 样例（payload_bits 全一致）与 15 条实际 RGBA 流。
2. **copy799 通过**：候选头 SHA-256 `5dbf37e7…eb94`（= review 版），diff 只改编码选择与等价重构，解码代码未动。自编原版798 重建的 148 条基线流 SHA/字节全等；候选799 的 148 条流全部由原版798解码逐字节回 raw。旧144：相对基线 **137 小 / 7 平 / 0 大，省 132,268 B（38,929,148→38,796,880）**；相对 QOI **143 胜 / 0 平 / 1 负**，r11a10 1588→1625（**+37**）、r11a23 701→690（**−11**）。新4 单列：相对基线 4 小 / 0 平 / 0 大，省 995 B（1,456,066→1,455,071）；相对 QOI 4 胜。自编合成/差分 694 例全部双向解码，RGBA 无变大，RGB/I420/YUVA 与798逐字节相同；457 负向候选中与798状态逐项一致。独立计行 **799**（798 基线为 798）。
3. **stream13 flags 通过**：自编真实入口枚举 256 flags，正式二进制 **2 NEED_MORE(0x01/0x15)、2 ERR_UNSUPPORTED(0x00/0x24)、252 ERR_FLAGS（含0x04/0x05/0x0D）**；`RowEncoder plan/begin` OK 仅 {0x01,0x15}、其余 ERR_ARG；RGB 入口 0x00/0x24 解析、0x01/0x15 UNSUPPORTED、其余 FLAGS。独立编译 `QNC2_STREAM13_CONTROLS` 对照二进制仅额外接受 0x05/0x0D（0x04 仍 FLAGS），差异 0。
4. **stream13 流式独立覆盖**：RGBA148 独立全量完成（编码双输出缓冲均与原版798参考流逐字节相同；148×9分片×2模式=2664 次解码全过；592 次负向全拒；0 失败）。I420 独立 full 9chunk×2模式+负向 = **89/320**（受 perf13 最终计时 GO 停止，未完成全 320 独立重跑；已完成的89项均全模式+负向通过，0失败）。实现者全量结果经 CSV/summary 审计：RGB59 1121/0、RGBA119 2188/0、RGBA25 455/0、RGBA4 79/0、YUVA119 2905/0、I420320 7363/0；每套 9 patterns、decode/neg rows 全量、core flags 全 1。RGB 独立完成前 18/59 项（0 失败）+ 实现者 59 全量审计。
5. **perf13 方法与输出审计**：**审计通过（非独立重测）**。最终窗口 04:56:01–05:06:10，24 runs、1,304 个原始样本（120 组）；主/消融 12×400ms、chunk 10×300ms、frame 9×300ms；所有样本 `cpu=6`；窗口起/终 loadavg 0.88/1.15，quiet 快照 CPU6/14 0%、无重进程。24 个 final verify CSV 共 480 行 `own_decode_ok` 全 1；13 个带交叉解码 run 全 1、11 个无交叉 run 全 0；自编 dump 审计 57/57；关键 REPORT 数字从 raw samples/dumps 复算一致。Q1–Q6 结论口径与 raw/CI 一致（I420 798 更快、copy799 CI 跨 1 不宣称显著减速、gap8 估长显著、Q4 RowSink/chunk 谨慎、Q6 不与不同格式排名），限制（12 样本非旧 25×3、C 分配 vs stream 复用、QOY 准备排除、raw 字节分母、主集小、无锁频、离群）均已在 REPORT 明确；两处非阻塞文档小疵已由 perf13 修复并复核（pair_analysis/pairwise_contrasts.md 表头改为“持平轮数”；REPORT §0/§5 与 PROGRESS 改为“相对 0x04 少 2,144,352 B（5.22% vs 0x04）”，表格保留相对 formal +5.51% 口径）。

## 1. 规范（QNC2-spec12）独立复核

### 1.1 成品与构建一致性

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| QNC2-spec.md | 24,962 | `fc2eb26801a86f54061649e08143aeb600311f454d830c11fce626190aecbf54` |
| QNC2-spec.print.html | 34,757 | `be2a5fa77926bf0f698d8676c138c61e4c5a1886fadcc159d1355c253ff546b0` |
| QNC2-spec.pdf | 758,662 | `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec` |

`BUILD_INFO.json` 的 md/html/pdf SHA 与实际文件逐一相等；`pdf_pages=2`。PyPDF 页面框两页均 594.95996×841.91998 pt（209.9×297.0 mm）。提取文本页 1/2 分别 7,327/7,142 字符。LibreOffice（`document_render` 120 dpi）逐页渲染两页，页 1 的 §1–§3.2、页 2 的 §3.3–§6 全部可读，无方块缺字/表格截断。

### 1.2 公式与完整性

独立脚本 `verify_pdf13.py`（PyPDF + 源码检查）结果见 ignored `spec13/pdf_checks.json`；关键项全部为 true：
- Rice：`u=(q<<k)|low`、`u>255`、`ERR_BITS`（页 1 §2）；tag14 的 `u<4→ERR_GRAMMAR` 也在。
- REF17：`slot=(b0&31)|(hi<<5)`、`v=(color[slot].RGB, A)`、新 A 来自流、RGB 下非法（页 2 §3.3）。
- INDEX2：`idx=(b0&15)|(hi<<4)`、`v=tab2[idx]`、`idx==bucket(v)` 否则 `ERR_GRAMMAR`、未写非0槽被拒、`bucket(v)` 定义与 `bucket(0)=0≠idx`（页 2）。
- 头部：`头长L=5+len(LEBW)+len(LEBH)`、`ULEB128W|ULEB128H`、profile 表 W/H；RUN「组末照常更新left」；COPY_UP `49152` 门限；§3.4 `changes==0`/RUN/COPY_UP 规则。
- **完整性**：按 Markdown 行解析 198 个行内代码片段（≥6 字符，跳 fenced block），去空白并把 Markdown 转义 `\|` 还原为 `|` 后，198/198 均能在 PDF 文本中找到；全部 Markdown 标题（去反引号）均能找到。原问题正是未转义竖线导致表格三行被截断；成品修复后未发现新的公式/片段丢失。
- 渲染器交叉：spec13 用 MuPDF 渲染，本复核用 LibreOffice 独立渲染；两套都显示完整。PDF 字体资源列出 MicrosoftYaHei(-Bold)、NSimSun、CambriaMath，渲染文本含中文/公式，无不可见字体迹象。

### 1.3 独立示例/解码器

- 用原版 798 `qnref`（自编二进制，`research/qoi-next/c99ref12/qoi_next.h`）解码 `examples.json` 全部 7 条流，raw 全等；header 解析的宽度/高度/头长与流一致（flags 字段为 payload flags 而非 QNC2 layoutflags，按六字节核对 layoutflags 均等）。CRC 用 zlib.crc32 独立复算全过；按记录的 payload_bits 检查补零位全零。
- 自写 `spec_decoder13.py`（按规范实现 QNC2 0x00/0x24，含 ULEB/CRC/padding、GW8 域 left、RUN、MASK、COPY_UP、RGB/RGBA 短尾、INDEX/DIFF/LUMA/REF17/INDEX2、普通/显式更新）实际解码：5 个 RGB/RGBA 样例 raw 与 payload_bits 全等；15 条实际 RGBA 流（含 r12n00..03、r11a10、r11a23、real_icon_answer/ignore、r8win00、r9a00、r10a00、r11a00、r9a18、r10a60、r11a12）raw 全等。负向 CRC 翻转、补零位置位、把 RGBA 流标为 0x01 均被拒。

### 1.4 与旧798解码规则逐条对照

对照文件：`research/qoi-next/c99ref12/qoi_next.h`（只读）。

| 规则 | 规范位置 | 798 实现位置/结果 |
|---|---|---|
| magic/legacy、flags、ULEB 最短/3字节/零/上限、H 后即载荷、错误顺序、out_format、payload==0→LIMIT、CRC/PADDING/TRAILING/TRUNCATED | §1 | `qoi_next_parse_header`/`qoi_next_decode` 739–849：一致 |
| ZigZag/unzz、定宽/GH16/Rice k=0..5（q>255、u>255→ERR_BITS）、tag14（最多4bit，u<4→GRAMMAR） | §2 | `qn_plan`/`qn_gh_get` 411–483：一致 |
| gamma(n)（k 个0+最高位先 k+1 位）、gap8（g−1 零填充、u==0→GRAMMAR、越界→RUN） | §2/§5.2 | `qn_gamma_get`/`qn_gap_get` 499–551：一致 |
| I420 行包络：y=0 无位；y>0 1=复制/0=CODED；CODED 内 4-bit tag；tag15+ext0 零块RUN（仅 n=16、不跨行）；ext1+inner，先读 inner 再判首行；inner15 在 I420→GRAMMAR | §4 | `qn_row_get`/`qn_yuv_get` 604–718：一致 |
| YUVA 行前缀 0/10/11；CONST_RUN 常量优先、REPEAT_RUN 聚合、不跨平面；gap8 仅0x15；pred=1 且 y=0→PREFIX | §5 | `qn_yuva_get`/`qn_rowrun_flush`/`qn_yuv_get` 640–718：一致 |
| RGB/RGBA 组前缀 `0/10/110/111`、GW8 3-bit 宽度码（q=0→0，否则 q+1）、像素交织、RGB 重建 R−G/G/B−G、RUN≤剩余完整组、COPY_UP y>0 且 row≤49152、短尾不更新 left；QOI 码字 INDEX/DIFF/LUMA/RGB/RGBA literal/REF17/INDEX2（bucket 校验）、显式更新 color 无条件且 tab2 仅 v≠oldprev | §3.1–3.3 | `qn_gpix` 214–272、`qn_rgb_get` 346–407：一致 |
| §3.4 规范编码器 E（798 优先级：GW8/COPY_UP>RUN flush/MASK/短尾），`cg≤11+pxbits`、`changes==0`、COPY_UP 优先于 GW8 | §3.4 | `qn_rgb_put` 279–344：一致；copy799 是独立候选策略，不改规范 §3.4/不新增解码操作码 |

未发现规范与798规则不一致。限制：PDF 标题仍为“第十二轮收口草案”（spec13 已记录为待用户决定）；Alpha 载荷未冻结；本复核只验证当前四 profile，不涉及 4:2:2/4:4:4/NV12。

## 2. copy799 独立复核

### 2.1 源码、差异与编译/计行

- 基线 `research/qoi-next/c99ref12/qoi_next.h` SHA-256 `d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0`；候选 `research/qoi-next/copy799/qoi_next.h` SHA-256 `5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94`（与 review 版逐字节相同）。
- 独立 diff 审计：差异只在 `qn_run_put`/`qn_rgb_put`（RGBA 全向上行 run≤3 时改发 COPY_UP；run 状态机；`changes/pxbits` 改写为等价的 `maskCost=11+Σqb`）、以及 `qn_fmt_flags`→`qn_layout_flags` 等价静态表重构。解码函数（`qn_gpix/qn_rgb_get/qn_yuv_get/parse_header/decode`）未改；没有新码字/解码操作码。
- 严格 C99：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` 基线/候选/自编辅助都零告警（日志 ignored `copy799/*.build.log`）。
- 独立计行（自写 `count_lines_indep.py`，保留字符串的状态机去注释后统计非空行）：候选 **799 counted**（物理按 splitlines 853 行；若把末尾换行计作额外空行则 854，与实现者 854 口径一致），基线 798 counted。模块合计 29+66+274+303+127=799 与实现者 count.txt 一致（实现者 count.txt 在 review 目录；候选报告目录若未附不影响计数）。

### 2.2 全部 148 实际流

自编 `verify_copy799.py`：用**原版798**重建基线、用候选799编码候选流、用原版798解码候选流回 raw，并用 `third_party/qoi.h` 自行重编 QOI 取字节数；另用候选解码器交叉解基线流。结果（`copy799_independent_148.csv`）：

| 集合 | 项 | 基线字节 | 候选字节 | 省 B | 相对基线 小/平/大 | 相对 QOI 胜/平/负 | QOI 字节 |
|---|---:|---:|---:|---:|---|---|---:|---:|
| 旧144（旧45+第十轮74+第十一轮25） | 144 | 38,929,148 | 38,796,880 | 132,268 | **137 / 7 / 0** | **143 / 0 / 1** | 52,225,429 |
| 第十二轮新4（单列） | 4 | 1,456,066 | 1,455,071 | 995 | 4 / 0 / 0 | 4 / 0 / 0 | 2,343,840 |
| 合计 | 148 | 40,385,214 | 40,251,951 | 133,263 | 141 / 7 / 0 | 147 / 0 / 1 | 54,569,269 |

- 148/148 基线编码 SHA/字节与既有记录一致；148/148 QOI 字节与我独立 QOI 重编一致；148/148 候选流由原版798解码逐字节等于 raw；基线/候选交叉解码均过。
- r11a10：QOI 1588、基线 1672、候选 1625、省 47、ΔQOI **+37**（唯一负项）；r11a23：QOI 701、基线 798、候选 690、省 108、ΔQOI **−11**。
- 相对基线 7 个平项：r10a28、r10u02、r10u03、r11a17、syn_alpha_ramp、syn_flat_semitransparent、syn_flat_transparent（均在旧144）。
- 与实现者 `copy799/actual_148.csv` 核心字段（item/base/copy/saved/qoi/base_sha256/copy_sha256/old798_decode_copy）148/148 一致；实现者 `indep` 变体在早期 summary.json 的 issues 不属于本复核证据，本复核只用自己编码/解码结果。

### 2.3 合成边界、状态、回退、行首、49152、尾组、负向

自编 `verify_copy799_edges.py`（真实 C99 798/799 可执行，自造 raw）：
- **694** 用例：宽度 1..16384、高 1..9、RGBA/RGB、全常/逐行重复/同组块/前缀run/块后变更/噪声/组噪声/尾组/alpha噪声；含行首、1–3组 vs 4+组、256组、2056列（256+1）、12288/12289（49152 门限内外）、12296、16384。全部：候选由原版798解回 raw、基线由候选解回 raw；**任何 RGBA 用例候选不大于基线（0 个变大）**；**RGB 136 例、I420/YUVA 24 例与798逐字节相同**（candidate COPY_UP 仅 RGBA，其他布局编码不变）。
- 阈值/状态证据：w=8, h=2 常量行 base19→copy18（省1B）；w=16/24（run2/3，位节省被字节对齐吸收）大小相等但可正常双向解；w=32/2048/12288/12296/16384 不变大且 decode 正确；w=2056（256组后余1组）base23→copy22（省1B）；行首、尾组、变更回退 RUN、COPY_UP 首行负向均由 798 解码器/状态测试覆盖。
- **457 负向**用例（自造，不依赖实现者）：逐长度截断 0..len-1、逐字节单/双 bit 翻转、尾随 1/3 字节、全部 256 个 layoutflags（只改第5字节）、指定错误 want 格式、宽高0/65537、头截断。候选与798状态 **457/457 完全一致**；仅 2 个预期成功（原0x24流及 want=rgba），其余均失败。
- 这说明候选只是在既有语法内改编码选择：输出仍由旧解码器可解，PSNR/字节口径的节省全部来自实际完整 QNC2 流。

### 2.4 限制

- 本复核未重复实现者的 ASan/UBSan、分配失败注入（failalloc）与全部 204 项实现者边界；这些是实现者测试，不作为本复核独立证据。我们的边界覆盖见上（694+457），并独立严格编译与计行。
- 未把 §3.4 候选编码规则写入正式规范；copy799 可在后续规范修订中描述为可选编码策略，但本轮规范成品仍只定义798 E 规则；解码规则不需改变。

## 3. stream13 独立复核

### 3.1 flags 256（自编 `verify_stream13.cpp flags`，独立于实现者 `check_flags256`）

| 检查 | 正式（无宏） | 带 `QNC2_STREAM13_CONTROLS` 的独立对照编译 |
|---|---|---|
| `StreamDecoder` 5B 头 enumerate(256) | NEED_MORE 2（0x01/0x15）、UNSUPPORTED 2（0x00/0x24）、FLAGS 252；差异0 | NEED_MORE 4（0x01/0x05/0x0D/0x15）、UNSUPPORTED 2、FLAGS 250；差异0 |
| 特例 0x04/0x05/0x0D | 全部 ERR_FLAGS | 0x04 仍 ERR_FLAGS；0x05/0x0D 为 NEED_MORE |
| `StreamDecoder` 未提前 commit | 是（256 全未 commit） | 是 |
| `RowEncoder::plan` / `begin` | OK 仅 0x01/0x15；其余 ERR_ARG 且 begin 无输出 | OK 仅 0x01/0x05/0x0D/0x15；其余 ERR_ARG |
| `RgbStreamDecoder` 5B 头 | NEED_MORE 0x00/0x24；0x01/0x15 UNSUPPORTED；252 FLAGS | 同左，另 0x05/0x0D UNSUPPORTED |
| `RgbRowEncoder::plan` | OK 仅 0x00/0x24；其余 ERR_ARG | 同左 |

原始 CSV 见 `flags256_formal.csv`/`flags256_controls.csv`（ignored 全量及 tracked 摘要）。实现者 `check_flags256.cpp` 与 summary 报差异0，且正式 unit 5157/0、对照 unit 2594/0，与自编枚举一致。对照仅用于独立二进制，正式编译源中 `#ifdef QNC2_STREAM13_CONTROLS` 不启用 0x05/0x0D。

### 3.2 自编独立矩阵（不复用实现者测试）

harness：`verify_stream13.cpp`（SHA `55dc2997…b43`，C++14 `-O2 -Wall -Wextra -Wpedantic -Werror`）编译时 header SHA `f2687165732d09776fce5476f88b1dc44e7156cf93d60c00b88b90d27863fbe6`；参考流由我们自编原版798 `qnref` 从 raw 重新生成（共 527 条：RGB59+RGBA148+I420320），不依赖实现者的参考流/dump；解码均比较 raw、检查 `committed` 仅 finish、未提前提交。

| 套件 | 项 | 编码器 vs 自编798参考 | 分片/模式 | 解码次数 | 负向 | 失败 |
|---|---:|---|---|---:|---:|---:|
| RGBA32 0x24 | 148（旧144+新4） | outputStage=0 与4096 B 两变体均逐字节相等 148/148；`externalReads==raw_bytes` 148/148 | 9 分片（whole/1/2/3/7/64/random×2/boundary）×2 模式（WholeRaw/RowSink） | 2664 | 592（每项 CRC/trailing/trunc1/truncHalf =4）全拒且未提交 | **0** |
| RGB24 0x00 | 18/59（GO 前按 lead 优先级停止后保留部分；完成项全过） | 同左，逐字节相等 | 同上 | 18×18=324 | 18×4=72 全拒 | **0** |
| I420 0x01 | **89/320（GO 时停止；第90项被终止截断不计）** | 每完成项 staged+replay 两编码均与自编798参考逐字节相等；externalReads==raw | 9×2 全模式 | 每项 18；另 CRC/trailing/trunc1/truncHalf 与可适用 padding | 每项 4+padding；全拒未提交 | **0（已完成项）** |

RGBA 原始字节合计 318,129,564 B，参考流 40,385,214 B；148 项覆盖旧45+第十轮74+第十一轮25+第十二轮4。I420 独立 full 在 GO 时未完成全 320（见 §3.3 实现者全量审计），本报告不把部分独立覆盖冒称全量。RGB 独立未完成全 59，未完成的 41 项只由实现者全量测试覆盖并经本复核审计其 CSV。

### 3.3 实现者全量结果审计（仅作为覆盖完整性审计，不冒称独立重跑）

读取 `research/qoi-next/stream13/results/actual_*.csv` 与 `summary.json`（并逐行检查列）：

| 套件 | 行数 | patterns_per_mode | decode_tested | neg_tested | dec_whole/sink 全1 | neg_crc/trailing/truncated 全1 | tally |
|---|---:|---:|---:|---:|---|---|---:|
| RGB59 full | 59 | 9 | 59 | 59 | 是 | 是 | 1121/0 |
| RGBA119 full | 119 | 9 | 119 | 119 | 是 | 是 | 2188/0 |
| RGBA25 full | 25 | 9 | 25 | 25 | 是 | 是 | 455/0 |
| RGBA4 full | 4 | 9 | 4 | 4 | 是 | 是 | 79/0 |
| YUVA119 full | 119 | 9 | 119 | 119 | 是 | 是 | 2905/0 |
| I420 320 full | 320 | 9 | 320 | 320 | 是 | 是 | **7363/0** |

实现者 summary：正式 unit 5157/0、独立对照 unit 2594/0、flags256 差异0；参考流重编 SHA/bytes 核对与记录一致（RGBA119/25/4、YUVA119 SHA+bytes；RGB59/I420320 bytes+payload bits）。因此“I420 320 全量 9chunk×2模式+负向覆盖”**在实现者运行中实际完成**；本复核独立重跑了其中 89 项 full（0失败）与 RGBA148 全量，未独立重跑完成 320 全量。

### 3.4 限制

- 旧 0x05/0x0D 只做对照编译的 header 分类与 plan 检查；实现者说明旧 0x0D 实际流未重跑（仅 unit 2594/0）。本复核未把旧对照能力的实际流作为正式证据。
- 本复核未测性能、不宣称 stream13 速度；流式只验证功能、分片、提交/错误与内存合同（externalReads、无新增堆分配由实现者测试覆盖，本复核未 hook new）。

## 4. perf13 审计

### 4.1 方法审计（源码/脚本，不重测）

- 审计对象：`research/qoi-next/perf13/{perf_driver.cpp,plugins/*,build.sh,run_final.py,run_final_measurement.sh,run_verification.sh,verify_outputs.py,summarize.py,derive_metrics.py,pair_analysis.py,make_manifests.py,make_variants.py}`；全部实测数据在 `bin/qoi-next-research/build-perf13/`。
- 统一插件 ABI（`p13_encode/decode/free`，可选 `p13_prepare`）；QOI Next 通用包装 include c99ref10/11/12、copy799 或 bench-only 变体头；QOI/QOY 为 third_party 原版 C；LZ4 系统 1.11.1；stream13 为预分配 workspace/输出缓冲插件。编译统一 `-O2`（C99/C++14），无 `-march=native`、无 -O3/LTO/PGO。
- 计时：`CLOCK_MONOTONIC_RAW`，单线程，`taskset -c 6` + `sched_setaffinity` 仅 CPU6；每个 sample 一次/多次完整 pass 至 target；随机轮内交错（固定 seed）；warmup 每 job；计时循环内不含文件 I/O、输入准备、验证、dump；循环内包含 codec 调用与返回内存释放。
- 实际配置：17 个主/消融 run 12 samples×400ms（warmup 400ms/项）；2 个 chunk run 10×300ms；5 个 frame probe 9×300ms。24 runs 共 1,304 原始样本、120 label/op 组。我们的独立审计确认每组样本数等于配置、所有样本 cpu=6、无缺样本。
- 静默窗口：final_start 04:56:00 loadavg 0.88，final_end 05:06:10 loadavg 1.15；起/终 `check_quiet` CPU6/CPU14 利用率 0.0%，top 进程无重任务；24 runs 起止 loadavg 0.88–1.21（起点）/0.93–1.21（终点）。copy799 REPORT 提到其短暂 ASan/cc1 批次与 GO 通知前后结束，perf13 REPORT 记录外部干扰 04:55:04–04:55:45 已中止且未与首样本 04:56:01.6 重叠；quiet_start 快照支持窗口起点静默。

### 4.2 输入/输出一致性独立审计

- 最终 24 个 `verification/final/*_verify.csv` 共 480 行；`own_decode_ok` 全部 1；13 个带 `cross_decoder` 的 run 的 `cross_decode_ok` 全部 1；11 个未带交叉解码的 run 全为 0（预期）。
- **独立 dump 审计 57/57 通过**（`verify_perf13_outputs.py` → ignored `perf13/independent_perf13_verification_audit.json`）：Q1 四布局 qn873==qn798 流逐项 SHA/字节；Q2 v11_formal==qn798、noindex2==notab2、v10_rgba10==qn10ref、notab2/v10仅 header flags+CRC 不同而 payload 逐字节等；Q3 v15==qn798、v0d_noest==qn10ref、v0d_est==v0d_noest；Q4 四布局 staged/replay/RowSink/chunk64/4096/65536 全部==qn798；Q5 qn798/earlycmp 144 项 SHA 匹配我们自编基线、copy799 144 项 SHA 匹配我们自编候选。
- 独立复核总量：full144 base 38,929,148、copy 38,796,880、v11_noref 39,108,167、v11_noindex2=v11_notab2=v10_rgba10 41,073,500、v10_noref 41,316,621；full119 v15 21,851,087、v0d_* 22,324,999。与 REPORT/CSV 一致。
- manifest raw SHA 审计（perf13 `manifest_audit.csv` + 我们独立比对 full144 144 项 raw SHA 与自编 manifest）通过；`rgba_full144` 144项 raw 3.13e8 B、`yuva_full119` 119项；主集均旧设计集。

### 4.3 计时数字与结论口径抽查

独立从 1,304 原始样本复算 medians/p10/p90/CV 与每轮配对比中位，结果与 `timing_summary.csv` 和 REPORT 表一致（120 组；最大 CV 26.67% 出现在单帧 `frame_rgb_photo/lz4_fast encode`，主集组 CV 多在 2%–14%）。关键结论：
- **Q1**：873/798 配对中位——I420 encode 0.8249（CI 0.761–0.856）、decode 0.9040（0.858–0.938）、YUVA decode 0.9460（0.863–0.975）；798 在 I420/YUVA 解显著更快。RGB encode 1.1223（0.986–1.166）与 RGBA decode 1.0514（0.984–1.093）等 CI 跨1，REPORT 未作“已证实回退/收益”的强结论。口径正确。
- **Q2**：formal 0x24 vs 0x04 RGBA10 速度比 0.9568（CI 0.9138–0.9935，约 4.5% 时间差）；REF17/INDEX2/表维护因子的 CI 均跨1；full144 字节 +179,019 / +2,144,352。REPORT 将稳健差异与未分辨因子分开，口径正确。
- **Q3**：est-only/noest 0.8800（CI 0.8426–0.9149，12/12轮慢）；0x15/noest 0.8251（0.7595–0.8447）；0x15/est 0.9143（0.8962–0.9462）。REPORT 明确把估长成本 vs 发射/选码/码流变化分开，未把后段当纯指令成本。口径正确。
- **Q4**：I420 replay/staged 1.0365（CI 1.0121–1.0644），YUVA replay 1.1129（CI 0.9955–1.1677）；RowSink/WholeRaw 四布局 CI 全跨1；RGB chunk64 0.8843（CI 0.8503–0.9532），YUVA chunk64 0.9657（CI 0.9165–1.0000），4/64KiB CI 跨1。REPORT 未把点估计当稳定结论。口径正确。
- **Q5**：copy799/798 0.9761（p10–p90 0.949–1.057；CI 0.960–1.004；9/12轮 base 更快）；earlycmp/798 1.0018（CI 0.979–1.030）；节省132,268B/137小7平0大。REPORT 正确写“无统计上稳固的减速/加速结论”，未宣布拷贝策略更快或更慢。口径正确。
- **Q6**：QOI RGB/RGBA 4.59×/4.64×、3.29×/3.71×；QOY I420/YUVA 8.73×/9.22×、4.37×/2.24×；LZ4 8.47×–13.67× encode、14.52×–51.70× decode；stream13 0.64×–0.98× encode、0.94×–1.41× decode；码流字节仅作上下文，未排名压缩率。主集字节/倍率与 REPORT 表一致。
- **Frame**：5 帧 9 samples×300ms，us/frame 取单 pass median；outlier_scan 显示多组 ±15% 离群、个别 frame CV~20%+；REPORT 已声明仅代表本机单帧内容，未外推。

### 4.4 公平性/限制审计结论

- **采样量**：最终 12×400ms（chunk 10×300、frame 9×300），不是历史 PLAN 的 25 samples×3 独立轮；REPORT 未声称该旧验收方案，但 12 样本配对 CI 仍偏宽，结论仅覆盖本机本环境与主集。作为限制记录（`perf13_audit_findings.csv` P08）。
- **分配口径**：C QOI Next/QOI/QOY/LZ4 每次计时调用 malloc/free 输出；stream13 预分配 workspace/输出缓冲、codec 调用期无分配。REPORT §1/§9 已明确区分，不能把 Q6 倍率当完全同分配器口径排名。QOY 的平面→2×2 原生块转换在计时外一次性准备；REPORT §2/§9 已声明，不是端到端含布局转换的比较。
- **分母/格式**：MB/s = raw 输入/恢复字节 / 时间（10^6 B/s，encode/decode 均用 raw 字节）；decode 各实现输入流字节不同，不是按输入码流吞吐；LZ4 是无 frame/checksum 的 raw block；REPORT 已说明。
- **数据范围**：时间主值仅 7–8 项旧设计主集（10.3–25.2 MB/布局），full144/full119 只用于输出审计，不是新留出；REPORT 已声明，不外推总体。
- **频率/离群**：WSL 无 cpufreq sysfs，未锁频；按轮随机交错+配对比值缓解漂移，但宿主瞬态造成离群（max/min 可达1.5–1.9×，尤其 frame/lz4）；REPORT 保留全部样本并给 bootstrap CI，未删除 min/max。
- **独立重测**：verify13 未重复计时，只做方法+原始样本+REPORT一致性审计；最终性能结论仅归 perf13。
- **非阻塞文档瑕疵（已修复并复核，不影响数字/结论）**：① 原 `results/pairwise_contrasts.md` 第三计数列表头写“b 更慢轮数”，`pair_analysis.py` 实际输出的是 `tie_rounds`（持平轮数）；perf13 已将 `pair_analysis.py` 与该 Markdown 表头改为“持平轮数”，复核确认。② 原 REPORT §0 Q2 “formal 码流小 5.51%” 分母应为 0x04 变体（实测 v10 相对 formal +5.5083%；formal 相对 v10 约小 5.22%）；perf13 已将 REPORT §0/§5、PROGRESS 改为“相对 0x04 少 2,144,352 B（5.22% vs 0x04）”，并保留表格相对 formal +5.51% 口径，复核确认。表格数值原本正确。

**审计结论**：perf13 的方法、静默窗口、原始样本计数、输入输出一致性、REPORT 数字与 Q1–Q6 结论口径均与我们的独立审计一致；两处非阻塞文档小疵已由 perf13 修复并复核，连同已披露的采样/分配/频率限制外，未发现阻塞性问题。

## 5. 交付物与复现

tracked（`research/qoi-next/round13-verify/`）：
- `REPORT.md`（本文件）、`summary.json`、`copy799_independent_148.csv`、`flags256_formal.csv`/`flags256_controls.csv`、`stream13_matrix_summary.csv`、`spec13_checks.json`、`perf13_audit_findings.csv`。
- 复核脚本：`verify_copy799.py`、`verify_copy799_edges.py`、`verify_stream13.cpp`、`verify_spec13.py`、`spec_decoder13.py`、`verify_pdf13.py`、`verify_perf13_outputs.py`、`count_lines_indep.py`、`build_stream13_manifest.py`、`run_stream13_verify*.sh`、`extract_pdf.py`、`show_pdf_snippets.py`、`debug_spec.py`。
- ignored（`bin/qoi-next-research/round13-verify/`）：全部编译物、148/694/457 实际流/日志、自编基线/候选二进制、自编798参考流 527 条、PDF 抽取 JSON、stream13 矩阵 CSV/日志、perf13 独立审计中间 JSON。

复现（在 worktree 根，WSL）：
```
python3 -B research/qoi-next/round13-verify/verify_copy799.py --candidate-dir research/qoi-next/copy799
python3 -B research/qoi-next/round13-verify/verify_copy799_edges.py
python3 -B research/qoi-next/round13-verify/build_stream13_manifest.py
bash research/qoi-next/round13-verify/run_stream13_verify_pri.sh   # RGBA→I420；RGB 可单独跑
python3 -B research/qoi-next/round13-verify/verify_spec13.py
# Windows bundled Python（pypdf）:
python -X utf8 -B research/qoi-next/round13-verify/verify_pdf13.py
python3 -B research/qoi-next/round13-verify/verify_perf13_outputs.py
```

未发现需阻塞交付的问题；未完成项/限制见 §0 摘要与 §2.4/§3.4/§4 末尾。
