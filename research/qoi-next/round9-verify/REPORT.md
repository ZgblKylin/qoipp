# 第九轮独立复核报告（round9-verify，task-44）

- 任务：task-44；Timeline：tree-7174d07c5379306a。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 范围：按 `bin/qoi-next-research/review-rate8/{REVIEW.md,i420.ps1,i420.csv}` 独立重算 306 条（main 175 + holdout 59 + UI 72）；按 `research/qoi-next/yuv9/FORMAT.md` 从零解析、解码、重编码 YUV9（QNY9）实际码流，并做负向与单遍/固定内存审计。不做性能/alpha/多平台验证。
- 原始数据、生成码流、编译物与日志仅在 ignored `bin/qoi-next-research/round9-verify/` 与 `bin/qoi-next-research/build-yuv9/`；本目录仅源码、CSV/JSON 与报告。未 git add/commit/stage。

## 0. 结论摘要

1. **估算复算 306/306 全列相等**：`review-rate8/i420.csv` 的 id、width、height、qoy 及 base/tail/tailTag/tailTagRow/rowOnly/tailRow、rawTailBytes、tailCodeBits、sameRows、totalRows 全部 mismatch=0；原 `i420.ps1` 重跑 306 行与 CSV、独立值逐项一致；独立估算的 8 个 flags 组合（含 tagOnly/tagRow）逐流对 codec oracle 也是 306×8 expected/bits 零差异。
2. **实际码流独立验证覆盖 1,490 条**：codec 导出的 flags7 tailTagRow **306/306**；主集+留出 5 个消融列（base/tail/tailTag/rowOnly/tailRow）**5×234=1,170/1,170**；round9-newdata 14 条 flags7 **14/14**。所有覆盖流均 header/容器通过、独立解码 raw 逐字节相等、独立重编码与 codec 导出/生成流逐字节相等、固定开销 32 B、实际字节=估算列（或清单 bytes）。
3. **flags7 最终组合**：306/306 严格小于 QOY，总 600,720,356 B / QOY 759,204,270 B（−20.875003%）。main 175/175（416,375,006 B，−21.0931%）、holdout 59/59（174,472,953 B，−19.7662%）、UI 72/72（9,872,397 B，−29.8319%）。
4. **重点结果**：base 的六个失败为 win07/08/09/10/12 + hphoto01；只加短尾后五个窗口全部翻转（仅 hphoto01 失败）；tailTagRow 下 hphoto01 为 73,766 B vs QOY 74,142 B，**余量 376 B**（与 REVIEW.md 一致）；win07/08/09/10/12 的 flags7 实际 B 分别为 111,674 / 32,357 / 59,868 / 83,202 / 83,819。
5. **负向 1,740/1,740 通过**：版本/flags/新旧互拒、标签 14 转义非规范、行 COPY 首行无位/缺位/正例、UP 首行、RUN 越行、Rice 越界、截断/尾随/CRC/位长/补零，以及宽度 1–47 × 高 1–3 × 全部 8 种 flags 的 1,128 例和 124 例无短尾几何正例。
6. **单遍/固定内存**：306 条 flags7 逐流审计通过——1,004,616 行各读一次；9,632 次已刷新输出前缀校验 0 失败；输出与导出流逐字节相等；编码分配恒为 **65,536 + 2·w** B（306/306，最大 80,818 B @ w=7641）。编码器单遍成立；解码器需先读尾并校验 CRC32 才能解码，非不可回退流式输入解码器（见 2.4）。

## 1. 阶段 1：review-rate8 全列独立复算

独立实现 [estimate_review8_independent.cpp](estimate_review8_independent.cpp) 按 REVIEW.md 文字规则重写（不调用/不复制 i420.ps1），并对 8 个 (短尾 GH / 标签 14 / 行 COPY) 组合并行累计位长；驱动 [run_estimate_review8.py](run_estimate_review8.py)（WSL g++ 16.2.1，`taskset -c 3`）读取 round6/round7/round8/round8-ui raws。来源与 REVIEW/p脚本一致：main 175 = `round8-verify/stream_verify.csv` i420 行；holdout 59 = `yuv8/results/round8_holdout.csv`；UI 72 = `ui-control/results/item_summary.csv`（1280×800，raw 文件长度核对通过）。

### 1.1 逐列对账

- `review-rate8/i420.csv` 306 行、id 顺序与来源一致；全部 14 列逐项比较 **mismatch = 0**（明细见 [review8_column_mismatches.csv](review8_column_mismatches.csv)，仅表头）。
- 源数据交叉：main/holdout 的 `payload_bits` 对独立 `baseBits` 306/306 相符；base 对源 actual/encoded/i420_up_bytes 306/306 相符；holdout 两个来源（`round8-holdout/results/actual_yuv8.csv` 与 `yuv8/results/round8_holdout.csv`）一致；UI `i420_metrics.csv` 一致。
- 重跑原 `bin/qoi-next-research/review-rate8/i420.ps1` 输出 306 行（含其 bits 列），与 CSV 及独立值逐项相等；见 [script_compare.json](script_compare.json)。
- 独立估算的 8 个 flags 列与 `build-yuv9/results/matrix_flags_0..7.csv` 的 `expected_bytes`/`payload_bits` 逐流比较：306×8×2 项 mismatch=0（[oracle_all8_compare.json](oracle_all8_compare.json)）。

### 1.2 各数据集总字节 / 胜出（严格小于 QOY）

| 数据集 | n | QOY 总 B | base | tail | tailTag | tailTagRow | rowOnly | tailRow |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| main | 175 | 527,679,088 | 419,488,078 (169) | 418,647,887 (174) | 416,367,848 (174) | 416,375,006 (175) | 419,437,375 (174) | 418,655,048 (174) |
| holdout | 59 | 217,455,550 | 176,862,032 (59) | 176,346,810 (59) | 174,469,157 (59) | 174,472,953 (59) | 176,834,879 (59) | 176,350,612 (59) |
| 合成 UI | 72 | 14,069,632 | 10,632,394 (66) | 10,632,394 (66) | 9,965,991 (72) | 9,872,397 (72) | 10,538,796 (69) | 10,538,796 (69) |
| 合计 | 306 | 759,204,270 | 606,982,504 (294) | 605,627,091 (299) | 600,802,996 (305) | 600,720,356 (306) | 606,811,050 (302) | 605,544,456 (302) |

可选 flags（无 CSV 列）：tagOnly 主集 417,208,349 / 留出 174,984,618 / UI 9,965,991，合计 602,158,958；tagRow 主集 417,157,655 / 留出 174,957,465 / UI 9,872,397，合计 601,987,517。全部与 REVIEW.md 表中主集/留出/UI 的 base/tail/tailTag/tailTagRow 数值一致。

行属性合计：rawTailBytes / tailCodeBits / sameRows / totalRows = main 1,077,280 / 1,896,706 / 10,101 / 636,109；holdout 668,180 / 1,223,684 / 6,360 / 253,307；UI 0 / 0 / 10,123 / 115,200。

## 2. 阶段 2：YUV9 实际码流、负向与单遍/内存

独立实现 [stream_verify_yuv9_independent.cpp](stream_verify_yuv9_independent.cpp) 从 FORMAT.md 从零实现 QNY9 容器、flags bit0/1/2、短尾 GH、标签 14 截断 Rice、行 COPY、GH16（n=1..16）、RUN/UP 扩展、逐字节解码与重编码；不 include 任何 yuv9 头文件。驱动 [run_stream_verify_yuv9.py](run_stream_verify_yuv9.py)、[run_ablation_verify.py](run_ablation_verify.py)、[run_newdata_verify.py](run_newdata_verify.py)。

### 2.1 覆盖与逐流结果

| 流集合 | n | header/容器 | 独立解码 raw=原 | 独立重编码=实际流 | 32 B 开销 | 实际=估算/清单 | 严格胜 QOY | 总实际 / QOY |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| codec 导出 flags7 tailTagRow | 306 | 306 | 306 | 306 | 306 | 306 | 306 | 600,720,356 / 759,204,270（−20.8750%） |
| 消融 base（main+holdout） | 234 | 234 | 234 | 234 | 234 | 234 | 228（六失败同 base） | 596,350,110 / 745,134,638 |
| 消融 tail（main+holdout） | 234 | 234 | 234 | 234 | 234 | 234 | 233（仅 hphoto01） | 594,994,697 / 745,134,638 |
| 消融 tailTag（main+holdout） | 234 | 234 | 234 | 234 | 234 | 234 | 233（仅 hphoto01） | 590,837,005 / 745,134,638 |
| 消融 rowOnly（main+holdout） | 234 | 234 | 234 | 234 | 234 | 234 | 233（仅 hphoto01） | 596,272,254 / 745,134,638 |
| 消融 tailRow（main+holdout） | 234 | 234 | 234 | 234 | 234 | 234 | 233（仅 hphoto01） | 595,005,660 / 745,134,638 |
| round9-newdata flags7 | 14 | 14 | 14 | 14 | 14 | 14 | 14 | 18,207,831 / 23,635,989（−22.9656%） |

- codec 导出 306 条路径：`bin/qoi-next-research/build-yuv9/streams/tailTagRow/<id>.yuv8`，SHA 清单 `tailTagRow_streams.sha256`，`sha256sum -c` 全部 OK；新留出 14 条：`build-yuv9/streams/round9_newdata_flags7/<id>.yuv8`，`round9_newdata_streams.sha256` 来源。
- 逐流证据：[stream_verify_yuv9.csv](stream_verify_yuv9.csv)、[stream_verify_yuv9_summary.json](stream_verify_yuv9_summary.json)、[stream_verify_yuv9_ablation.csv](stream_verify_yuv9_ablation.csv)、[stream_verify_yuv9_ablation_summary.json](stream_verify_yuv9_ablation_summary.json)、[stream_verify_yuv9_newdata.csv](stream_verify_yuv9_newdata.csv)、[stream_verify_yuv9_newdata_summary.json](stream_verify_yuv9_newdata_summary.json)。
- 消融覆盖精确范围：**main+holdout 234 条 × 5 个配置（base/tail/tailTag/rowOnly/tailRow）**；由 [gen_yuv9_streams.cpp](gen_yuv9_streams.cpp) 调用 codec `encodeI420(flags)` 生成真实流，独立重编码相等。UI 72 条只覆盖 flags7 实际流与估算；flags2/tagOnly、flags6/tagRow 未生成全量实际流（仅估算与 8 配置 oracle/几何小例覆盖）。
- 与 codec `matrix_flags_N.csv` 对账：306 tailTagRow 的 encoded_bytes/payload_bits/expected_bytes/模式统计 mismatch 0；5 个消融配置 234 条各自 encoded_bytes/payload_bits/模式统计 mismatch 0。

### 2.2 格式与重点样本实测

- 容器：QNY9、version=2、layout=0、flags∈0..7；20 B 头 + payload + 12 B 尾，`总长 = 32 + ceil(payload_bits/8)`；CRC32 覆盖 `[0, size−4)`；全部 1,490 条实际流实际字节−payload 字节恰为 32。
- flags=0 载荷与旧 YUV8 逐位相同：同 raw 的 yuv8/encodeI420 与 yuv9 flags0 的 payload 字节及 tail payload_bits 完全相等（负向/兼容测试通过）。
- flags7 聚合模式计数（独立重编码，且与 codec matrix 306/306 全字段相等）：完整块 122,630,914；LEFT 66,997,764；UP 31,643,341；零残差块 24,189,283；短尾块 199,474（1,649,528 样本，其中 tail UP 61,783）；标签14 左/上 = 1,026,366 / 914,244；行标志位 1,003,698，copied_rows = same_rows = 26,584。
- 重点翻转：base 六失败 win07 146,589 vs 146,026（+563）、win08 58,890 vs 51,024（+7,866）、win09 79,880 vs 77,348（+2,532）、win10 107,219 vs 106,113（+1,106）、win12 111,167 vs 109,442（+1,725）、hphoto01 82,661 vs 74,142（+8,519）。flags7 实际：win07 **111,674**、win08 **32,357**、win09 **59,868**、win10 **83,202**、win12 **83,819**、hphoto01 **73,766**（相对 QOY 74,142 省 376 B）；306 条全部严格小于 QOY。
- 短尾规则：flags 含短尾（1/3/5/7）时 n=1..15 作为 n 样本 GH 块（LEFT/UP 与标签选择、4 bit 标签），全零不并入 RUN；不含时按 raw 8n 位且先结束 pending RUN。独立重编码对 flags0/4 的 raw 短尾路径逐字节一致。
- 标签 14：flags 含 bit1 时替换 k=6 为截断 Rice（u<4 用 u 个 0+1；u≥4 用 0000+8 bit），k=0..5 保留；非规范转义 `0000` 后 u<4 必须 `noncanonical_tag14`；不含 bit1 时标签 14 仍为普通 k=6。flags7 实际流中 194 万标签14块独立重编码一致。
- 行 COPY：仅 y>0 每行 1 bit（1=复制上一行并省略整行载荷；0=正常编码）；每平面第一行不写行位；flags7 实测 copied_rows 26,584、行位 1,003,698；flags4/7 同 raw 同样的首行位数与 flags0 相等（132 bits，16×1 全零）。

### 2.3 负向 / 边界测试（[negative_tests_yuv9.cpp](negative_tests_yuv9.cpp)、[negative_tests_yuv9.csv](negative_tests_yuv9.csv)）

合计 **1,740/1,740 通过**（53 个用例行）。类别：baseline 8、兼容 6、header 16、tag14 4、rowcopy 6、syntax 7、truncation 48、bitflip 384、trailing 2、tail 4、bits 1、info 1、padding 1、geometry 1,252。

- 版本/flags：新解码器拒绝 version 1/3（`bad_version`）、layout≠0、flags=8/0x80（`unsupported_flags`）、reserved≠0、坏 magic；旧 yuv8 解码器对 QNY9 flags7 流返回 `bad_magic`，对伪造 QNY8 v2 返回 `bad_version`，对 QNY8 v1 flags1 返回 `unsupported_flags`；新解码器对旧 QNY8 流返回 `bad_magic`。
- 标签14：`noncanonical_tag14` 在 flags2/flags7 均拒绝；规范 u=0（1 bit）与转义 u=4 正例接受并还原正确。
- 行 COPY：首行无行位（flags4 16×1 与 flags0 位数同为 132 bits）、行位为 0 正常解析、行位为 1 复制上一行（构造流与 encoder 流均验证）、缺行位截断为 `truncated_payload`。
- 语法：`up_on_first_row`、`illegal_nested_tag`、`run_crosses_row`（含带短尾 flags7）、`overlong_unary`、`u_out_of_range`、`truncated_payload`、`bit_length_mismatch`、`nonzero_padding` 均按 FORMAT 拒绝。
- 容器：小 flags7 流全部 48 个截断前缀被拒、384 个单 bit 翻转全部被拒（crc_mismatch/length_mismatch）；尾随 1/7 字节、CRC 字段翻转、payload bit 翻转、total_bytes+1、payload_bits+1 等均拒绝；头字段各错误码一一命中。
- 几何：宽度 1..47 × 高 1..3 × flags 0..7 共 1,128 例 roundtrip 逐字节相等；无短尾 flags 0/2/4/6 × 宽 1..31 共 124 例相等；覆盖 n=1..15 全部短尾长度及极窄宽。

### 2.4 单遍与固定内存审计（[single_pass_audit_yuv9.cpp](single_pass_audit_yuv9.cpp)、[single_pass_audit_yuv9.csv](single_pass_audit_yuv9.csv)、[single_pass_audit_yuv9_summary.json](single_pass_audit_yuv9_summary.json)）

- **编码单遍（实测确认）**：对 306 条导出 flags7 流用受控 `RowSource/Sink/Observer` + global `operator new` 计数重放：应读行数 = 实读行数 = **1,004,616**；306/306 行顺序 Y→U→V（header→每行 onRowRead→onRowEncoded→tail）；306/306 `stream_equal` 与导出流逐字节相等；306/306 `tail_bits_ok`；9,632 次已刷新输出前缀校验 **0 失败**；306/306 首写 20 B 头、尾最后写 12 B 尾。前缀恒等与 Sink 只有 append 的 `write` 共同证明无回填/覆盖已写载荷。
- **内存实测**：306/306 编码恰好 3 次堆分配 = **65,536 + 2·w** 字节（`prevRow(w)`、`curRow(w)`、PayloadWriter 的 64 KiB 缓冲）；最大 w=7641 → **80,818 B**；无整图缓冲/索引表。默认 `max_dimension=65536` 的上界为 2·65536+65536 = **196,608 B** + 少量栈状态，与高度无关。行缓冲依赖宽度（2w），`ROW_COPY` 也只用这两条行缓冲比较，不重读输入。
- **解码**：win02 (800×548, flags7) `decodeI420` 实测堆分配 **1,600 B = 2·w**（两条行缓冲），逐行写外部 `ByteSink`，输出 657,600 B / 1,096 行；无整图缓冲。
- **解码单遍局限**：`decodeI420(stream,size,sink)` 先从末尾读 payload_bits/total_bytes/CRC，并对 `[0,size−4)` 校验 CRC32 后才解析载荷；因此输入必须是完整可访问缓冲（或先完整缓冲/校验），不是不可回退的流式输入解码器。CRC 失败在任何输出前返回 `crc_mismatch`（源审计+负测试）。若需分段/增量 CRC 的流式解码，需要另定“最终校验失败前已输出字节是否可交付”的契约，本轮未实现/未验证。
- `yuv9_tool verify` 编排层会把整条 raw 读入内存作测试夹具；codec API `encodeI420` 只经 RowSource 逐行读，上面的实测覆盖的是 codec API 路径。

### 2.5 复核器修正记录（不是 codec 差异）

初版独立重编码器在 `SHORT_TAIL_GH=0` 时，把短尾 raw 8n 位写在了 pending RUN 之前，导致首轮消融复核 base/rowOnly 的 `reencode_equal` 仅 170/234（解码/raw/实际字节/模式统计当时已 234/234）。按 FORMAT §2.2「先结束待写 RUN，再写短尾」修正后，对已有 1,170 条消融流重跑（未重生成码流）：5 个配置全部 **234/234** `reencode_equal`，`matrix_*_mismatch` 全 0。此为独立复核器实现问题，修复后无遗留差异。

## 3. 实测确认 / 未确认 / 差异

### 3.1 实测确认

- 306/306 review-rate8 i420.csv 全部 14 列与独立估算、原 PS1 重跑逐项一致；8 个 flags 组合的 306×8 估算对 codec oracle/矩阵全等。
- 1,490 条实际 YUV9 流：header/容器、逐字节 raw 解码、逐字节重编码、32 B 固定开销、实际字节=估算或清单 全通过（306 flags7 + 1,170 消融 + 14 newdata）。
- flags7 306/306 严格 < QOY；hphoto01 余量 376 B；win07/08/09/10/12 翻转已由实际流验证；base 六失败复现。
- 负向 1,740/1,740 通过（含旧/新解码器互拒、非规范标签14、行 COPY、UP/RUN/Rice 边界、截断/CRC/位长/补零、极窄几何与全部 flags）。
- flags7 编码单遍/固定内存：306/306；行读取 1,004,616 次、前缀 0 失败、分配 65,536+2w 全部匹配、解码分配 2w。

### 3.2 未确认（范围外或未覆盖）

- 消融实际流未覆盖 UI 72 的 5 个配置；flags2/tagOnly 与 flags6/tagRow 未生成全量实际流（仅估算、codec 矩阵 oracle、以及小几何 flags 全 8 测试）。
- round9-newdata 14 条只验证了 flags7 实际流与 QOY 对比；未验证其他配置/多平台/性能。
- 未重跑 codec 团队自有 boundary/errors 全量条目；本次独立执行 1,740 条负向用例与 1,490 条实际流。
- 单遍内存为 `operator new` 计数 + 源码推导，不是 OS RSS/硬件计数器；默认 limits 上界 196,608 B 未在 w=65536 实测。
- 未实现/未定义不可回退流式解码的分段 CRC 与失败前已输出数据的交付语义；本轮仅记录现状（先校验 CRC 后输出）。
- 未验证 alpha、NV12、RGB、多线程、性能或非 WSL/x86-64 平台。

### 3.3 差异

- 目标覆盖范围内未发现 codec 差异：估算 mismatch 0；实际码流解码/重编码 mismatch 0；矩阵统计 mismatch 0。
- 唯一已修正差异来自独立复核器自身的 RUN-短尾写入顺序错误（见 2.5），修正后全通过。

## 4. 文件与复现

本目录文件：

- 估算：[estimate_review8_independent.cpp](estimate_review8_independent.cpp)、[run_estimate_review8.py](run_estimate_review8.py)、[compare_script_output.py](compare_script_output.py)、[estimate_review8.csv](estimate_review8.csv)、[estimate_review8_summary.json](estimate_review8_summary.json)、[review8_column_mismatches.csv](review8_column_mismatches.csv)、[script_compare.json](script_compare.json)、[oracle_all8_compare.json](oracle_all8_compare.json)。
- 实际流：[stream_verify_yuv9_independent.cpp](stream_verify_yuv9_independent.cpp)、[gen_yuv9_streams.cpp](gen_yuv9_streams.cpp)、[run_stream_verify_yuv9.py](run_stream_verify_yuv9.py)、[run_ablation_verify.py](run_ablation_verify.py)、[run_newdata_verify.py](run_newdata_verify.py)、[stream_verify_yuv9.csv](stream_verify_yuv9.csv)、[stream_verify_yuv9_summary.json](stream_verify_yuv9_summary.json)、[stream_verify_yuv9_ablation.csv](stream_verify_yuv9_ablation.csv)、[stream_verify_yuv9_ablation_summary.json](stream_verify_yuv9_ablation_summary.json)、[stream_verify_yuv9_newdata.csv](stream_verify_yuv9_newdata.csv)、[stream_verify_yuv9_newdata_summary.json](stream_verify_yuv9_newdata_summary.json)。
- 负向：[negative_tests_yuv9.cpp](negative_tests_yuv9.cpp)、[negative_tests_yuv9.csv](negative_tests_yuv9.csv)。
- 单遍/内存：[single_pass_audit_yuv9.cpp](single_pass_audit_yuv9.cpp)、[run_single_pass_audit_yuv9.py](run_single_pass_audit_yuv9.py)、[single_pass_audit_yuv9.csv](single_pass_audit_yuv9.csv)、[single_pass_audit_yuv9_summary.json](single_pass_audit_yuv9_summary.json)。
- 过程进度草稿已在收尾清理；本报告与同目录 CSV/JSON/源码为保留证据。

复现（WSL，CPU3）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
mkdir -p bin/qoi-next-research/round9-verify
g++ -O2 -std=c++17 -o bin/qoi-next-research/round9-verify/estimate_review8_independent research/qoi-next/round9-verify/estimate_review8_independent.cpp
taskset -c 3 python3 research/qoi-next/round9-verify/run_estimate_review8.py
g++ -O2 -std=c++17 -o bin/qoi-next-research/round9-verify/stream_verify_yuv9_independent research/qoi-next/round9-verify/stream_verify_yuv9_independent.cpp
taskset -c 3 python3 research/qoi-next/round9-verify/run_stream_verify_yuv9.py
g++ -O2 -std=c++20 -I research/qoi-next/yuv9/src -o bin/qoi-next-research/round9-verify/gen_yuv9_streams research/qoi-next/round9-verify/gen_yuv9_streams.cpp
taskset -c 3 python3 research/qoi-next/round9-verify/run_ablation_verify.py all
taskset -c 3 python3 research/qoi-next/round9-verify/run_newdata_verify.py
g++ -O2 -std=c++20 -I research/qoi-next/yuv9/src -I research/qoi-next/yuv8/src -o bin/qoi-next-research/round9-verify/negative_tests_yuv9 research/qoi-next/round9-verify/negative_tests_yuv9.cpp
taskset -c 3 bin/qoi-next-research/round9-verify/negative_tests_yuv9 research/qoi-next/round9-verify/negative_tests_yuv9.csv
g++ -O2 -std=c++20 -I research/qoi-next/rgb8 -I research/qoi-next/yuv9/src -o bin/qoi-next-research/round9-verify/single_pass_audit_yuv9 research/qoi-next/round9-verify/single_pass_audit_yuv9.cpp
taskset -c 3 python3 research/qoi-next/round9-verify/run_single_pass_audit_yuv9.py
```

原始/中间数据在 ignored `bin/qoi-next-research/round9-verify/` 与 `bin/qoi-next-research/build-yuv9/`；codec 导出 306 条在 `bin/qoi-next-research/build-yuv9/streams/tailTagRow/`，新留出 14 条在 `bin/qoi-next-research/build-yuv9/streams/round9_newdata_flags7/`；本目录外的旧 `round8-verify`、`yuv8` 等均未修改。
