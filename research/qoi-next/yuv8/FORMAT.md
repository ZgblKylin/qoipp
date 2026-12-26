# YUV8 I420 无损码流格式（研究码流）

YUV8 是面向 I420 的逐行无损码流：每个完整 16 样本块在定宽 GH16 与 Rice k=0…6 中选择最短者，行内零残差完整块使用短零块或 13 bit RUN，非零完整块可相对上一行同位置样本重算残差并选用 UP。格式只描述 I420，不包含 alpha，也不与 QOI、QOY 的文件格式互通。实现位于 `src/yuv8_codec.hpp`，命令行与测试位于 `src/yuv8_tool.cpp`。

## 1. 文件总体布局

码流由 20 B 头、按位打包的载荷、12 B 尾组成，固定开销为 32 B。总长度为 `32 + ceil(payload_bits / 8)`。所有多字节整数均为小端无符号整数，位流在字节内最低位优先（bit 0 先写）。

### 1.1 头（20 B）

| 偏移 | 长度 | 字段 | 取值 |
|---|---:|---|---|
| 0 | 4 | magic | ASCII `QNY8`，字节为 `51 4E 59 38` |
| 4 | 1 | version | 固定为 1 |
| 5 | 1 | layout | 固定为 0，表示 I420 |
| 6 | 1 | flags | 固定为 0，未知位一律拒绝 |
| 7 | 1 | reserved | 固定为 0 |
| 8 | 4 | width | 亮度宽 `w`，必须大于 0 |
| 12 | 4 | height | 亮度高 `h`，必须大于 0 |
| 16 | 4 | raw_size | 解码原始数据字节数 `w*h + 2*ceil(w/2)*ceil(h/2)` |

### 1.2 尾（12 B，位于整个码流末尾）

| 相对尾部偏移 | 长度 | 字段 | 取值 |
|---|---:|---|---|
| 0 | 4 | payload_bits | 载荷的有效位数，不含末尾补零 |
| 4 | 4 | total_bytes | 整个码流的字节数，含头、载荷的完整字节与尾 |
| 8 | 4 | crc32 | 对 `[0, total_bytes - 4)` 的 CRC-32 |

CRC 采用 CRC-32/ISO-HDLC（反射多项式 `0xEDB88320`，初值 `0xFFFFFFFF`，结果异或 `0xFFFFFFFF`）。参与校验的字节包括 20 B 头、载荷的所有整字节（含最后一个字节中未使用的补零位）以及尾的前 8 B。尾的最后 4 B 不参与校验。

载荷占用 `ceil(payload_bits / 8)` 个整字节，起始于偏移 20；最后一个载荷字节中高于 `payload_bits % 8` 的未使用位必须为 0（`payload_bits % 8 == 0` 时没有补零位）。

### 1.3 原始 I420 布局

编码输入与解码输出均为连续的平面布局：先 `Y`（`w × h`），再 `U`（`cw × ch`），再 `V`（`cw × ch`），其中 `cw = (w + 1) / 2`、`ch = (h + 1) / 2`。每个平面按行优先遍历：`y = 0…ph-1`，每行 `x = 0, 16, 32, …`。三个平面依次独立编码，每个平面的第一行都不使用 UP。

## 2. 载荷语法

载荷由三个平面的行序列组成，没有额外对齐。末尾由 4 位对齐以整字节为单位补零，不属于令牌。下面把一个平面内当前行宽度记作 `pw`、高度记作 `ph`；`s[i]` 表示当前行在 `x+i` 的样本，`a[i]` 表示上一行同位置的样本。

### 2.1 行内分块与短尾

每行按 16 样本对齐切分。最后不足 16 样本时只可能是该行的短尾块（`rem = 1…15`）：先结束待写的 RUN，再按顺序写 `rem` 个原始 8 bit 样本；短尾不参与预测、不使用标签，也不允许 UP。短尾只出现在行末，每个平面每一行至多一个。

完整块（`rem == 16`）按以下顺序处理：

1. 计算 16 个左残差 `dL[i] = (s[i] - prev) mod 256`，其中 `x == 0` 时 `prev = 0`，否则 `prev = s[i-1]`。
2. 计算 16 个上残差 `dU[i] = (s[i] - a[i]) mod 256`；第一行没有上残差，不参与 UP。
3. 有符号差值取 `int8_t` 后做 ZigZag：`u = 2*d`（`d >= 0`）或 `u = -2*d - 1`（`d < 0`），因此 `u ∈ [0, 255]`。记左残差 ZigZag 序列为 `uL`，上残差序列为 `uU`。
4. 若 `uL` 全部为 0（该块所有样本等于前一样本；`x == 0` 时前一样本为 0），该块是零残差完整块，进入行内零块游程，不立即写任何位。
5. 否则先结束行内待写 RUN，再按 2.3 比较 LEFT 与 UP 的位数并写出一个完整块。

### 2.2 GH16 完整块

GH16 块以 4 bit 标签开头，后面接 16 个样本的 `u` 序列。标签与有效载荷如下：

| 4 bit 标签 | 名称 | 含义与载荷 |
|---|---|---|
| 0–7 | 定宽 W | 每样本定宽 `W = {0, 2, 3, 4, 5, 6, 7, 8}` bit，按样本顺序写 16 个 `u`。|
| 8–14 | Rice k | `k = tag - 8`；每样本先写 `q = u >> k` 个 0 bit，再写 1 bit；随后若 `k > 0`，写 `u` 的低 `k` bit。|
| 15 | 扩展 | 只允许在完整块顶层使用，见 2.3、2.4。在 UP 内部的标准 GH16 块中禁止出现。|

定宽标签 1 对应 `W = 2`，没有 1 bit 宽。定宽 `W = 0` 的块只有 4 bit 标签，表示 16 个残差全为 0；它既用于短 RUN 的零块，也用于 UP 后全零的残差。

设 `m = OR(u[i])`，`W = widthOf(m)`：`m == 0` 时 `W = 0`；`m < 4` 时 `W = 2`；`m < 8` 时 3；`m < 16` 时 4；`m < 32` 时 5；`m < 64` 时 6；`m < 128` 时 7；否则 8。

块模式的选择只取决于 `u` 序列的位数：定宽代价为 `16 * W`，Rice k 的代价为 `16 * (1 + k) + sum(u[i] >> k)`。整块 GH16 码长 `H(u) = 4 + min(16*W, 全部 Rice k 的代价)`。定宽与 Rice 并列时选定时宽；Rice 之间并列时选较小的 `k`。码流本身只由标签和载荷决定，解码按标签还原。

### 2.3 行内零残差 RUN

连续出现的零残差完整块在当前行内累计为 `n`；遇到非零完整块、短尾或行末时结束该段。结束方式如下：

- 先从 `n` 中按 256 块为单位写 13 bit RUN：4 bit 标签 `1111`，随后 1 bit `0`，再写 8 bit `count - 1 = 255`，表示 256 个零块。每 256 块重复一次。
- 剩余 `r = n % 256`：若 `0 < r <= 3`，写成 `r` 个独立的 4 bit 定宽 0 块（`0000`）；若 `r >= 4`，写一个 13 bit RUN：`1111`、`0`、`count - 1 = r - 1`（8 bit 小端位序）。
- `n == 0` 不写任何位。行的待写 RUN 在行末、短尾之前或非零完整块之前结束，禁止跨行。

RUN 的位数因此为 `Run(n) = floor(n / 256) * 13 + min((n % 256) * 4, 13)`。解码中 4 bit `0000` 按定宽 0 的 GH16 完整 LEFT 块还原：16 个样本全部等于前一样本（`x == 0` 时为 0）。解码器必须检查 13 bit RUN 的 `count` 不超过当前行从当前位置起剩余的完整块数；否则拒绝为 `run_crosses_row`。

### 2.4 UP 预测块与选择

对非零左残差的完整块，设 `H_L = H(uL)`。当 `y > 0` 时计算上残差的 `H_U = H(uU)`；仅当 `H_U + 5 < H_L` 时选用 UP，否则写 LEFT（并列时选 LEFT）。第一行 `y == 0` 一律写 LEFT。

- LEFT：直接写一个标准 GH16 块，载荷为 `uL`。
- UP：先写 5 bit 前缀 `1111`（标签 15）后接扩展位 `1`，再写一个 4 bit 标签在 0–14 范围内的标准 GH16 块，载荷为 `uU`。UP 块总代价为 `5 + H_U`。上残差全零时，该 GH16 块是定宽 0，UP 总代价为 `5 + 4 = 9` bit；格式没有独立的 5 bit COPY 令牌。

解码 UP 时逐样本使用上一行同位置样本作为预测：`d = unzigzag(u)`，`s[i] = (a[i] + d) mod 256`。解码 LEFT 时以当前行前一样本作为预测：`prev = (x == 0 ? 0 : s[x-1])`，`s[i] = (prev + d) mod 256`，并在块内更新 `prev`。`unzigzag(u) = (u >> 1) ^ -(u & 1)`，结果位于 `[-128, 127]`；加法按字节模 256。

## 3. 单遍编码与固定内存

编码器先写 20 B 头并初始化流式 CRC，再按 `Y → U → V` 的顺序逐行读取原始数据。每个平面只保留两条行缓冲：上一条行与当前行，各 `w` 字节（色度宽度不超过亮度宽度）。编码器读入一行后立即按块写载荷，随后交换行缓冲；不读取后续行，不做整图预扫描，也不回填任何已写位。载荷输出使用 64 KiB 固定写缓冲，缓冲满时顺序刷新到只接受 `write` 的 `ByteSink`；没有 seek 或覆盖接口。载荷结束并刷新后依次写尾的前 8 B、用流式 CRC 结果写最后 4 B。整帧最多额外保留 `2*w` 字节行缓冲与 64 KiB 输出缓冲，与像素总数无关。

解码器同样只使用两条 `w` 字节行缓冲，按 `Y → U → V` 逐行还原并通过 `ByteSink` 顺序输出；位读取器只向前消费载荷，不访问头之前或尾之后的内容。尾中的 `payload_bits` 决定可读的最高位；解码结束必须恰好消费全部 `payload_bits` 位，且最后字节的未使用高位为 0。

## 4. 解码校验

解码器按以下顺序校验，任何失败都返回 `CodecError` 并带错误码：

1. 长度不足 32 B 时为 `truncated_stream`；尾部 `total_bytes` 不等于实际字节数为 `length_mismatch`；`20 + ceil(payload_bits/8) + 12` 不等于实际字节数也为 `length_mismatch`。
2. CRC-32 不匹配为 `crc_mismatch`。该检查覆盖整段头和载荷，因此头或载荷的任何位翻转都会先被 CRC 拒绝。
3. 依次检查 `bad_magic`、`bad_version`、`unsupported_layout`、`unsupported_flags`、`bad_reserved`；`width == 0` 或 `height == 0` 为 `bad_dimensions`。
4. 尺寸超过 `CodecLimits::max_dimension` 为 `dimension_limit`；计算得到的原始字节数超过 `max_raw_bytes` 为 `capacity_exceeded`；头中 `raw_size` 与几何计算不符为 `raw_size_mismatch`。默认限制为 `max_dimension = 65536`、`max_raw_bytes = 256 MiB`。
5. 载荷在 `payload_bits` 位边界处严格截断：读取超过该边界为 `truncated_payload`。
6. 语法检查：第一行出现 UP 为 `up_on_first_row`；UP 内部的 GH16 标签为 15 时 `illegal_nested_tag`；RUN 覆盖范围超过当前行剩余完整块为 `run_crosses_row`；Rice 一元码连续 0 超过 255 个为 `overlong_unary`；Rice 还原值超过 255 为 `u_out_of_range`。
7. 解码完全部几何块后，消费位数不等于 `payload_bits` 为 `bit_length_mismatch`；末尾补零位非 0 为 `nonzero_padding`。

编码端在收尾处检查 `payload_bits <= UINT32_MAX`（`payload_too_large`）与总长度 `<= UINT32_MAX`（`stream_too_large`）；头中 `raw_size` 用 32 bit 保存，`checkedGeometry` 将超出 32 bit 的原始尺寸拒绝为 `size_overflow`。

## 5. 与 `review-rate7/i420.csv` 的 `up` 列关系

`bin/qoi-next-research/review-rate7/i420.ps1` 的 `res[2]` 按下列规则累计位数：零残差完整块按 `Run(n)`；非零完整块按 `Run(n) + min(H_L, H_U + 5)`；短尾按 `8*rem`；每平面每行结束后冲刷 `Run(n)`。YUV8 的载荷位数逐位与该口径一致，因此 `实际字节数 = 32 + ceil(payload_bits / 8)` 等于该脚本的 `up` 列。

YUV8 不实现 `i420.ps1` 中的 `copy` 列（对上行相同的零残差块使用 5 bit）与 `span` 列（17 bit 跨行零块段），也不改变 `gh16`、`run`、`w8` 列的独立含义。

## 6. 命令行

构建：`g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -o ../../../../bin/qoi-next-research/build-yuv8/yuv8_tool yuv8_tool.cpp`（在 `src/` 下；二进制位于 ignored 的 `bin/qoi-next-research/build-yuv8/`）。`src/run_all.sh` 会先创建输出目录并按相同参数编译。

| 子命令 | 用途与主要参数 |
|---|---|
| `verify` | 读取主集 `i420.csv`、`streams.csv`、`holdout_actual.csv` 与 round6/round7 raw，输出逐流 CSV、模式统计、trace；`--trace-item win07 --trace-events ...` 写出单遍事件日志。 |
| `round8` | 读取 round8 的 `dataset_items.csv`、`upstream_baseline.csv` 与 raw，输出逐流 CSV、模式统计、trace，`--dump-dir` 导出实际码流。 |
| `dump-main` | 重新按主集清单编码并写出 175 条 `.yuv8` 码流。 |
| `encode` | `--raw <raw> --width W --height H --out <stream>`，从一条 I420 raw 生成码流。 |
| `decode` | `--stream <stream> --out <raw>`，解码并校验一条码流。 |
| `bench` | 对主集逐流测量标量编码/解码最小耗时，输出 `bench.csv`。 |
| `boundary` | 正阈值、奇数宽高、布局与头尾检查。 |
| `errors` | 合成流穷举、定向结构错误与 175 条真实流的采样损坏检查。 |

所有重计算与计时命令在 WSL 中用 `taskset -c 2` 绑定 CPU2。完整复跑方式见 `src/run_all.sh`；结果与汇总位置见 `REPORT.md`。
