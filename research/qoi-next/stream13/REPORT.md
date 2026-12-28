# stream13 报告：正式 flags 分类修复、独立对照隔离、RGB/RGBA 流式原型与 I420 全量矩阵

任务：task-71；Timeline tree `tree-0d5c83f0c4888f01`；分支 feat-qoi-next；工作范围仅 `research/qoi-next/stream13/` 与 ignored `bin/qoi-next-research/build-stream13/`。从只读 `stream12/` 派生，吸收 `review-rate12/stream.patch`；C99 参考以 `c99ref12`（798 行）为当前四布局正式基线。**实验原型，未集成正式库/规范；未 stage/commit；未改其他目录/旧源码。**

## 0. 结论（先列实际结果）

| 实际检查 | 结果 | 证据 |
|---|---:|---|
| 正式（无对照宏）`StreamDecoder` 真实空闲状态喂 5B 头枚举 256 flags | **差异 0**：2 `NEED_MORE`（0x01/0x15）、2 `ERR_UNSUPPORTED`（0x00/0x24）、252 `ERR_FLAGS`；全程未 commit | [results/flags256.txt](results/flags256.txt)、[flags256.csv](results/flags256.csv) |
| 正式 `RowEncoder::plan/begin` 256 枚举 | **差异 0**：`OK` 集合 = `{0x01,0x15}`；其余（含 0x00/0x04/0x05/0x0D/0x24）→ `ERR_ARG`（lead 确认的 review patch 口径） | 同上 |
| 独立 RGB 入口分类：`RgbStreamDecoder` 256 枚举 / `RgbRowEncoder::plan` 256 枚举 | **差异 0**：0x00/0x24 解析；0x01/0x15→`ERR_UNSUPPORTED`；其余 252→`ERR_FLAGS`；plan 仅 0x00/0x24 为 OK、其余 `ERR_ARG` | 同上 |
| 旧对照单测（独立二进制，定义 `QNC2_STREAM13_CONTROLS`） | **2594 checks / 0 failed**（15 类） | [results/controls_unit_results.csv](results/controls_unit_results.csv) |
| 正式单测/合成/负向/容量/语法（无对照宏） | **5157 checks / 0 failed**（25 类） | [results/unit_results.csv](results/unit_results.csv) |
| RGB24 0x00 实际 59 项 **full**：encoder 逐字节 = c99ref12；9 chunk×2 输出模式；负向/容量 | **59/59 项全过；1121 checks / 0 failed** | [results/actual_rgb.csv](results/actual_rgb.csv) |
| RGBA32 0x24 实际 119 项（旧45+第十轮74）**full** | **119/119 项全过；2188 checks / 0 failed**；encoder 119/119 逐字节 | [results/actual_rgba.csv](results/actual_rgba.csv) |
| RGBA32 0x24 第十一轮新25 **full** | **25/25 项全过；455 checks / 0 failed**；encoder 25/25 逐字节 | [results/actual_rgba25.csv](results/actual_rgba25.csv) |
| RGBA32 0x24 round12 新4（raw 已恢复）**full** | **4/4 项全过；79 checks / 0 failed**；encoder 4/4 逐字节 | [results/actual_rgba4.csv](results/actual_rgba4.csv) |
| YUVA420P 0x15 119 项 **full** 回归 | **119/119 项全过；2905 checks / 0 failed** | [results/actual_yuva.csv](results/actual_yuva.csv) |
| I420 0x01 **320 项 full**（全部 9 chunk×2 模式 + 全负向/容量） | **320/320 项全过；7363 checks / 0 failed**；encoder staged/replay 320/320 逐字节 | [results/actual_i420_full.csv](results/actual_i420_full.csv) |
| 参考流用 c99ref12 `qnref` 重编并核对记录 | RGBA119 SHA+bytes 119/119；RGBA25 25/25；RGBA4 4/4；YUVA119 SHA+bytes 119/119；I420 320 bytes+payload bits 320/320；RGB59 QNC2 bytes/payload bits 59/59（无 QNC2 SHA 记录，旧 QNRG SHA 不可比） | [results/ref_generation_summary.json](results/ref_generation_summary.json) |
| 核心 `new/new[]`（codec 调用区间） | **0 次、0 B**（单元+全部实际运行 max/sum 均 0） | summary.json；harness 覆写全局 operator new |
| 外部单读 | 全部实际/合成：`enc_external_reads == raw_bytes` | 各 actual CSV |

**实际 vs 估算**：本报告所有 pass 数、字节数、checks、峰值、sizeof、new 次数均为本轮实际运行/实测；没有速率/码率估算值，也没有吞吐/周期/RSS/指令数结论。运行时间只是复跑记录（8 分片并行且与其他 suite 有重叠）。所有素材均为旧设计/回归集（RGB59=round8 holdout 旧设计集；RGBA119 与 YUVA119=旧45+第十轮74；RGBA25=第十一轮25；RGBA4=round12 新4；I420 320=review-rate8 306+round9 video 14），**不是新留出**，也未把新素材称为新自然透明集。

## 1. 交付物

| 文件 | 内容 |
|---|---|
| `stream13_codec.hpp` | 正式 C++14 单头：`RowEncoder`/`StreamDecoder`（0x01/0x15，P0 flags 修复）+ 独立 `RgbRowEncoder`/`RgbStreamDecoder`（0x00/0x24，P1 流式）；显式 workspace、增量 CRC、状态/错误码；无 STL 容器/异常/堆。 |
| `stream13_test.cpp` | 正式测试：unit（5157 checks，含 flags 256、RGB 合成/负向/容量/语法）+ actual（平面 `i420`/`yuva` 与 RGB/RGBA suite，full/light/single）。 |
| `stream13_controls_test.cpp` | **独立旧对照**测试程序：文件内 `#define QNC2_STREAM13_CONTROLS 1`，保留旧 0x05/0x0D 解析与旧单测 2594；单独编译/单独二进制，禁止与正式目标混链。 |
| `check_flags256.cpp` | 真实 feed 空闲状态 256 flags 枚举 + formal/RGB plan/begin 断言；输出 256 行 CSV 与差异计数。 |
| `stream13_cli.cpp` | 平面 encode/decode 文件级小工具（smoke/复现；不覆盖 RGB/RGBA，实际 RGB 验证由测试 harness 完成）。 |
| `prepare_actual.py` | 用只读 c99ref12 `qnref` 重编参考流到 ignored；核对记录 SHA/bytes/payload bits；写 6 份 manifest 与 ref_generation_summary.json。 |
| `run_actual_shards.py` | 按参考流大小均衡分片并合并 CSV/summary。 |
| `summarize.py` | 汇总 results/*.csv|json 为 summary.json。 |
| `run_all.sh` | 构建+flags+unit+对照+参考重建+全部 actual+汇总的可复跑脚本（输出仅到 ignored 对应目录/tracked results）。 |
| `FORMAT.md` | 接口/workspace 合同、正式 vs RGB/RGBA 入口、flags 分类、tentative/commit、限制。 |
| `results/` | `flags256.csv/.txt`、`unit_results.csv`、`controls_unit_results.csv`、`workspace.csv`、`actual_{rgb,rgba,rgba25,rgba4,yuva,i420_full}.csv` 及 `.summary.csv`、`ref_generation_summary.json`、`summary.json`。 |

## 2. P0：flags 分类、对照隔离与 256 枚举

- 从 stream12 只读复制派生（namespace/文件名 `stream13`），吸收 review patch：`flagsSupported()` 在正式构建只含 `0x01/0x15`；`flagsValid()` = `{0x00,0x24} ∪ supported`；`StreamDecoder::pushHeaderByte` 第 5 字节用 `formalFlagsStatus()` 分类：`OK` 继续解析、`0x00/0x24 → ERR_UNSUPPORTED`、其余 252 → `ERR_FLAGS`。`RowEncoder::plan/begin` 用 `flagsSupported()` → 非 0x01/0x15 全部 `ERR_ARG`（lead 确认；`check_flags256` 断言 OK 集合与拒绝码）。
- `check_flags256` 用**真实空闲 decoder**（`begin(DecodeWholeRaw)` 后 `feed({'Q','N','C','2',f},5)`）与真实 `RowEncoder::plan/begin` 枚举 256 项；输出 `decoder_need_more=2 decoder_unsupported=2 decoder_flags=252`、`header_classification_differences=0`、`encoder_plan_differences=0`、`encoder_begin_differences=0`、`rgb_decoder_classification_differences=0`、`rgb_encoder_plan_differences=0`；未 commit。
- 旧 `0x04/0x05/0x0D` 只在定义 `QNC2_STREAM13_CONTROLS` 的 `stream13_controls_test` 中可解析；正式 `stream13_test`/`check_flags256` 不定义该宏。两者是独立可执行文件与独立编译单元，不共享目标文件、无链接混合。
- 旧对照单测 **2594/0**（`stream13_controls_test unit`）；正式单测 **5157/0**（`stream13_test unit`）。正式单测把旧 0x0D grammar 检查改为正式 `ERR_FLAGS` 行为（0x0D 嵌套 tag15 用例现在在头部分类即 `ERR_FLAGS`），并新增 `flags_classification` 4 项 + RGB 相关 2559 项；对照单测文件保持旧用例与计数。
- 正式 YUVA full 中 relabel 0x15→0x0D（重算 CRC）现 **119/119 返回 `ERR_FLAGS`**（不再按旧 0x0D 解析）；旧对照 0x0D 实际流重跑**未做**（本轮旧对照仅跑 unit 2594），如实列出。

## 3. P1①：RGB24 (0x00) / RGBA32 (0x24) 流式原型（独立入口）

### 3.1 实现

- 新增 `RgbRowEncoder` / `RgbStreamDecoder`（同 `stream13_codec.hpp`），**不改变正式平面 `StreamDecoder` 的 P0 分类**（在平面入口 0x00/0x24 仍 `ERR_UNSUPPORTED`）；QNC2 外壳/CRC/padding 规则不变，载荷逐位复用 c99ref12 `qn_rgb_put`/`qn_rgb_get`/`qn_code`/`qn_gpix` 的语法（8 像素四模式组 GW8/RUN/MASK+QOI/COPY_UP + 行尾直写；RGBA 含 64 槽颜色表、256 槽第二表、64 字节 hint、17-bit 单探针与 40-bit RGBA 直写）。**未新增任何码字/解码操作码/压缩机制。**
- **编码端真正逐行/逐组流式**：`push_row(row, w*ch)` 一次处理整行，逐组读入当前 8 像素、更新 QOI 字典/prev/hint（对象内约 1.4 KB state）、立即把选择结果按 bit 写入 `EncoderBitWriter`（可经 outputStage 或直接 sink 增量写）；pending RUN 仅行内 1..256 组，不缓存整帧/多行。唯一的上一行历史是调用方显式 workspace 的 **49,152 B**（仅 `rowBytes<=49,152` 时用于 COPY_UP；`rowBytes>49,152` 时 COPY_UP 禁用且不写历史，但 plan/begin 仍统一要求 49,152 B 容量）。每个原始字节只从调用方行读一次（`externalReads==raw_bytes`；历史写入/比较另计）。
- **解码端逐 token 流式**：`RgbStreamDecoder` 以“完整 8 像素组 token / 行尾 1 像素 token（RUN/COPY 整体令牌）”为单元；未到齐 token 用对象内 `RgbQoiState` 临时副本重试，NEED_MORE 时不写半块、不更新持久 QOI/游标/CRC、不推进 bit 偏移；token 完整后才写输出/更新状态/提交 CRC 游标。可在任意字节（含前缀位、通道位、MASK 码字、RUN 计数、COPY 前缀、尾部/CRC 边界）切断恢复。最大 token MASK=331 bit + 7 位内偏移 → 43 B，`inputScratch=1,024 B` 富余。
- **tentative/commit**：与平面同一状态机；`DecodeWholeRaw` 直接写调用方整幅 raw（tentative）；`DecodeRowSink` 写调用方行 scratch，每行完成回调 `rowSink`（tentative）。`feed` 永不 OK/永不 commit；仅 `finish()` OK 才 commit。CRC/padding/trailing/截断/容量失败均不 commit；CRC 失败时 raw 可能已全写好/行已全部回调仍不 commit（已测）。
- 文档与实现**不把整图包装冒称逐行流式**：编码器在 `push_row` 内即完成该行并写出字节；解码器 `feed` 逐 token 推进并在行完成时回调；chunk=1/2/3/7/64/随机两 seed/边界切分均实际运行（见 3.2）。

### 3.2 实际流结果（全部本轮实际运行）

| 套件 | 项 | raw 总字节 | 参考流总字节 | encoder 逐字节 = c99ref12 | 9 chunk × 2 输出模式解码 | 负向/容量 | tally |
|---|---:|---:|---:|---:|---:|---|---:|
| RGB59 0x00 full | 59 | 1,161,307,146 | 373,122,995 | 59/59 | 59/59 ×18 | CRC 4 翻转/项（236 流）、尾随 2（118）、截断 3（177）、padding 54 项、容量 4/项（236）全拒 | **1121 / 0** |
| RGBA119 0x24 full | 119 | 300,647,760 | 38,428,022 | 119/119 | 119/119 ×18 | CRC 476、尾随 238、截断 357、padding 105 项、容量 476 全拒 | **2188 / 0** |
| RGBA25 0x24 full | 25 | 12,757,500 | 501,126 | 25/25 | 25/25 ×18 | CRC 100、尾随 50、截断 75、padding 22 项、容量 100 全拒 | **455 / 0** |
| RGBA4 0x24 full（round12） | 4 | 4,724,304 | 1,456,066 | 4/4 | 4/4 ×18 | CRC 16、尾随 8、截断 12、padding 3 项、容量 16 全拒 | **79 / 0** |

- RGB/RGBA 实际有效解码合计 **3,726 次**（RGB59 1062 + RGBA119 2142 + RGBA25 450 + RGBA4 72；全部套件加平面合计 11,628 次）：每次校验 `feed==NEED_MORE`（全过程未提前 commit）、`finish` OK 且已 commit、输出/回调等于 raw、guard 完整、new calls 0、info 的 width/height/payloadBits/payloadBytes/totalBytes 与 encoder/参考一致、rows==h。总 feed 调用数见 run_all/分片运行输出（仅运行记录，不是性能）。
- 组覆盖（所有项把实际流编码出的组相加）：RGB59 copy 1,058,866 / GW 30,304,173 / MASK 8,323,221 / RUN 8,691,974 组 / tail 76,510 像素；RGBA119 copy 239,773 / GW 1,754,610 / MASK 2,457,363 / RUN 4,940,632 / tail 22,916；RGBA25 copy 16,629 / GW 14,355 / MASK 43,308 / RUN 323,006 / tail 10,991；RGBA4 copy 13,509 / GW 82,746 / MASK 18,438 / RUN 32,859 / tail 660。四模式均被实际流覆盖。
- outputStage 变体（1/64/257/4096）在每个分片前两项上输出逐字节相同且 new=0：RGB59 64 检查、RGBA119 60、RGBA25 8、RGBA4 8 全过（分片使各 suite 取样项数不同，见 CSV tally）。
- padding 可适用性：payload 末字节有未用位时置位测试——RGB59 54/59、RGBA119 105/119、RGBA25 22/25、RGBA4 3/4 适用项全部 `ERR_PADDING` 拒绝且输出 tentative 完整、未 commit。
- 参考核对（见 §0）：RGBA119/25/4 的 QNC2 流 SHA-256 与记录实际流 SHA 逐项相同；RGB59 无 QNC2 SHA 记录（记录的是旧 QNRG 20B 头+12B 尾容器，不可直接比较），以 c99ref12 `rgb8_holdout.csv` 的 QNC2 bytes 与 payload bits（同时等于旧记录 payload_bits）核对 59/59。

### 3.3 合成/负向/边界（正式 unit 内，跟踪源码）

- `rgb_workspace` 23：plan/attach 精确/短块/错对齐、容量字段、非 RGB profile 拒绝（0x01/0x15/0x04/0x05/0x0D/0x02/0xFF）、维度/raw 上限、解码 plan WholeRaw/RowSink sizes。
- `rgb_encoder` 1152 + `rgb_chunks` 960 + `rgb_rowsink` 384：2 profile ×12 尺寸（1×1..130×9）×8 图案（全零、渐变、常量、交替、重复行、随机、prev 黑/白、alpha 极值）；编码状态/new=0/externalReads==raw/bit 记账；whole/1/7/random/boundary 整幅输出与 RowSink whole/random 回环，info 与 encoder 一致。
- `rgb_stage` 8：outputStage 1/7/64/257/4096 输出相同且 new=0；sink 容量不足返回 `ERR_IO` 且不越界。`rgb_poison` 2：push_row 返回后立即毒化调用方行缓冲，码流不变、计数正确（证明不保留行指针）。
- `rgb_negative` 16：4 尾字节翻转 `ERR_CRC`、尾随 0x00/0xFF `ERR_TRAILING`、截断 1/4/half `ERR_TRUNCATED`、padding 单 bit `ERR_PADDING`、RowSink CRC 失败已回调全部行但未 commit、错误粘滞、仅 finish commit、finish 后 feed `ERR_TRAILING`。
- `rgb_capacity` 4：whole raw−1、row scratch w*ch−1、history 49,151、inputScratch 1,023 全部拒绝且无越界/无 commit。
- `rgb_grammar` 10：手工合法 CRC 流：RGB/RGBA 首行 COPY_UP→`ERR_PREFIX`；RUN 越行→`ERR_RUN`；RGB INDEX 空槽→`ERR_GRAMMAR`；RGBA tab2 索引不匹配→`ERR_GRAMMAR`；RGBA 保留码字 0xF0→`ERR_GRAMMAR`；合法 RUN 行、合法第 2 行 COPY_UP、合法“全 prev 的 MASK 组”（非最短编码）均解码成功。

## 4. P1②：I420 320 full 与 YUVA119 回归（正式平面入口）

### 4.1 I420 0x01：全 320 项 full（此前仅 30 项子集）

- 320 项 = review-rate8 306 + round9 video 14；raw **2,078,679,780 B**，参考流 **618,922,107 B**。
- 每项实际执行：encoder staged 与 history-replay 双变体逐字节 = c99ref12 参考（320/320；320/320），`externalReads==raw`，staged/replay new=0，stage 峰值 229 B / stageData 245 B；解码 9 种 chunk（whole、1、2、3、7、64、random seed 0x1234567、random seed 0x9E3779B9、boundary）×2 输出模式（WholeRaw、RowSink）共 **5,760 次有效解码**全部通过（commit 仅 finish、输出/回调 == raw、guard 完整、new=0、info 与 encoder 一致）；负向：4 尾 CRC 字节翻转 ×320 项（1,280 流）、尾随 0x00/0xA5 ×320（640 流）、截断 1/4/half ×320（960 流）、padding 适用 259 项单 bit 全部拒绝、容量 whole raw−1 / row w−1 / history 65,535 / scratch 1,023 各 320 项全部拒绝且无越界；错误均未 commit。
- Tally：**7363 checks，0 failed**（`actual_manifest` 960、`actual_encode` 2880、`actual_output_stage` 64、`actual_decode` 960、`actual_negative` 1219、`actual_capacity` 1280）。
- 与 stream12 的差异：stream12 全 320 只做 encoder 双变体 + 整块 feed 两模式（另 30 项子集 full）；本轮 **320/320 全部完成 9 chunk×2 模式 + 负向/容量**。

### 4.2 YUVA420P 0x15：119 项 full 回归

- raw **187,906,340 B**，参考流 **21,851,087 B**；encoder staged/replay 119/119、119/119 逐字节 = c99ref12；9 chunk×2 模式 = 2,142 次有效解码全过；CRC 4/项（476 流）、尾随 2/项（238 流）、截断 3/项（357 流）、padding 适用 104 项全部拒绝、容量 4/项（476）全部拒绝；stage 峰值 48 B / stageData 64 B。
- Tally **2905 checks / 0 failed**（manifest 357、encode 1071、output_stage 64、decode 357、negative 461、capacity 476、relabel 119）。relabel 0x15→0x0D 重算 CRC：正式构建下 119/119 `ERR_FLAGS`（旧 0x0D 实验语法只在独立对照二进制）。

### 4.3 运行记录（**不是性能结论**）

| 套件 | 并行 | 墙钟记录 | 备注 |
|---|---|---:|---|
| I420 320 full | 8 分片 | 574.1 s | 期间与 RGB59/RGBA119/YUVA 部分重叠 |
| RGB59 full | 8 分片 | 390.9 s | 与 I420 重叠 |
| RGBA119 full | 8 分片 | 68.2 s | 与 I420 大部分重叠 |
| YUVA119 full | 8 分片 | 29.0 s | 与 I420 重叠 |
| RGBA25 full | 单进程 | 2.6 s（含 RGBA4） | — |
| RGBA4 full | 单进程 | <1 s | — |
| 参考重建（c99ref12 qnref） | 12 线程 | RGB59 28.9 s、RGBA119 13.4 s、RGBA25 1.5 s、RGBA4 0.5 s、YUVA119 9.3 s、I420 50.3 s | 已缓存复用/核验 |

这些只是本轮复跑成本记录，不能作速度/吞吐比较；**最终性能计时结论仅由 perf13 给出**。重测试结束约 04:44 (+08) 后已通知 lead/perf13 CPU 进入静默窗口。

## 5. 正式 unit（5157/0）分类

`workspace 22`、`encoder_roundtrip 648`、`encoder_replay 540`、`decoder_chunks 1080`、`decoder_rowsink 216`、`synthetic_example 4`、`stage_boundary 24`、`output_stage 8`、`row_poison 2`、`negative 16`、`decoder_tentative 2`、`decoder_sticky 4`、`header_errors 12`、`grammar_errors 9`、`decoder_capacity 7`、`flags_classification 4`、`rgb_workspace 23`、`rgb_encoder 1152`、`rgb_chunks 960`、`rgb_rowsink 384`、`rgb_stage 8`、`rgb_poison 2`、`rgb_negative 16`、`rgb_capacity 4`、`rgb_grammar 10`，合计 5157/0。旧对照 `controls_unit_results.csv` 15 类合计 2594/0（stream12 旧单测保持）。

## 6. 实测 workspace（x86-64 WSL GCC 16.2.1，`-std=c++14 -O2`；见 results/workspace.csv）

| 项 | 字节 | 备注 |
|---|---:|---|
| `sizeof(RowEncoder)` / `sizeof(StreamDecoder)` | 456 / 408 | 同 stream12 |
| `sizeof(RgbRowEncoder)` / `sizeof(RgbStreamDecoder)` | 1,696 / 1,664 | 含对象内 QOI 字典/第二表/hint/prev；无内嵌历史/输入 |
| 平面 EncodePlan Yuva15 staged+ostage4096 / replay+ostage4096 | 74,696 / 70,088 | 无 ostage：70,600 / 65,992 |
| 平面 DecodePlan WholeRaw / RowSink(maxW65536) | 1,432 / 132,504 | 同 stream12 |
| RgbEncodePlan RGBA maxW=65536,h=64,ostage4096 | 54,944 | state 1,696 + history 49,152 + out 4,096（对齐） |
| RgbDecodePlan WholeRaw RGBA / RowSink RGBA maxW65536 | 2,688 / 313,984 | state + scratch 1,024；RowSink 再 row 262,144 + history 49,152 |

**不要把总内存写成对象 sizeof**：RGB/RGBA 编码另需调用方 49,152 B 历史（+可选 outputStage）；RowSink 解码另需调用方行 scratch `maxWidth*ch` + 49,152 B 历史 + 1,024 B 输入暂存；WholeRaw 另需整幅 raw。sizeof/plan 依赖 ABI，调用方必须以 `plan()` 结果为准。

## 7. 未完成、限制与诚实边界

1. **无性能/吞吐/RSS/周期/SIMD/CUDA/多线程结论**；逐位读写/逐位 CRC 不是优化实现。最终性能计时仅 perf13；本报告运行秒数仅为复跑记录。
2. **RGB/RGBA 是独立原型入口**，未并入正式平面 `StreamDecoder`：形式平面入口对 0x00/0x24 仍 `ERR_UNSUPPORTED`（P0 分类保持），RGB/RGBA 只能用 `RgbRowEncoder`/`RgbStreamDecoder` 编解码（本轮不合并入口；是否合并留待后续决定）。
3. **解码器不强制最短编码**：按 c99ref12 接受合法非最短流（如全 prev 的 MASK 组、本可 COPY_UP 却用 GW8/MASK）；非法前缀/保留码字/越界 RUN/空 INDEX/tab2 不匹配按表拒绝。
4. **RGB/RGBA 内存合同**：`RgbRowEncoder` 始终要求 49,152 B 历史（即使行字节 >49,152 时 COPY_UP 禁用、历史不写）；`RgbStreamDecoder` RowSink 始终要求 49,152 B 历史与 `w*ch` 行 scratch；WholeRaw 无 decoder 历史。
5. **素材边界**：RGB59 是 round8 holdout 旧设计集（59 项），其记录流为旧 QNRG 容器 SHA，不可与 QNC2 SHA 直接比较（本轮以 c99ref12 QNC2 bytes/payload bits 核对 59/59）；RGBA119/新25/round12 4 与 YUVA119 的 QNC2 SHA 均逐项匹配记录；I420 320 记录只有 bytes/payload bits（无 SHA），本轮核对 320/320。round12 只恢复了 rgba32/i420/alpha/yuva420p raw，**未做 round12 的 RGB24 流**。旧 0x05/0x0D 实际流未重跑。
6. **未实现**：4:2:2、4:4:4、packed/hybrid gap8、SIMD/CUDA、AArch64/其他编译器、多线程；未集成正式 C99/C++ 库；未改 QNC2 规范与 c99ref12（798 行）参考。
7. **环境**：只在 WSL2 x86-64 GCC 16.2.1 C++14（`-O2`，严格警告）实测；sizeof/plan/运行秒数依 ABI/机器/并行度。
8. **对照**：`stream13_controls_test` 是独立二进制（文件内定义宏），正式二进制不定义宏、不链接对照目标文件；对照只跑 unit 2594（实际 0x0D 对照未重跑）。

## 8. 复跑

```sh
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/stream13/run_all.sh
```
`run_all.sh` 构建到 ignored `build-stream13/`（qnref、header_check、check_flags256、正式 stream13_test、独立 stream13_controls_test），先生成 flags/unit/对照，再重建参考流，跑 YUVA119 full、I420 320 full、RGB59 full、RGBA119 full、RGBA25 full、RGBA4 full，最后汇总 `results/summary.json`。完整重跑耗时较长（本轮记录见 §4.3），时间仅作运行记录。

## 9. 结果索引

- [summary.json](results/summary.json) — 全部实际 tally/覆盖/极值汇总
- [flags256.txt](results/flags256.txt) / [flags256.csv](results/flags256.csv) — 256 flags 枚举与差异计数/逐项表
- [unit_results.csv](results/unit_results.csv) — 正式单测 5157/0 分类
- [controls_unit_results.csv](results/controls_unit_results.csv) — 旧对照单测 2594/0
- [workspace.csv](results/workspace.csv) — 实测 sizeof/plan（含 RGB/RGBA）
- [ref_generation_summary.json](results/ref_generation_summary.json) — 参考重编与记录 SHA/bytes 核对
- [actual_i420_full.csv](results/actual_i420_full.csv) — I420 320 full 逐项
- [actual_yuva.csv](results/actual_yuva.csv) — YUVA 119 full 逐项
- [actual_rgb.csv](results/actual_rgb.csv) — RGB59 full 逐项
- [actual_rgba.csv](results/actual_rgba.csv) — RGBA119 full 逐项
- [actual_rgba25.csv](results/actual_rgba25.csv) — RGBA25 full 逐项
- [actual_rgba4.csv](results/actual_rgba4.csv) — round12 RGBA4 full 逐项
- 报告编号：task-71 / tree-0d5c83f0c4888f01 / stream13；正式 codec sha256 `f2687165732d09776fce5476f88b1dc44e7156cf93d60c00b88b90d27863fbe6`。
