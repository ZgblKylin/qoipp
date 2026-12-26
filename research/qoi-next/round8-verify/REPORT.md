# 第八轮独立复核报告（round8-verify，task-40）

- 任务：task-40；Timeline：tree-52c1655084dda56a。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL：`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 范围：旧主集 105 条 RGB24 与 175 条 I420（round6 118 条 + round7 57 条）；第八轮按 review-rate7 口径核对 RGB maskUp 与 I420 up，并独立解析、解码、重编码两套最终实际码流，审计单遍与固定内存。
- 原始数据只在 ignored `bin/`；本目录只保存源码、CSV/JSON 与报告。未执行 git add/commit/stage。

## 0. 结论摘要

1. 独立估算复算与用户 CSV 完全一致：RGB maskUp 105/105 字节相等、105/105 严格小于 QOI ref，合计 556,877,414 B / 654,652,821 B（−14.9355%）；I420 up 175/175 字节相等、169/175 严格小于 QOY ref，合计 419,488,078 B / 527,679,088 B（−20.5032%），剩余六失败为 win07、win08、win09、win10、win12、hphoto01。
2. 两套最终导出的 280 条实际码流全部通过独立解析、逐字节解码与独立重编码：280/280 解码 raw 逐字节相等、280/280 重编码与导出的码流逐字节相等、280/280 实际字节 = 估算列、280/280 尾部声明的 payload_bits 与独立重编码一致；固定开销全部恰好 32 B（20 B 头 + 12 B 尾）。
3. 单遍与固定内存：105 条 RGB 共 198,043 行逐行送入编码器，123,092 次已刷新输出前缀校验 0 失败，编码期间堆分配 0 B；175 条 I420 共 636,109 行按 Y→U→V 顺序各读一次，6,668 次前缀校验 0 失败，编码分配恒为 65,536 + 2·w 字节（最大 80,818 B）。未发现整图预扫描、已写 payload 回填或整图第二遍。
4. 负测试 1,415/1,415 通过：截断、CRC/头 CRC、尾随、补零、位长、非法前缀/COPY_UP 限制、首行 UP、RUN 越行、Rice 一元码越界、非法 QOI 码字等均按规格拒绝并返回对应错误码。

## 1. 估算复算（阶段 1）

独立实现 [estimate_independent.cpp](estimate_independent.cpp) 按 `bin/qoi-next-research/review-rate7/REVIEW.md` 的文字口径重写，不调用、不复制 `rgb.ps1` / `i420.ps1`；驱动 [run_estimate.py](run_estimate.py) 在 WSL g++ 16.2.1、Python 3.14.10、`taskset -c 3` 下运行 280 条 raw，结果见 [estimate_rgb.csv](estimate_rgb.csv)、[estimate_i420.csv](estimate_i420.csv)、[estimate_summary.json](estimate_summary.json)。

### 1.1 RGB maskUp

- 105 行逐行比较 `maskUp`：mismatch = 0；同时独立重算的 QOI ref 与用户 `rgb.csv` 的 `ref` 也 105/105 相等；用户 `ref` 与 `rate8` 上游 bytes 105/105 相等。
- 严格胜 105/105，平 0，负 0；总实际 556,877,414 B，总 ref 654,652,821 B，节省 97,775,407 B，合计比例 −14.935460%。
- 最小相对余量：hgame12 省 190,543 B（1.938%）；下一档 hphoto20 3.010%、hscreen02 4.448%。
- 分组胜出/相对 ref：win 16/16 −22.031%，game 16/16 −9.761%，photo 16/16 −17.266%，hwin 1/1 −22.849%，hscreen 16/16 −16.622%，hgame 16/16 −8.923%，hphoto 24/24 −17.302%。与 REVIEW.md 总表四舍五入值逐格一致。

### 1.2 I420 up

- 175 行逐行比较 `up`：mismatch = 0；同时 `gh16`、`run`、`copy`、`spanBits`、`span` 五列也 175/175 相等；用户 `ref` 与 `rate8` 上游 175/175 相等。
- 严格胜 169/175，平 0，负 6；总实际 419,488,078 B，总 ref 527,679,088 B，节省 108,191,010 B，合计比例 −20.503183%。
- 剩余六失败（实际字节 / ref / 超出）：

| id | up 实际 B | ref B | 超出 B | 相对超出 |
|---|---:|---:|---:|---:|
| win07 | 146,589 | 146,026 | +563 | +0.386% |
| win08 | 58,890 | 51,024 | +7,866 | +15.416% |
| win09 | 79,880 | 77,348 | +2,532 | +3.274% |
| win10 | 107,219 | 106,113 | +1,106 | +1.042% |
| win12 | 111,167 | 109,442 | +1,725 | +1.576% |
| hphoto01 | 82,661 | 74,142 | +8,519 | +11.490% |

- 分组胜出/相对 ref：auto 70/70 −23.137%，win 11/16 −18.594%，hscreen 16/16 −19.677%，game 16/16 −25.076%，hgame 16/16 −25.608%，photo 16/16 −14.953%，hphoto 23/24 −15.154%，hwin 1/1 −23.378%。与 REVIEW.md 总表一致。

口径备注：QOI 像素码字判定中的 delta 与 dr−dg、db−dg 必须按 int8（模 256 有符号）解释，LUMA 判定使用截断后的 dg；这是 `rgb.ps1` 与 QOI 实际编码器的语义，否则 ref 与 maskUp 的字节数会偏大。

## 2. 实际码流独立解析、解码与重编码（阶段 2）

独立实现 [stream_verify_independent.cpp](stream_verify_independent.cpp) 从零解析 QNRG 与 QNY8 的 20 B 头、LSB-first 位流与 12 B 尾，逐字节解码并独立重编码；不包含任何 codec 头文件。**直接以 codec 导出的最终码流为输入**：RGB 读 `bin/qoi-next-research/build-rgb8/streams_rgb24/<id>.rgb8`（105 个，sha256sums.txt 校验通过），I420 读 `bin/qoi-next-research/build-yuv8/streams/main/<id>.yuv8`（175 个，从仓库根 `sha256sum -c` 175/175 OK）。另以 [gen_yuv8_streams.cpp](gen_yuv8_streams.cpp) / `rgb8_cli encode` 从 raw 重新生成的 280 条码流与导出文件 SHA-256 逐一相等（0 差异），两套输入分别由 [verify_exported.py](verify_exported.py) 与 [run_stream_verify.py](run_stream_verify.py) 复核。

### 2.1 逐流核对结果

| 项目 | RGB8 / QNRG | I420 / QNY8 |
|---|---:|---:|
| 流数 | 105 | 175 |
| header 字段检查通过（RGB 另含 header CRC） | 105 | 175 |
| 长度/尾/payload CRC/补零容器检查通过 | 105 | 175 |
| 独立解码成功且 raw 逐字节相等 | 105 | 175 |
| 独立重编码与导出码流逐字节相等 | 105 | 175 |
| 实际字节 = 估算列（maskUp / up） | 105 | 175 |
| 实际总字节 − payload 字节 = 32 B | 105 | 175 |
| 尾部 payload_bits = 独立重编码 payload_bits（且与估算位长一致） | 105 | 175 |
| 对上游 ref 严格胜 / 平 / 负 | 105 / 0 / 0 | 169 / 0 / 6 |

实际总字节：RGB 556,877,414 B（ref 654,652,821 B，−14.935460%）；I420 419,488,078 B（ref 527,679,088 B，−20.503183%）。与估算列及 codec 团队 `rgb8_streams.csv`、`verify.csv` 的逐流 actual/encoded_bytes、payload_bits 比较 mismatch 均为 0。逐流证据见 [stream_verify.csv](stream_verify.csv)、[stream_verify_summary.json](stream_verify_summary.json)、[stream_verify_exported_summary.json](stream_verify_exported_summary.json)。

### 2.2 格式细节、模式与状态

- 固定开销：QNRG 与 QNY8 都是 20 B 头 + payload_bytes + 12 B 尾 = 32 B + ceil(payload_bits/8)。独立解析器对 280/280 验证实际长度等于该恒等式；各流 `actual_bytes − payload_bytes` 均为 32。
- 头部：QNRG 的 magic/version/layout/flags/header_bytes/宽高/前 16 B header CRC 全部核对；QNY8 的 magic/version/layout/flags/reserved/宽高/raw_size 全部核对。Python `zlib.crc32` 作为第二实现抽查 win02 的 QNRG header_crc32、payload_crc32 与 QNY8 的 CRC，均一致。
- 前缀/尾部：QNRG 的 GW8(0)、RUN(10)、MASK(110)、COPY_UP(111) 与短尾 24 bit/px；QNY8 的 LEFT GH16 tag 0–14、扩展 tag15+ext0（RUN 1–256 块 / 4 bit 零块）、tag15+ext1（UP 5 bit 前缀 + GH16 0–14）、短尾 8 bit/样本——全部在 280 条流中独立解析与重编码一致。
- 独立重编码汇总模式计数与 codec 团队汇总逐项相等：
  - RGB：groups 69,328,613；GW8 43,585,928；MASK 13,097,836；COPY_UP 1,874,081；RUN 组 10,770,768（10 bit RUN 码 1,411,150 个）；短尾像素 118,706；变化像素 383,910,316。
  - I420：完整块 81,317,906；LEFT 45,272,211；UP 21,540,385；零残差块 14,505,310；4 bit 短零标签 4,172,488；13 bit RUN 码 788,235；短尾块 132,946（1,077,280 样本）。与 `build-yuv8/results/verify.csv` 对应列总计逐项相等。
- QOI 索引状态同步：独立解码/重编码在 105 条 RGB 流上逐字节一致；重编码在逐像素扫描中按规格对每个变化像素更新 64 槽 color 与 prev（包括 GW8/COPY_UP/RUN/短尾还原的像素），MASK 组内按 INDEX→DIFF→LUMA→RGB 选择码字，证明跨模式的状态同步与 `rgb.ps1` 一致。
- COPY_UP 49152 B 行预算：语料最大宽 7641（row_bytes 22,923 ≤ 49,152）。另用 [copyup_boundary.cpp](copyup_boundary.cpp) 构造 w=16384,h=2（row_bytes 恰好 49,152）与 w=16385,h=2（49,155）两条合成流：前者第 2 行 2048 组全部 COPY_UP（copy_up_groups=2048），后者 copy_up_groups=0；两条 roundtrip 均 exact，独立重编码也逐字节相等。解码端首行 COPY_UP 与超预算 COPY_UP 均返回 ERR_PREFIX（见负测试）。
- 首行 UP 禁用：负测试中合成首行 UP 返回 `up_on_first_row`；175 条实际码流中没有首行 UP，且独立重编码一致。
- Rice/run/UP 扩展：175 条实际流覆盖全部 GH16 tag 与 UP/run 扩展（模式计数如上）；独立重编码逐字节一致，说明标签/位序/一元码/余数位/RUN count 语义一致。

### 2.3 负测试（截断 / CRC / 非法前缀 / 边界）

[negative_tests.cpp](negative_tests.cpp) 仅链接被测 decoder，按 FORMAT.md 自行构造/变异码流；[negative_tests.csv](negative_tests.csv) 记录每条用例的期望/实际错误码。合计 **1,415/1,415 通过**（RGB8 638，YUV8 777）。

| 类别 | RGB8 | YUV8 | 结果 |
|---|---:|---:|---|
| 截断（小流全前缀长度 + 大流边界） | 44 | 58 | 全部拒绝 |
| 单 bit 翻转（小流全位扫 + 大流 300 抽样） | 572 | 692 | 全部拒绝 |
| 尾随字节 | 2 | 2 | RGB ERR_TRAILING；YUV length_mismatch |
| 头字段/头 CRC | 8 | 9 | ERR_HEADER_CRC/ERR_MAGIC/…；YUV 对应字段错误码 |
| 补零非零 | 1 | 1 | ERR_PADDING / nonzero_padding |
| payload_bits 语义 | 2 | 1 | ERR_BITS / bit_length_mismatch |
| 尾部字段/CRC | 0 | 4 | crc_mismatch / length_mismatch |
| 语法/非法前缀 | 5（COPY_UP 首行、超预算、RUN 越界、QOI 0xFF/空槽 INDEX） | 7（UP 首行、嵌套 tag15、RUN 越行×2、overlong_unary、u_out_of_range、truncated_payload） | 对应错误码 |
| 容量 | 2 | 0 | ERR_CAPACITY（含 raw_len 报告） |
| 合法正例 | 1 | 1 | OK 且像素/raw 逐字节正确 |

另有 info/基线行计入通过数。经验证的错误码：RGB `ERR_MAGIC/ERR_HEADER_CRC/ERR_VERSION/ERR_LAYOUT/ERR_FLAGS/ERR_HEADER_BYTES/ERR_DIMENSIONS/ERR_TRUNCATED/ERR_TRAILING/ERR_PAYLOAD_CRC/ERR_PADDING/ERR_BITS/ERR_PREFIX/ERR_RUN/ERR_QOI_CODE/ERR_CAPACITY`；YUV `truncated_stream/length_mismatch/crc_mismatch/bad_magic/bad_version/unsupported_layout/unsupported_flags/bad_reserved/bad_dimensions/dimension_limit/capacity_exceeded/raw_size_mismatch/nonzero_padding/bit_length_mismatch/up_on_first_row/illegal_nested_tag/run_crosses_row/overlong_unary/u_out_of_range/truncated_payload`。

## 3. 单遍与固定内存审计（阶段 3）

### 3.1 源码审计

**RGB8 / QNRG（`research/qoi-next/rgb8/qn_rgb8.hpp`）**

- `Encoder` 是值类型、无 STL 容器、无堆分配：实测 `sizeof(qnrgb8::Encoder) = 53,776 B`。其中 `history_[49152]`（仅当 row_bytes ≤ 49152 时在每行结束后复制当前行）、输出暂存 `obuf_[4096]`、`color_[64]`（256 B）、prev/left/pending RUN/计数/CRC/统计等；无图像数组。
- 编码 API 为 `begin(Sink,w,h)` → 每行 `push_row(row,row_bytes)` → `finish()`。单次调用只拿到一行指针；不接收整图指针，也没有任何后续行读取。输出 Sink 只有 `write(ctx,data,len)` 回调，无 seek/回退覆盖接口；载荷位、payload CRC 增量累计，`finish()` 最后写 12 B 尾。
- `push_row` 逐行即时组码；`run_pending` 只保存 1–256 组的待写计数（有限状态），不缓存整图；行尾 short tail 直接写 24 bit/px；历史仅保留上一行（≤49152 B）。
- `decode()` 内部 `history[49152]` + `color[64]` + BitReader 为固定工作状态；输出写入调用方提供的 raw 缓冲（W·H·3 字节，属于解码输出，不是内部预扫描）。win02 实测 decode 期间堆分配 0 B。快路径先校验尾长度/CRC/补零再按 `payload_bits` 定位流解码；长度关系异常时才走按语法定界的错误分类路径，不预读整图。

**YUV8 / QNY8（`research/qoi-next/yuv8/src/yuv8_codec.hpp`）**

- `encodeI420` 只保留 `prevRow(w)`、`curRow(w)` 两条行缓冲（2·w 字节，w ≤ 65536）与 `PayloadWriter` 的固定 64 KiB 输出缓冲；无索引表、无整图缓冲。默认 `CodecLimits`：`max_dimension=65536`，`max_raw_bytes=256 MiB`。由此编码工作内存上界约 2·65536 + 65536 = 196,608 B 加少量栈状态，与高度无关。
- 实测（global operator new 计数）：175/175 条编码恰好 3 次堆分配，字节数 = 65,536 + 2·w；最大 w=7641 时为 80,818 B。行缓冲在每行后交换，位写入为 LSB-first 流式；`ByteSink` 只有 `write`，无 seek/覆盖；CRC 先覆盖 20 B 头，再逐块覆盖 payload，最后覆盖尾前 8 B，尾最后 4 B 为 CRC。
- `decodeI420` 同样只分配 `prevRow(w)`、`curRow(w)` 两条行缓冲（win02 w=800 实测 1,600 B），通过 `ByteSink` 逐行输出，BitReader 仅向前读取；无整图缓冲。
- 测试工具 `yuv8_tool verify` 的编排层会 `readFileBytes` 整条 raw（测试夹具），但 codec API `encodeI420` 只经 `RowSource` 逐行读取；RGB CLI 的 encode 用 `std::fread` 单行循环 `push_row`，不加载整张 raw 到编码器。上述 CLI 读入方式不改变 codec API 的单遍/固定内存结论，报告分别列明。

### 3.2 运行时单遍/内存观测

[single_pass_audit.cpp](single_pass_audit.cpp) 用受控 RowSource/Sink/Observer、保护页行缓冲（行尾下一页 `PROT_NONE`，push_row 后立即 0xAA 毒化可复用行）、全局 `operator new` 计数，对 280 条导出码流实际 encode：

| 指标 | RGB8（105 条） | I420（175 条） |
|---|---:|---:|
| 行数/应读行数 | 198,043 / 198,043 | 636,109 / 636,109 |
| 行顺序、逐行读一次 | 105/105 | 175/175（header→每行 onRowRead→onRowEncoded→tail，Y→U→V） |
| 已刷新输出前缀校验（累计步骤） | 123,092 次，失败 0 | 6,668 次，失败 0 |
| 编码结束输出 == 导出码流 | 105/105 | 175/175 |
| 尾部 payload_bits 与导出流声明一致 | 105/105 | 175/175 |
| 编码期间堆分配实测 | 0 B（count 0） | 65,536 + 2·w，175/175 相等；最大 80,818 B；count 3 |
| `begin` 后至首行前已输出字节 | 0（头停在 4096 B 暂存区，随首轮载荷刷出；最终首 20 B 为 QNRG 头） | 0（先 write 20 B 头，再写载荷） |
| 前缀/尾/头顺序 | 输出只追加，前缀恒等；尾由 finish 末尾写 | 首写 20 B 头；最后写 12 B 尾；Observer 顺序 175/175 |

逐流观测见 [single_pass_audit.csv](single_pass_audit.csv)。行列口径：RGB 的 `rows_order_ok`/`tail_last` 由受控驱动保证（逐行调用 h 次且 Sink 只追加，finish 在最后调用），核心证据是 `stream_equal` 与逐字节重编码；I420 由 Observer 事件序列独立判定。

### 3.3 解码分配测量（win02，非全量）

- RGB8 800×548：`qnrgb8::decode` 堆分配 0 B、`rawlen=1,315,200`；内部固定栈状态 `history[49152]` + `color[64]`（256 B）+ 少量标量。
- I420 800×548：`yuv8::decodeI420` 堆分配 1,600 B（=2·800，两行缓冲），输出 657,600 B 由外部 `ByteSink` 逐行接收（1,096 行）。

## 4. 实测确认 / 未确认 / 差异

### 4.1 实测确认

- 105 RGB maskUp 与 175 I420 up 的逐流字节、胜负、总比与用户 `rgb.csv`/`i420.csv` 逐项相等；175/175 I420 的 `gh16/run/copy/spanBits/span` 也相等。
- 最终导出的 280 条实际码流：280/280 头部字段、容器长度/CRC/补零通过；280/280 独立解码 raw 逐字节相等；280/280 独立重编码与导出流逐字节相等；280/280 实际字节 = 估算列；280/280 固定开销 = 32 B。
- RGB 105/105 胜、总 −14.935460%；I420 169/175 胜、总 −20.503183%；六失败及超出字节数如上。
- 模式计数：RGB 与 YUV8 的独立重编码汇总与 codec 团队汇总逐项相等（见 2.2）。
- COPY_UP 预算边界（49152 允许 / 49155 禁用）编码、解码、独立重编码通过；首行 COPY_UP 与超预算 COPY_UP 被拒绝为 ERR_PREFIX。
- 负测试 1,415/1,415 通过，截断、单 bit 翻转、CRC、非法前缀/标签、RUN/UP/Rice 边界均拒绝且错误码符合 FORMAT.md；两个合法正例通过。
- 单遍/固定内存：280/280 逐行输入、前缀 0 失败、无回填证据；编码堆分配处于源码推导上界，RGB 为 0 B，YUV 为 65,536+2·w B。

### 4.2 未确认（范围外或未做到穷尽）

- 本次只复核旧主集 105 RGB + 175 I420；未纳入 round8 新留出 59 条、NV12、alpha、速度/时延或多平台（ARM/大端/32 位）验证。
- 未重跑 codec 团队自有的全部单元/边界/错误测试条目（其报告中的 3105 checks、917 boundary、5664 errors 等数值未逐条复验）；本次独立执行的是上述 1,415 条负测试与 280 条真实流转码。
- RGB8 解码 API 需要调用方提供整幅 raw 输出缓冲（W·H·3）；固定内存结论针对内部工作状态，不代表解码输出可以常量内存完成；当前 QNRG API 没有逐行输出回调。YUV8 解码有逐行 `ByteSink` 输出。
- 内存测量基于 global `operator new` 计数 + 源码推导，不是 OS RSS/硬件计数器；默认 limits 下 196,608 B 是工作缓冲推导上界，未在 65536 最大宽度实测。
- 负测试为定向构造 + 小流全 bit 翻转 + 大流 300 抽样，不是完整空间 fuzz/形式化验证；解码器错误分类路径（如长度关系异常时的回退路径）只覆盖构造样例，未穷遍。
- 实际码流验证是标量参考实现在 WSL x86-64/g++ 16.2.1 的构建；未验证其他编译器/平台或 alpha 扩展。

### 4.3 差异

- 在主集 280 条流、估算列、实际字节、32 B 固定开销、独立解码/重编码、模式计数与负测试范围内：**未发现差异**（mismatch 0）。

## 5. 文件与复现

本目录文件：

- 估算：[estimate_independent.cpp](estimate_independent.cpp)、[run_estimate.py](run_estimate.py)、[estimate_rgb.csv](estimate_rgb.csv)、[estimate_i420.csv](estimate_i420.csv)、[estimate_summary.json](estimate_summary.json)。
- 码流独立复核：[stream_verify_independent.cpp](stream_verify_independent.cpp)、[run_stream_verify.py](run_stream_verify.py)、[verify_exported.py](verify_exported.py)、[gen_yuv8_streams.cpp](gen_yuv8_streams.cpp)、[stream_verify.csv](stream_verify.csv)、[stream_verify_summary.json](stream_verify_summary.json)、[stream_verify_exported_summary.json](stream_verify_exported_summary.json)。
- 负测试：[negative_tests.cpp](negative_tests.cpp)、[negative_tests.csv](negative_tests.csv)。
- 单遍/内存：[single_pass_audit.cpp](single_pass_audit.cpp)、[single_pass_audit.csv](single_pass_audit.csv)、[copyup_boundary.cpp](copyup_boundary.cpp)。
- 过程进度草稿已在收尾清理；本报告与同目录 CSV/JSON/源码为保留证据。

复现（WSL，CPU3）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
mkdir -p bin/qoi-next-research/round8-verify
g++ -O2 -std=c++17 -o bin/qoi-next-research/round8-verify/estimate_independent research/qoi-next/round8-verify/estimate_independent.cpp
taskset -c 3 python3 research/qoi-next/round8-verify/run_estimate.py
g++ -O2 -std=c++17 -o bin/qoi-next-research/round8-verify/stream_verify_independent research/qoi-next/round8-verify/stream_verify_independent.cpp
g++ -O2 -std=c++17 -I research/qoi-next/yuv8/src -o bin/qoi-next-research/round8-verify/gen_yuv8_streams research/qoi-next/round8-verify/gen_yuv8_streams.cpp
taskset -c 3 python3 research/qoi-next/round8-verify/run_stream_verify.py all
taskset -c 3 python3 research/qoi-next/round8-verify/verify_exported.py
g++ -O2 -std=c++20 -I research/qoi-next/rgb8 -I research/qoi-next/yuv8/src -o bin/qoi-next-research/round8-verify/negative_tests research/qoi-next/round8-verify/negative_tests.cpp
taskset -c 3 bin/qoi-next-research/round8-verify/negative_tests research/qoi-next/round8-verify/negative_tests.csv bin/qoi-next-research/build-rgb8/streams_rgb24/win02.rgb8 bin/qoi-next-research/build-yuv8/streams/main/win02.yuv8
g++ -O2 -std=c++20 -I research/qoi-next/rgb8 -I research/qoi-next/yuv8/src -o bin/qoi-next-research/round8-verify/single_pass_audit research/qoi-next/round8-verify/single_pass_audit.cpp
taskset -c 3 bin/qoi-next-research/round8-verify/single_pass_audit bin/qoi-next-research/round8-verify/stream_manifest_exported.tsv research/qoi-next/round8-verify/single_pass_audit.csv
g++ -O2 -std=c++17 -I research/qoi-next/rgb8 -o bin/qoi-next-research/round8-verify/copyup_boundary research/qoi-next/round8-verify/copyup_boundary.cpp
```

原始 raw 位于 ignored `bin/qoi-next-research/data/round6/raw` 与 `round7/raw`；独立生成的码流副本位于 ignored `bin/qoi-next-research/round8-verify/streams/`，导出码流位于 `bin/qoi-next-research/build-rgb8/streams_rgb24/` 与 `bin/qoi-next-research/build-yuv8/streams/main/`；中间编译物与日志均在 ignored `bin/qoi-next-research/round8-verify/`。
