# verify14 REPORT：第十四轮八布局 799 参考、规范、新素材与 perf14 最终审计

- 任务：Timeline `tree-8b8163e81cc6c6a2` / `tasks=verify14` / 共享 `task-81`；工作树 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`，基线提交 `c339740`。
- 写入范围：仅 `research/qoi-next/round14-verify/` 与 ignored `bin/qoi-next-research/build-verify14/`、`bin/qoi-next-research/round14-verify/`。未修改任何实现者目录/旧 tracked 文件，未 stage/commit。
- 口径：所有“实测/通过数/字节/SHA/计行/页数”是本 agent 实际运行或读取的结果；实现者测试/结论仅作被审对象或交叉参照，**不当作独立证据**。perf14 计时结果只做方法、输出 SHA、口径与数字复算审计，**不冒充独立计时**。
- 当前状态（2026-12-29 01:55）：**全部完成**。c99ref14/规范/flags/负向/分配失败 独立证据；perf14 验证阶段 + Window A/B 14 套件 1300 样本最终审计（数据/输出 89/89 checks，REPORT 文字与哈希 74/74 checks，均为独立复算，非独立计时）；newdata14 独立复核（源/raw/隔离/回环 239/239 + REPORT/汇总/工具哈希 13/13）。

## 1. 结论摘要

1. **c99ref14 八布局 799 计行独立确认。** 候选 `research/qoi-next/c99ref14/qoi_next.h` 35,892 B，SHA-256 `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f`；独立计行脚本结果为 **799 counted / 848 physical**，模块 api / bit+crc / RGB+RGBA / planar / container = **35/62/274/305/123**（总 799），预算 800 余 1。去注释后的非空代码行与 `bin/qoi-next-research/review-rate13/proto/qoi_next.h`（SHA `c514d01a…92f5`，35,847 B，799 counted/847 physical）**逐行相同**；候选相对该源仅头注释文字变化。`c99ref12`（SHA `d8d2a977…84f0`）为旧四布局基线。证据：[census.json](results/census.json)。
2. **旧四布局 646 条真实素材全量回归独立通过。** RGB 59、RGBA 148、I420 306、video 14、YUVA420P 119，合计 **646/646**；每条均比较候选编码与参考编码逐字节一致、候选/参考双向解码回原 raw、记录 SHA/字节/payload_bits/旧流迁移（RGB）等，0 失败。证据：[old_summary_full.json](results/old_summary_full.json)、各 `old_*_full.{json,csv}`。
3. **新四布局与八布局语法独立覆盖。** 独立 Python 规范解码器（由 spec14 文本重写）对候选编码的 **8 profile × 136 用例 = 1088/1088** 逐字节回环通过；新四布局实际素材派生独立子集 **21/21**（含小图独立 Python 解码 8 条）；另对 I444/I422 各 2 条实际派生流（r8screen03/r8screen06）补做 Python 独立解码 **4/4** 通过；规范 15 条完整示例 **15/15**。证据：[crosscheck_my.json](results/crosscheck_my.json)、[derived_subset.json](results/derived_subset.json)、[derived_pydecode_extra.json](results/derived_pydecode_extra.json)、[examples_verify.json](results/examples_verify.json)。
4. **flags 精确集合与旧实现拒绝独立确认。** 候选 `parse_header` 在 256 个 flags 中**精确接受 8 个**（`00,01,15,24,41,55,81,95`），其余 248 个全部 `ERR_FLAGS`；header-only `decode` 对 8 个接受值报 `ERR_TRUNCATED(9)`、对 248 个拒绝值报 `ERR_FLAGS(4)` 且 `d` 清零/`out=NULL`。`c99ref12` 与 `copy799` 各精确接受旧 4 个（00,01,15,24），对包括新四值（41,55,81,95）在内的 252 值报 `ERR_FLAGS(4)`。候选编码器对 format/flags 矩阵只接受各 profile 合法组合；旧四实现 format≥4 全部 `ERR_FLAGS`。证据：[flags_independent.json](results/flags_independent.json)、[myflags.c](tools/myflags.c)。
5. **错误顺序/负向/分配失败独立覆盖。** `myneg` **3675 checks / 0 fails**（flags 256、legacy/magic、ULEB、encode 参数、8 profile 合成回环、示例流逐前缀截断/CRC 翻转/padding/trailing、COPY_UP 策略与 256 flush、crafted 语法错误含 Rice q>255/u>255、INDEX2 bucket mismatch）；`myorder` **91/91**（NULL 不写语义、len<4 截断优先、legacy/magic、flags 先于 ULEB、ULEB 向量、零载荷 LIMIT、out_format 先于长度、padding 先于 CRC、trailing 先于 CRC 等）；`myalloc` **11/11**（`--wrap=malloc/realloc` 注入：编码 6 个 realloc 失败点、解码输出 malloc 失败点均 `ERR_CAPACITY`，失败时 d 清零/out NULL）。证据：[myneg.c](tools/myneg.c)、[myorder.c](tools/myorder.c)、[myalloc.c](tools/myalloc.c) 与对应 stdout。
6. **规范发现并复核修正一处真实缺陷。** 上一版 `qnc2-spec14/QNC2-spec.md` §6 表 `RGBA32_1x1_INDEX0` 的完整 hex 缺 1 个 `00`（表 12 B：`51 4E 43 32 24 01 01 00 90 DC 59 0E`；实际 13 B：`51 4E 43 32 24 01 01 00 00 90 DC 59 0E`，且与自身 P=2/L=7/total=13 列矛盾）。已报告 lead 并由 ref14 修正重建；本 agent 复核新产物：MD 29,398 B SHA `13bb1a9b…98e41`，HTML 41,801 B SHA `8894b3d7…a0df`，PDF **2 页 A4** 873,194 B SHA `ce2e0cd9…ae650`；**11/11** §6 表 hex 与 `examples.json` 一致、**15/15** 示例解码、**460/460** code span 可见、标题/章节引用全部可解、8-profile 表精确、Alpha 未冻结表述存在；独立校验 `passed=true`。证据：[spec_validation.json](results/spec_validation.json)、[check_spec.py](tools/check_spec.py)。
7. **perf14 最终审计通过（不冒充独立计时）。** 14 套件（Window A strat 8 + Window B full_refs_alpha 6）、**1300** 样本（924+376），全部 `cpu=6`、`hw_ok=1`；本 agent 独立复算全部样本统计、432 行配对比值（含同种子 bootstrap 95% CI）、220 行 timing summary、45 行 byte_summary、gap8_summary、verify_items 5,288 行、输出哈希与跨解码等，**89/89 数据审计 checks** 通过；REPORT 文字/哈希 **74/74** 通过（含文件 SHA、无占位、CI 顺序、关键数字与单位/分母）。关键实测（均经独立复算）：工程 `qn_pruned/qn_base` public 配对中位比值 strat enc/dec = RGB 1.167/1.654、RGBA 1.152/1.394、I420 1.512/1.565、YUVA 1.902/1.669；full = RGB 1.152/1.698、I420 1.710/1.554、YUVA 1.966/1.407（dec CI 0.964–2.253）、RGBA 1.090/1.371（enc CI 0.968–1.282 不显著）；gap8 剪枝 `qn_pruned/qn_common` 仅 strat YUVA encode 1.409×（CI 1.286–1.446，7/7）；copy799 字节 RGBA full144 0.339766% / full148 0.329980% / main7 1.238554%，full RGBA encode `qn_copy799_orig/qn798` 1.002×（CI 0.950–1.135），`qn_merged/qn798` enc 1.016× / dec 1.030×；gap8 相对 nogap 字节节省 full119 2.122786%（473,912 B）/ main7 4.700617%；QOY `qoy_core/qoy_e2e` strat public enc/dec I420 1.162/1.335、YUVA 1.406/1.710，完整集 `qoy_e2e/qn_pruned` I420 5.705/5.245、YUVA 4.497/3.409；仍慢于 QOI 2.92–4.34×、LZ4 6.18–22.22×；指令/周期下降（如 I420 full qn_pruned encode 114.55 instr/B、64.06 cyc/B）；全部 1300 hw_ok=1。数据层无发现；REPORT 初次审计发现的两处四舍五入差异（CI 上限 1.447→1.446、QOY I420 enc 1.163→1.162）及此前 §7 CI 笔误 1.950→0.950 已由 perf14 仅改文字，最终 REPORT SHA `620861cf…3e5a1`（35,066 B，252 行）复核通过。**未独立重跑计时；绝对吞吐与 CI 结论仍以 perf14 实测为准。**
8. **newdata14 独立复核通过。** 8 项 r14n00..r14n07（Commons 自然实拍抠图）；本 agent 独立验证 8 源 PNG/alpha/隐藏 RGB、32/32 raw 从源字节重算、旧集/旧族隔离 0 命中、独立 `myref_cand` 重编 RGBA0x24 30,057,193 B 与 YUVA0x15 13,168,203 B 及 8+8 回环/字节/SHA、QOI/QOY 流文件哈希完整性；合计 **239/239 + 13/13 checks**。RGBA24 vs QOI 省 13.2356%（8/8 胜）、YUVA15 vs QOY4 省 11.7967%（8/8 胜）、QOY3 14,498,448 B；详见 §7。

## 2. 独立方法与限制

- 工具均在 `research/qoi-next/round14-verify/tools/`，编译物/大临时文件只写 ignored `bin/qoi-next-research/build-verify14/`；候选头只读 include。
- 独立 Python 解码器 `spec_decoder.py` 依据 spec14 文本重写（未调用候选 C 解码器）。其与候选编码 1088 用例交叉一致只证明“候选编码器输出符合该独立解码器所理解的规范”；旧四布局另有与 `c99ref12`/`copy799` 的字节级全量一致。
- 未做随机 fuzz；逐前缀截断覆盖示例流及合成代表流；未对全部真实素材跑独立 Python 解码（实际素材派生新四仅 25 条：21 子集 + 4 补测，见下），也未独立重跑实现者的 646 条派生集。
- perf14 计时审计不重新计时，不比较绝对吞吐；只重算其样本统计/比值/字节/哈希并检查方法与口径。

## 3. c99ref14 与 799/来源/布局

### 3.1 计行与来源

- 独立计行脚本 `tools/census.py`：C 注释剥离（行注释/块注释/字符串处理）后，任一非空白物理行计 1；候选与 review13 proto 的代码行列表逐行相同；结果见上。候选来源 `PROVENANCE.json` 记录源 SHA（review13/proto `c514d01a…92f5`、copy799 `5dbf37e7…1eb94`、geom13 `865ce954…fab9`、c99ref12 `d8d2a977…84f0`）；本 agent 只独立确认了候选↔proto 的代码相同与 SHA，未重复验证补丁应用过程。
- 候选 SHA 在 ref14 本轮补测（failalloc/decode_flags）后**未变**（仍 `fb08f733…917f`），799 计行与既有行为证据继续有效。

### 3.2 旧四布局 646 条全量回归（本 agent 实际执行）

| 套件 | 条目 | 结果 | 关键检查 | 证据 |
|---|---:|---|---|---|
| RGB24 | 59 | 59/59 | 候选编码=c99ref12；旧 QNRG 流 meta/SHA 与迁移后逐字节=candidate；候选/参考双向解码 | old_rgb_full.{json,csv} |
| RGBA32 | 148 | 148/148 | raw SHA、copy799 记录 SHA/字节、候选=copy799、双向解码 | old_rgba_full.{json,csv} |
| I420 | 306 | 306/306 | 候选=c99ref12、双向解码、raw 尺寸 | old_i420_full.{json,csv} |
| video(I420) | 14 | 14/14 | 候选=c99ref12、双向解码、payload bits 记录 | old_video_full.{json,csv} |
| YUVA420P | 119 | 119/119 | 候选=c99ref12、raw/stream SHA 与 total_bytes 记录、双向解码 | old_yuva_full.{json,csv} |

- 运行器 `tools/run_old.py` 使用本 agent 编译的 `myref_cand`（c99ref14）、`myref_c12`（c99ref12）、`myref_copy799`（copy799），均已用各自 `flags` 扫描确认身份（8/4/4 接受集）。
- 原 raw 文件未复制；临时输出在 ignored 并在每项后删除。

### 3.3 新四布局/八布局独立覆盖

- `tools/crosscheck_my.py`：8 profile × 17 尺寸 × 8 图案（zero/fill/rows/grad/few/rand/smallrand/rowrep）= 1088；候选编码→独立 Python 解码→raw/format/dims/flags/rawlen 全等，**1088/1088**。
- `tools/run_derived_subset.py` + `tools/myderive.c`：从实际 RGB/RGBA/I420/YUVA420P raw 用独立确定性变换派生 I444/YUVA444P/I422/YUVA422P，共 **21/21** 通过（header/flags/CRC/长度、候选 C 往返；小图 8 条另有独立 Python 解码）。
- `tools/derived_decode_extra.py`：r8screen03/r8screen06 的 I444(0x81) 与 I422(0x41) 各 2 条，候选编码→独立 Python 解码 **4/4**，payload bits 分别为 760,301 / 4,413,552（I444）与 751,521 / 2,379,532（I422），流 SHA 与 21 子集/实现者记录可对应。
- 规范 15 例完整流独立解码 **15/15**（含 11 表内 + 4 仅 examples.json 的旧布局逐 bit 例）。

## 4. flags、错误顺序、负向与分配失败

### 4.1 flags8 精确接受与旧四实现

- 独立探针 `tools/myflags.c` 分别以三头编译，`header`/`decode_hdr`/`encode_matrix` 三个模式结果见 [flags_independent.json](results/flags_independent.json)。
- 候选：256 中接受 8 值，format 映射 `00→0,01→2,15→3,24→1,41→4,55→5,81→6,95→7`，header_size=7（1×1 头），`d.flags=1` 仅 0x15/0x55/0x95；其余 248 全 `ERR_FLAGS`。
- `c99ref12` 与 `copy799`：各精确接受旧 4 值（00,01,15,24），新四值 41/55/81/95 与其他值全部 `ERR_FLAGS(4)`；编码 format≥4 全部 `ERR_FLAGS`。
- **ERR_UNSUPPORTED vs ERR_FLAGS 规范解释（独立核对文本）**：spec14 §1 明确“完整参考 C99 对非八值一律 ERR_FLAGS；ERR_UNSUPPORTED 为部分实现保留（只实现八个正式 profile 的子集时，可对已知合法但未实现的 profile 返回它）”。因此：旧四 C99 快照对新四值报 `ERR_FLAGS` 是**历史快照查表早于新四布局正式化**的行为，不构成符合 spec14 的部分实现分类；若当前实现只做八正式 profile 的子集，则应对已正式化但未实现的 profile 报 `ERR_UNSUPPORTED`，对 248 个非正式值报 `ERR_FLAGS`。候选为完整八布局参考，**从不返回 ERR_UNSUPPORTED**（源码 grep 仅 enum 保留）。本 agent 未发现目前仓库中有按 spec14 八值完整表实现子集并返回 ERR_UNSUPPORTED 的 C99 快照（stream13 等为旧正式集时期的原型，表未同步），故只做上述行为与规范文本核对，不宣称已验证一个当前 `ERR_UNSUPPORTED` 部分实现。

### 4.2 独立负向/顺序/分配测试

- `myneg.c`（c99ref14，`-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror`）：**3675 checks / 0 fails**。涵盖：flags 256 精确集与 header_size/format/flags；legacy magic 7 个；magic/短头/NULL；ULEB 10 向量；encode 参数与 format/flags/尺寸/raw 上限；8 profile × 13 尺寸 × 5 图案往返 + header/CRC/out_format；8 条示例流每个 CRC 字节翻转→CRC、padding 位、trailing 重算 CRC、**每个前缀**截断非 OK、trailing 不重算 CRC 非 OK；含 crafted COPY y=0→PREFIX、RGB INDEX EMPTY→GRAMMAR、REF17 非法→GRAMMAR、RGBA INDEX2 未写/桶不匹配→GRAMMAR、0xF0→GRAMMAR、INDEX0 合法；row_bytes=49152 接受/49156 拒绝；flags7 首行 UP→PREFIX、inner15→GRAMMAR、tag14 u<4→GRAMMAR；Rice q=256 / u=256→ERR_BITS；YUVA gap8 首行 pred=1→PREFIX、合法 LEFT、u=0→GRAMMAR、RUN 越界→RUN、gamma k17→RUN；COPY_UP 1/2/3 组与 4 组 RUN 逐字节期望、256 组 flush 流可解码；`flush_2056.qnc2`/`flush_2064.qnc2` 落盘 ignored。
- `myorder.c`：**91/91**。新增覆盖：三参数 NULL 时 `ERR_ARG` 且不写 `d`/`out_pixels`；0..3 字节截断恒 `ERR_TRUNCATED`；len=4 的 legacy/magic/truncated 顺序；len=5 的 legacy/magic/flags/truncated；非法 flags 先于非法 ULEB 报 `ERR_FLAGS`；ULEB 非最短→GRAMMAR、零→DIMENSIONS、65537/4B/raw>0xFFFFFFFF→LIMIT、65536 合法；8 个合法 flags 的 header-only→TRUNCATED、len=L+4(零 payload)→LIMIT、out_format 不符在长度检查前→ARG；有效流 CRC 逐字节翻转→CRC；**padding 错+CRC 错→PADDING**；**trailing+坏 CRC→TRAILING**；trailing 重算 CRC→TRAILING；截断 payload→TRUNCATED；非法 flag 变异→FLAGS。
- `myalloc.c`（`-Wl,--wrap=malloc -Wl,--wrap=realloc`）：**11/11**。64×64 RGBA 编码基准 6 次 realloc；对第 0..5 次逐点注入失败均返回 `ERR_CAPACITY` 且不成功输出；正常无失败回环；解码输出 malloc 注入失败返回 `ERR_CAPACITY`、`out=NULL`、`d` 全零；无失败解码回环。注：该探针只覆盖单次解码 malloc（header 内解码仅输出分配一次）；未覆盖 huge/越界分配。

## 5. 规范 14 独立复核

### 5.1 发现缺陷与修复复验

- 初版（MD 29,276 B / PDF `d49b6e3e…15088`）独立检查发现 §6 `RGBA32_1x1_INDEX0` 表 hex 缺 `00`：表为 12 B，`examples.json` 与实际流 13 B，且与列 P=2、L=7、total=13 自身矛盾；PDF 同样带错。其余初版“失败项”均为检查器假阴性：3 个 heading 因 Markdown 反引号、3 个 code span 因表格转义 `\|`、4 个旧布局示例按设计只在 `examples.json`/`check_examples.py` 而不入 §6 表。已向 lead 报告，ref14 修正并重建。
- 修正后新产物本 agent 独立复核（使用更新后的 `tools/check_spec.py`，兼容 code span 转义、去 Markdown 反引号、按 §1 区域抓 8-profile 表、表内 hex 与 examples.json 对照、章节引用解析；页数用 pypdf/PyMuPDF/原始 `/Count`）：**全部通过，`passed=true`**。

### 5.2 新规范成品实测

| 项 | 结果 |
|---|---|
| MD | 29,398 B，SHA-256 `13bb1a9bab486f51b7c2eefc40045b04fe24a52b67d788d159fec26f45598e41` |
| HTML | 41,801 B，SHA-256 `8894b3d760714e96bc7b488e46f6fa2f6d28ca8a6dc35491bde4572ea599a0df` |
| PDF | 873,194 B，SHA-256 `ce2e0cd9ab247dbeb8a6bcbe98b55da91fe961e8e5c09306d0cd65c80adae650` |
| BUILD_INFO | SHA-256 `190eae4d2237112d12d725aed6ca5da2e9194b9c1f14dee2b73762429c9ac498`（MD/HTML/PDF 字节与哈希、2 页一致） |
| 页数/尺寸 | pypdf 2、PyMuPDF 2、原始 `/Count` = [2]；两页 594.96×841.92 pt（A4） |
| 边界 | 所有文本块在页面内；max text y=823.462 pt，min bottom margin=18.458 pt |
| code span | 460/460 在 MuPDF 与 pypdf 抽取文本（去空白归一化）可找到 |
| 示例 | `examples.json` 15 条独立解码 15/15；§6 表 **11/11** hex 与 JSON 逐字节相同且在两种 PDF 抽取中可见；INDEX0 为 13 B 含 `00 00` |
| 交叉引用 | 标题 1/2/3/3.1/3.2/3.3/3.4/4/5/6 存在；正文 §1/2/3/4/5/3.1/3.3/3.4 引用全部可解 |
| 公式/口径 | 13 条关键公式在 MuPDF/pypdf 可见；§1 八 profile 表精确 8 值；`799 计行`、`L+P+4`、`2WH+2cwH`、`WH+2cwH` 等存在 |
| Alpha 状态 | 状态段含“最终 Alpha 载荷尚未作产品冻结”表述（独立布尔 true） |
| 渲染 | 150 dpi 两页 1240×1754 PNG 在 ignored `build-verify14/render/`；页哈希见 [spec_validation.json](results/spec_validation.json) |

- 残余事实（非缺陷，需 lead 决定是否接受）：为压入 2 页，正文/表格字体很小（evidence spans 5.0–7.84 pt）；PDF 二进制含生成时间戳，重建会使 PDF SHA 变化；4 个旧布局逐 bit 示例不入 §6 表，只在 `examples.json`/`check_examples.py` 中验证（规范正文已写明）。
- 规范与实现的交叉核对（本轮范围）：8 profile/flags/几何/raw 长度与候选 flags 扫描一致；§3.4 的 COPY_UP 1/2/3 组/4 组 RUN 示例逐字节匹配候选（myneg）；§5 gap8 首行合法 LEFT 与错误分类由 myneg/myorder/crosscheck 覆盖；I422/I444 奇数宽高由 crosscheck_my 8 尺寸含奇数覆盖；`Alpha` 全分辨率最后平面由候选/独立解码器几何一致。

## 6. perf14 审计（预审 + 最终完成）

### 6.1 已完成的预审

- 构建材料：`results/build_info.json` 中 **23/23** 文件/哈希与磁盘一致（reference headers、probe headers、plugins、driver）；见 [perf14_buildinfo_hash_check.json](results/perf14_buildinfo_hash_check.json)。
- 独立重编：用 perf14 同编译 flags（`gcc -O2 -std=c99 -Wall -Wextra -Wshadow -Werror -fPIC -shared`，无 `-march=native`/SIMD）从 `c99ref14/qoi_next.h` 与 `review-rate13/proto/qoi_next.h` 重编 `qn_merged` 插件均得到 `5c75030b69962ad0c1f3dbf4512e0262313308079935f6504b180851378fe686`，与 perf14 插件一致；`qn_copy799_orig`=`2b5b24e9…0d9c`、`qn798`=`4b3ec15c…f9f9` 重编一致。
- 预期输出：`expected_full.json` 有 RGBA 148 / YUVA 119 / I420 320 / RGB 59 共 646 组；与本 agent `old_*_full.json` 独立回归逐项一致（字节与 SHA，0 不匹配）；RGBA 的 `798_*` 另用独立重编 `myref_c12` 重新编码 148/148 全部一致（[perf14_expected_rgba798_recheck.json](results/perf14_expected_rgba798_recheck.json)）。RGBA full148 含 r12n00..03 共 4 新项，full144 为其 144 子集（分析脚本的视图口径正确）。
- 上游已知流：`bear.json` 的 RGBA copy799 242,357 B / SHA `7bac0aa0…164e`、YUVA 262,061 B / SHA `f827320f…4e92` 由独立编码复算一致（RGBA 用 c99ref12 为 245,266 B，符合 copy799 只改 RGBA 的预期）。
- copy799 字节节省预计算（来自已独立核对的 expected 646 组的 798/copy799 字段）：RGBA full144 132,268 B（0.33976598%）、main7 4,078 B（1.23855370%）、full148 133,263 B（0.32997968%）；YUVA full119 两者皆 21,851,087 B（节省 0）；I420 320 皆 618,922,107 B；RGB 59 皆 373,122,995 B。与用户 review-rate13 线索 full144≈0.340%、main7≈1.239%、YUVA full119 字节数一致。
- 方法与口径审阅：`perf_driver.cpp` 单线程绑核 CPU 6；`MB/s = passes*raw_total*1000/elapsed_ns`（raw 字节/秒/1e6）；每 job 先 warmup 再与同轮 job 随机交错；`--hw-counters` 通过 `perf_event_open` 用户态 instructions/cycles（exclude_kernel=1, exclude_hv=1），失败 `hw_ok=0` 会被分析过滤；`--no-verify` 只用于最终计时，输出正确性/哈希由 `run_verify.py` 独立阶段核对；`analyze.py` 的 QOY `layout_mbps` 与 instr/cycles per layout byte 用 native 布局字节（`qoy_native_bytes` 与插件 `p14_planar_to_native` 的 6/10 B per 2×2 块一致）；三层套件（strat/full/ref）与 full144/main7 子集口径、QOY core(计时外 prepare)→e2e(转换在计时内) 均在脚本中明确。`run_final.py` 只允许在 lead GO 后手动运行（脚本不自动触发）。
- 待最终审计项：`final_runs.json`、`results/raw_samples/*.csv`、`results/stream_sizes/*.csv`、`verify_items.csv`、`verification_summary.json`、`cross_decode_798.json`、`gap8_counters.csv/summary`、`timing_summary.json`、`pairwise.json`、`byte_summary.json`、`metrics.json`、`environment.*`、`derived_tables.md`、`REPORT.md`。本 agent 已备好独立复算器 `tools/audit_perf14_final.py`（重算所有样本统计/配对 bootstrap/字节视图/哈希一致性，不重跑计时）。

### 6.1a 已完成落盘的验证阶段审计（2026-12-29 00:37，仍非最终计时）

- `verify_items.csv` **5,288 行** = 10 组 × `qn_base,qn_common,qn_pruned,qn_count,qn_nogap,qn_copy799_orig,qn_merged,qn798` 8 标签；组条目数精确（RGBA148/YUVA119/I420 320/RGB59/new4 各 4/bear 各 1）。本 agent 逐行独立核对：`qn_common,qn_pruned,qn_count,qn_copy799_orig,qn_merged` 与 `qn_base` 字节+SHA 全等；`qn_nogap` 对非 YUVA 与 base 全等、对 YUVA 每项 ≥ base；`qn798` 对非 RGBA 与 base 全等；对 expected_full 有记录的条目，`qn798`=798 记录、`qn_base`/`qn_copy799_orig`/`qn_merged`/`qn_common`/`qn_pruned`/`qn_count`=copy799 记录，**0 不匹配**；`verification_summary.json` failures=[]、各组 stream_bytes 与 verify_items 汇总一致；expected_checks：RGBA 798 [148,148]/copy799 [148,148]、YUVA 119/119、I420 320/320、RGB 59/59（new4_rgba 另 4/4）。审计脚本：[audit_perf14_final.py](tools/audit_perf14_final.py) 当前 8/8 checks 通过（最终阶段项待后补）。
- 独立字节复算（[perf14_verify_bytes_preaudit.json](results/perf14_verify_bytes_preaudit.json)）：RGBA full144 copy799 vs 798 **0.339766%**（38,929,148→38,796,880）、main7 **1.238554%**、full148 0.329980%、new4_rgba 0.068335%、bear_rgba 1.186059%；YUVA full119 gap8 vs nogap **2.122786%**（22,324,999→21,851,087，省 473,912 B）、main7 **4.700617%**（385,226→367,118，省 18,108 B）、new4_yuva 0.747312%、bear_yuva 6.613237%；YUVA copy799 与 798 字节相同；I420/RGB copy799=same；I420 gap8 增量 0。与用户 review-rate13 线索 0.340%/1.239%/2.123%/4.701% 一致（按 no-gap 基线定义）。**口径提醒**：`verification_summary.json` 原先 `nogap_delta_pct` 曾以 base 为分母（2.168826%），本 agent 向 perf14/lead 指出后已改为并列 `nogap_excess_vs_base_pct`（2.168826%）与 `gap8_saved_vs_nogap_pct`（2.122786%）；最终引用应使用后者/analyze 的 `saved_pct`。
- `gap8_counters.csv` 独立汇总（[perf14_gap8_preaudit.json](results/perf14_gap8_preaudit.json)）：yuva_full119 blocks 4,213,029、left_checks=4,213,029、up_checks=4,211,744、checks 8,424,773、skips 6,366,363（75.567%）、gap8_emits 454,439；left/up 各自 checks=skips+evals 分区成立；new4_yuva blocks 107,693、skips 192,349/215,294（89.342%）、emits 5,621；bear_yuva blocks 42,630、skips 18,886/85,260（22.151%）、emits 22,005。计数构建 `qn_count` 输出与 base 全等，故计数对应同一码流。
- `cross_decode_798.json`：10 组全部通过；yuva 组 `qn_base` 与 `qn_nogap` 双标签、其余组 `qn_base` 标签逐项由 c99ref12 公共 API 解码回原 raw，failures=[]；各标签 ok=items。另本 agent 对 10 组各抽 `qn_base/qn798/qn_nogap/qn_merged` 共 **40 个 dump 流**重算 SHA/字节，全部与 verify_items.csv 一致（[perf14_dump_spotcheck.json](results/perf14_dump_spotcheck.json)）。
- `timing_sets_verify.json`：4 个 strat 计时集 × 各插件（QNC/QOI/QOY/LZ4）共 23 行，public 与 prealloc 均 own_ok=1、failures=[]；`qoy_channel_check.json`：failures=[]，I420 `channels=3`/每 2×2 块 6 B、YUVA `channels=4`/每块 10 B；`qoy_core` prepared 与 native 块公式 25/25（i420）与 32/32（yuva）一致、`qoy_e2e` prepared=planar raw 25/25 与 32/32；i420 strat 有 5 个奇数维度项、native 额外最多 2,058 B（说明 layout_mbps/instr per layout byte 必须用 `qoy_native_bytes` 口径，与分析脚本一致）；`upstream_known_check` 11 行 match=1。以上均由本 agent 读取 perf14 tracked 结果核对（[audit_perf14_final.py](tools/audit_perf14_final.py) 当前 15/15 checks 通过；最终计时项待后补）。
- lead 已通知 Window A 静默计时开始约 15 分钟；本 agent 已停止/不启动重 CPU 任务（仅轻量文档/审计准备），等 Window A/B 完成与 perf14 最终产物落盘后审计。

### 6.2 最终审计（14 套件/1300 样本；数据 89/89 + REPORT/claims 74/74）

**证据**：`research/qoi-next/round14-verify/results/perf14_final_audit.json`（脚本 `tools/audit_perf14_final.py`）、`results/perf14_report_claims_audit.json`（脚本 `tools/audit_perf14_report_claims.py`）、`results/perf14_windowA_preaudit.json`（脚本 `tools/preaudit_perf14_runs.py`）。两套脚本只读取/复算 perf14 产物与 raw samples，未重跑计时。

- **范围与完整性**：`final_runs.json` 含 14 套件 = Window A strat 8（4 布局 × 主集/参考集）+ Window B full_refs_alpha 6（rgba_full/yuva_full/rgb_full/i420_full + ref_rgba_full/ref_yuva_full）；raw_samples 共 1300 样本（924 + 376），逐套件行数 = 插件数×mode 数×op 数×samples，round 完整、每轮 order 为 0..jobs−1 的置换，每条 `passes≥1`、`total_bytes=passes×raw_bytes_per_pass`、`mbps=total_bytes*1000/elapsed_ns`（容差 1e-6 rel，0 异常）；全部 `format/seed/target_ms/warmup_ms/cpu` 与配置一致，**全部 cpu=6、hw_ok=1（1300/1300）**。suite elapsed 合计：Window A **927.65 s**、Window B **2637.32 s**（总计 3564.97 s ≈ 59m25s）；final_runs wall 时间 00:39:25–00:55:00 与 01:01:37–01:45:35 与 quiet 日志一致。
- **quiet 日志**：before/after 均记录 1 秒逐 CPU busy 0–1%（Window A）/0–4%（Window B 结束时空闲噪声）、loadavg 0.20–1.10；无其他重进程。Window B before 快照仍列 python3 进程生命周期均值 43.1%（before→after 降为 0.0），逐 CPU 1 秒采样为 0%（cpu13 1%），与 perf14 编排/分析进程收尾一致；本 agent 不据此声称绝对静默，只按日志事实记录。
- **timing_summary 复算**：220 行（全部 suite×label×mode×op）；本 agent 由 raw samples 独立重算 n/median/p10/p90/min/max/mean/stdev/CV%、layout_mbps（仅 qoy_core 用 `qoy_native_bytes` 布局字节，其余 raw）、stream_over_raw_pct、instr/B、cycles/B（按 passes×layout_bytes 归一；hw_ok=1 样本）、hw_samples，与 `timing_summary.json` 全部一致（0 mismatch）。QOY 布局字节公式与 `qoy_channel_check.json`：I420 channels=3 / 6 B per 2×2 块、YUVA channels=4 / 10 B per 2×2 块；`qoy_core` prepared=native 25/25、32/32，`qoy_e2e` prepared=planar raw 25/25、32/32；i420_strat 5/25 项奇尺寸有对齐填充（max 2,058 B），因此同时报告 raw 与 layout 口径正确。
- **pairwise 复算**：432 行全部由同轮样本独立重算 ratio 中位/p10/p90、95% bootstrap CI（10,000 次、同 SHA 种子）、A/B/tie 轮数、A/B 中位 MB/s，与 `pairwise.json` 全部一致；CI 全为 low≤high。REPORT 引用的关键比值/CI/胜负均与复算一致（见 §1 第 7 条；含修复后 1.446 与 1.162）。
- **输出 SHA/正确性**：5,288 行 verify_items 独立核对通过（8 标签 × 10 组 × 661 项）：`qn_common/qn_pruned/qn_count/qn_copy799_orig/qn_merged` 与 qn_base 字节+SHA 相等；qn_nogap 非 YUVA 相等、YUVA 逐项 ≥ base；qn798 非 RGBA 与 base 相等；expected 798/copy799（RGBA 148、YUVA 119、I420 320、RGB 59）逐项一致（0 不匹配）；`verification_summary.json` failures=[]、expected_checks 148/148、119/119、320/320、59/59；`cross_decode_798.json` 10 组全部成功（YUVA 另含 nogap），failures=[]；40 个 dump 流抽核 SHA/字节一致；`timing_sets_verify.json` 23 行 public+prealloc 全 OK；`qoy_channel_check.json`/`upstream_known_check.json` failures=[]；build_info 23/23 哈希一致、独立重编 qn_merged/qn_copy799_orig/qn798 哈希一致。
- **字节口径/关键节省**：独立复算 `byte_summary.json` 45 行全部一致（含 baseline-relative saved_pct，baseline=nogap 用于 gap8；copy799 baseline=798）：RGBA copy799 full144 **132,268 B / 0.339766%**、full148 **133,263 B / 0.329980%**、main7 **4,078 B / 1.238554%**、bear_rgba 2,909 B / 1.186059%；YUVA gap8_vs_nogap full119 **473,912 B / 2.122786%**（22,324,999→21,851,087）、main7 **18,108 B / 4.700617%**（385,226→367,118）、new4_yuva 0.747312%、bear_yuva 6.613237%；I420/RGB copy799 与 798 字节相同（0），I420 gap8 增量 0。`verification_summary.json` 已把 `nogap_excess_vs_base_pct`（2.168826%，分母 base）与 `gap8_saved_vs_nogap_pct`（2.122786%，分母 nogap）分开，不再有歧义字段；REPORT/byte_summary 全部采用 baseline-relative 定义。
- **gap8 计数**：由 `gap8_counters.csv`（124 行，仅 counting build qn_count、不参与计时）独立汇总：yuva_full119 blocks 4,213,029、checks 8,424,773、skips 6,366,363（75.567%）、gap8_emits 454,439；left/up 各自 checks=skips+evals 分区成立；`gap8_summary.csv/json` 3 组数值一致；qn_count 输出与 base 字节+SHA 相等（计数对应同一码流）。
- **关键结论复核（数据支持，不重计时）**：(a) 工程优化（宽读/CRC 表/Rice 展开/gap8 剪枝）在 strat 与 full 上方向为显著或大多数配对正收益，但 RGBA full encode 与 YUVA full decode 的 CI 跨 1/部分轮次，REPORT 已正确标为不显著/5 中 4；fan-out 完整集绝对吞吐低于 strat，REPORT 已用完整集作绝对性能结论。(b) gap8 压缩收益 2.122786%，剪枝相对 common 的 encode 收益仅在 strat 可分离（1.409×），full 因 lead 决定去掉 qn_common 不能分离剪枝；REPORT 已披露。(c) copy799 字节收益 0.33%–1.24%，RGBA full encode `qn_copy799_orig/qn798` 1.002×（CI 0.950–1.135）无显著回退；merged/qn798 在 I420/YUVA decode 1.28–1.34×，但 I420 strat encode 0.973×（CI 0.928–0.993）、YUVA full encode 0.937×（CI 0.931–1.045）提示布局相关代价；REPORT 按布局区分结论，未建议回退合并。(d) QOY 必须区分 core（计时外 prepare、返回 native）与 e2e（转换在计时内）：strat core/e2e 1.162–1.710×；完整集只测 e2e，`qoy_e2e/qn_pruned` I420 5.705/5.245×、YUVA 4.497/3.409×；I420=3、YUVA=4 通道与奇数尺寸填充口径已核实。(e) 仍落后上游：full `qoi_c/qn_pruned` RGB 4.341/2.924×、RGBA 4.067/3.106×；`lz4_fast/qn_pruned` 6.18–9.73× encode / 13.57–22.22× decode；QOY e2e 3.41–5.71×；指令/周期表（如 RGBA full qn_base→qn_pruned encode 51.06→43.09 instr/B、30.37→26.96 cyc/B；I420 full encode 205.98→114.55、103.09→64.06）与报告数字逐项一致。(f) prealloc/public 对比在本轮不是纯 allocator 实验（entry/writer/workspace 路径同时变化），REPORT 已说明，不把预分配宣称为一致加速。
- **REPORT 复核**：最终 `REPORT.md` 35,066 B / 252 行，SHA-256 `620861cf83aa7f04c3fff2a1db6ab4688fd7bd0a50bae16d7c1cc3315233e5a1`；无占位符；REPORT/claims 审计 74/74 通过（文件哈希 20/20、关键数值/CI/区间/分母、suite 总时长、hw 表、gap8、byte 视图、quiet 文件）。审计过程中发现并回报的 3 处纯文字问题均已由 perf14 修正且复核：①§7 CI 笔误 1.950–1.135→0.950–1.135；②gap8 qn_pruned/qn_common CI 上界 1.447→1.446（实际 1.446478）；③QOY I420 encode 1.163→1.162（实际 1.162498）。数据文件/其他 results 哈希未变；所有 20 个最终文件哈希与 perf14 最终通知一致。
- **限制与未做（按 REPORT §6 并独立确认）**：仅 WSL2 i9-9900K 标量整图 `-O2`，无 `-march=native`/SIMD/CUDA/产品集成；未锁频；语料为既有设计/回归集（非新留出）；完整集样本数低（RGB/I420 n=3、RGBA/YUVA n=5；每 job 1 warmup pass + 1 pass/sample），部分 CV 高，bootstrap CI 偏宽；Window B 未跑 qn_common、未跑 ref_rgb_full/ref_i420_full（Window C）、qoy_core 仅 strat，故具上述限制；public/prealloc 对比混合入口差异；perf_event 未记录 time_enabled/time_running，无法判断 PMU 复用缩放；未收 branches/cache miss；`qn_copy799_orig` 的 I420/YUVA decode 相对 qn798 偏低（strat 0.884/0.903×、YUVA full 0.923×）与其只改 RGBA encode 的源码事实矛盾，REPORT 未归因、疑为编译/代码布局/测量限制；本 agent 也未独立计时或复跑 1300 样本。
## 7. newdata14 独立检查（待补）

**已完成（独立 239 checks / 0 fails + 最终报告/哈希/汇总 13/13 checks；证据 [newdata_independent_audit.json](results/newdata_independent_audit.json)、[newdata_summary_report_audit.json](results/newdata_summary_report_audit.json)、脚本 [audit_newdata14.py](tools/audit_newdata14.py)、[audit_newdata14_report.py](tools/audit_newdata14_report.py)）。**

- **冻结与选择**：newdata14 冻结 **8 项 r14n00..r14n07**，全部 `natural_cutout`（Commons 自然实拍抠图；`family` 唯一；按 source SHA 排序并受预注册 cap natural_cutout=8 约束；`qualified_count=9`，第 9 项 Aglais io 因 cap 未选；`selection_frozen.json` mtime 0:56:46 早于 raw/stream 0:57:20+，冻结先于任何编码）。tracked 匿名结果（selection/items/codecs/validation/summary/screened）独立扫描：不含 URL、本地绝对路径、源文件标题；screened 表仅匿名统计。
- **源 PNG 资格**：8 源用 Pillow 实开，均为 PNG；宽高 16..8192 且像素 4,096..16,777,216（1899×1425 … 3500×3500）；source SHA 与 selection/items/frozen 一致；source 不命中 `newdata_exclusions.json` 的 `union_forbidden_shas`（1,690）或 `source_shas`（125）；源路径均在 newdata/commons。alpha_min=0、alpha_max=255、alpha_unique 2..256（逐项 varying）；α 百分比、`hidden_transparent_pixels`（=alpha==0 像素数）、`hidden_nonzero_rgb_pixels`、`hidden_unique_rgb`、`hidden_rgb_sha256` 均与 tracked 一致；隐藏 RGB 非零像素全部保留（如 r14n03 有 9,017,525 个透明像素、其中 8,982,237 个隐藏 RGB 非零、49,390 种隐藏 RGB）。
- **raw 独立重算**：由每个源 PNG 独立计算 `rgba32`（straight RGBA，不预乘/不改隐藏 RGB）、`alpha`（A 平面）、`i420`（独立 BT.601 整数 YUV + U/V 2×2 平均、奇边 edge）、`yuva420p`=i420+A；**32/32 raw** 与 ignored `build-alpha14/newdata14/raw/<id>/*.raw` 逐字节一致，且 SHA/字节与 `r14n_items.csv` 一致（8×4）。
- **隔离**：8 个 source SHA 唯一、0 命中历史/source 禁止集；32 个 raw SHA 在各自布局内 8/8 唯一、跨源 0 命中 `union_forbidden_shas`、0 与 source SHA 相同、跨条目无重复；family 8/8 唯一；类目全 `natural_cutout`。未发现旧 148/BearSheet/旧同族混入。
- **候选流与回环（本 agent 实际编码/解码）**：用独立重编 `myref_cand`（c99ref14）对 8 项 RGBA32 0x24 与 YUVA420P 0x15 重新编码：字节/SHA 与 `r14n_codecs.csv` 及 ignored `streams/*.qnc` 全部一致（RGBA 8/8、YUVA 8/8；flags 36=0x24、21=0x15），独立解码逐字节回原 raw（8+8）；RGBA 回环后再核隐藏 RGB SHA 8/8。候选总量 RGBA **30,057,193 B**、YUVA **13,168,203 B**。QOI/QOY3/QOY4 ignored 流文件尺寸+SHA 与 CSV 独立核对 **24/24**（只核文件完整性，未独立重编码 QOI/QOY）。
- **规模/算术**：RGBA24 vs QOI **8/8 胜**（30,057,193 vs 34,642,328 B，省 **13.2356%**）；YUVA15 vs QOY4 **8/8 胜**（13,168,203 vs 14,929,378 B，省 **11.7967%**）；QOY3 总计 14,498,448 B（对照，非候选同布局）。`r14n_codec_summary.json` 的 totals/wins/strict_failures=[] 与独立复算一致；`r14n_validation.json` 的 8 项/32 raw/unique/0 forbidden/hidden/roundtrip/flags 断言与本 agent 独立结果一致。
- **限制**：QOI/QOY 只核对已落盘流字节/SHA 与 CSV，一致性检查不等于独立重编码；未评价许可证法律效力（仅核对 frozen 记录 CC BY-SA/CC0 等字段存在）；全部 8 项为照片抠图（natural_cutout），不覆盖 character/texture 类；未做性能；这些新项单列，未并入旧 148/119 统计。
- **最终 REPORT/汇总/工具哈希复核**（newdata14 落盘 REPORT.md、r14n_summary.json、r14n_tool_hashes.json 后）：13/13 checks 通过。工具哈希 qn14/qoi14/qoy14/third_party qoi.h/qoy.h/copy799 qnref.c/合并头全部与磁盘一致，合并头 `c514d01a…92f5` 与期望一致；汇总 raw 合计（RGBA 163,446,808 / I420 61,300,356 / A 40,861,702 / YUVA 102,162,058 B）、隐藏 RGB 合计（透明像素 20,720,861 / 非零 20,685,573 / 逐项 unique 颜色和 49,398 / 总像素 40,861,702 / 源 PNG 34,698,691 B）、选中许可分布（CC BY-SA 4.0×3、CC BY-SA 3.0×2、CC BY-SA 3.0 it×1、CC BY 4.0×1、Public domain×1）、二值 alpha 项 r14n00/r14n05、8 项选择与 codec 合计均与独立复算一致；Commons 元数据标题 938、18 类别计数、过滤后 741 行与 ignored 元数据一致。tracked 结果/REPORT 无源页面 URL/标题/本地绝对路径（`r14n_summary.json` 仅出现通用 API 主机名 `upload.wikimedia.org`/`commons.wikimedia.org` 说明限流，不构成源身份泄露）。REPORT 关键数字（30,057,193 / 34,642,328 / 13.2356% / 13,168,203 / 14,929,378 / 11.7967% / 14,498,448）齐全。
- **newdata 边界复核**：角色立绘 0（8 队列未下载，限流/截止）、材质 0（类别 0 文件 + 搜索命中被规则排除 + fabric 不可用）、本机新根 0（3 公开仓库 0 PNG；媒体播放器 4 PNG 为 UI/过小）为负向证据；本 agent 核对了其汇总计数与忽略清单的一致性，未联网重做来源搜索。该样本是目的性小样本，不可外推到总体。

## 8. 未做/限制/未决

- 未独立重复实现者的 646 条派生新四布局全量（本 agent 做了 25 条实际派生含 Python 解码 + 1088 合成八布局）；未独立验证 ASan/UBSan（实现者报告 3 套自测 sanitizer 0 问题，本 agent 未采信为独立证据，也未复跑）。
- 未对 C99 参考做性能/SIMD/CUDA/产品集成（按用户决定暂缓）；perf14 的工程探针仅作为独立进程审计，不计入 800 行参考预算。
- 未修改 `qoi_next.h`/spec/任何实现者文件；规范缺陷修复由 ref14 完成，本 agent 只复核。
- 最终是否晋升正式参考/规范、是否接受 2 页小字号、以及是否在新素材合格项不足时调整验收策略，由 lead/用户决定。

## 9. 证据索引

- 计行/来源：[census.json](results/census.json)、[PROVENANCE.json](../c99ref14/PROVENANCE.json)（只读核对）。
- 旧四布局全量：[old_summary_full.json](results/old_summary_full.json)、[old_run_full.log](results/old_run_full.log)、old_*_full.json/csv。
- 新四/八布局：[crosscheck_my.json](results/crosscheck_my.json)、[derived_subset.json](results/derived_subset.json)、[derived_pydecode_extra.json](results/derived_pydecode_extra.json)、[examples_verify.json](results/examples_verify.json)。
- flags/负向/分配：[flags_independent.json](results/flags_independent.json)、[myneg_stdout.txt](results/myneg_stdout.txt)、[myorder_stdout.txt](results/myorder_stdout.txt)、[myalloc_stdout.txt](results/myalloc_stdout.txt)。
- 规范：[spec_validation.json](results/spec_validation.json)；渲染 PNG 在 ignored `bin/qoi-next-research/build-verify14/render/`。
- perf14：[perf14_final_audit.json](results/perf14_final_audit.json)（数据 89/89）、[perf14_report_claims_audit.json](results/perf14_report_claims_audit.json)（REPORT/claims 74/74）、[perf14_windowA_preaudit.json](results/perf14_windowA_preaudit.json)、[perf14_verify_bytes_preaudit.json](results/perf14_verify_bytes_preaudit.json)、[perf14_gap8_preaudit.json](results/perf14_gap8_preaudit.json)、[perf14_dump_spotcheck.json](results/perf14_dump_spotcheck.json)；预审 [perf14_buildinfo_hash_check.json](results/perf14_buildinfo_hash_check.json)、[perf14_expected_vs_old_full.json](results/perf14_expected_vs_old_full.json)、[perf14_expected_rgba798_recheck.json](results/perf14_expected_rgba798_recheck.json)、[perf14_bear_hash_check.json](results/perf14_bear_hash_check.json)、[expected_copy_savings_precheck.json](results/expected_copy_savings_precheck.json)。
- newdata14：[newdata_independent_audit.json](results/newdata_independent_audit.json)（239/239）、[newdata_summary_report_audit.json](results/newdata_summary_report_audit.json)（13/13）。
- 工具源码：`tools/{census.py,myref.c,myderive.c,spec_decoder.py,crosscheck_my.py,run_derived_subset.py,run_old.py,check_spec.py,myflags.c,myneg.c,myorder.c,myalloc.c,run_flags.py,derived_decode_extra.py,audit_expected.py,recheck_expected_rgba798.py,check_perf14_buildinfo.py,check_perf14_bear.py,precompute_savings.py,audit_perf14_final.py,audit_perf14_verify_bytes.py,audit_perf14_report_claims.py,preaudit_perf14_runs.py,spotcheck_perf14_dumps.py,audit_newdata14.py,audit_newdata14_report.py,build_summary.py}`；聚合 [summary.json](results/summary.json)。

**最终状态：所有独立复核完成（c99ref14/flags/负向/分配/规范修订/perf14 最终审计/newdata14），本 REPORT 与 summary.json 为最终版；task-81 可完成。**
