# YUV9 I420 可开关无损码流格式（研究码流）

YUV9 在 YUV8 的 I420 帧内 GH 块、行内零残差 RUN、块级 LEFT/UP 之上增加三个彼此独立的开关：短尾 GH（`SHORT_TAIL_GH`）、标签 14 截断 Rice（`TAG14_TRUNCATED_RICE`）与整行 COPY（`ROW_COPY`）。码流格式只覆盖 I420，不含 alpha、RGB24、NV12，也不与 QOI、QOY 互通。位级定义以本文件为准；实现位于 `src/yuv9_codec.hpp`，命令行与测试位于 `src/yuv9_tool.cpp`。

## 1. 容器

码流由 20 B 头、按位打包的载荷、12 B 尾组成，固定开销 32 B。总长度为 `32 + ceil(payload_bits / 8)`。所有多字节整数均为小端无符号整数；位流在字节内最低位优先（bit 0 先写）。

### 1.1 头（20 B）

| 偏移 | 长度 | 字段 | 取值 |
|---|---:|---|---|
| 0 | 4 | magic | ASCII `QNY9`，字节为 `51 4E 59 39` |
| 4 | 1 | version | 固定为 2 |
| 5 | 1 | layout | 固定为 0，表示 I420 |
| 6 | 1 | flags | bit0=`SHORT_TAIL_GH`（1），bit1=`TAG14_TRUNCATED_RICE`（2），bit2=`ROW_COPY`（4）；取值 0…7，其余位必须为 0 |
| 7 | 1 | reserved | 固定为 0 |
| 8 | 4 | width | 亮度宽 `w`，必须大于 0 |
| 12 | 4 | height | 亮度高 `h`，必须大于 0 |
| 16 | 4 | raw_size | 解码原始字节数 `w*h + 2*ceil(w/2)*ceil(h/2)` |

`flags` 是自描述的：解码器按头内 flags 选择语法。未知 flags 位返回 `unsupported_flags`。旧 `QNY8`/version 1 码流在本解码器中被 `bad_magic` 拒绝；旧 YUV8 解码器看到 `QNY9` 同样以 `bad_magic` 拒绝。flags=0 的载荷与 YUV8（旧格式的 `up` 列）逐位相同。

### 1.2 尾（12 B，位于整个码流末尾）

| 相对尾部偏移 | 长度 | 字段 | 取值 |
|---|---:|---|---|
| 0 | 4 | payload_bits | 载荷的有效位数，不含末尾补零 |
| 4 | 4 | total_bytes | 整个码流的字节数，含头、载荷整字节与尾 |
| 8 | 4 | crc32 | 对 `[0, total_bytes - 4)` 的 CRC-32 |

CRC 采用 CRC-32/ISO-HDLC（反射多项式 `0xEDB88320`，初值 `0xFFFFFFFF`，结果异或 `0xFFFFFFFF`）。覆盖范围包括 20 B 头、全部载荷整字节（含最后一个字节中的补零位）以及尾的前 8 B；尾的最后 4 B 不参与校验。载荷占用 `ceil(payload_bits / 8)` 个整字节，位于偏移 20；最后载荷字节中高于 `payload_bits % 8` 的未使用位必须为 0。

### 1.3 原始布局与遍历

编码输入与解码输出为连续 I420：先 `Y`（`w × h`），再 `U`（`cw × ch`），再 `V`（`cw × ch`），`cw = (w + 1) / 2`、`ch = (h + 1) / 2`。每个平面按行优先遍历 `y = 0…ph-1`，行内 `x = 0, 16, 32, …`。

## 2. 载荷语法

记 `pw` 为当前平面行宽、`ph` 为平面高；`s[i]` 为当前行 `x+i` 的样本，`a[i]` 为上一行同位置样本。`n = min(16, pw - x)` 是当前块长度。

### 2.1 整行 COPY（flags bit2）

当 `ROW_COPY=1` 时，每个平面除第一行外，每行在写入任何块或 RUN 之前先写 1 bit：当前整行与上一行逐样本相同写 `1`，该行不再写任何其他位（解码器直接把上一行复制为当前行）；不相同写 `0`，随后按通常规则编码该行。每个平面的第一行 `y=0` 不写该位；`ROW_COPY=0` 时没有行标志位。编码器只能在读入当前行并完成与已缓存上一行的比较后写该位，禁止重读输入或回填。

### 2.2 行内零残差 RUN 与短尾

对每个完整 16 样本块计算左残差 `uL`（定义见 2.4）。若 `n == 16` 且 `uL` 的 16 个值全为 0（所有样本等于前一样本；`x == 0` 时前一样本为 0），该块是零残差完整块，记入当前行的连续计数 `nRun`，不立即写位。

遇到非零完整块、短尾或行末时结束 RUN：

- 每 256 个零块写一个 13 bit RUN：4 bit 标签 `1111`、1 bit 扩展位 `0`、8 bit `count - 1 = 255`，表示 256 块；重复到剩余不足 256。
- 剩余 `r = nRun % 256`：若 `0 < r <= 3`，写 `r` 个独立的 4 bit 定宽 0 标签 `0000`；若 `r >= 4`，写一个 13 bit RUN：`1111`、`0`、`count - 1 = r - 1`（8 bit）。
- `nRun == 0` 不写位。RUN 禁止跨行，也禁止包含短尾。

RUN 位数 `Run(n) = floor(n/256)*13 + min((n%256)*4, 13)`。

行末剩余 `rem = pw - x ∈ 1…15` 为短尾：

- `SHORT_TAIL_GH=0`：先结束待写 RUN，然后按顺序写 `rem` 个原始 8 bit 样本；短尾不参与预测、不使用标签，也无 UP。
- `SHORT_TAIL_GH=1`：先结束待写 RUN；短尾作为长度 `n = rem` 的 GH 块（见 2.3）编码，`y=0` 只能 LEFT，`y>0` 可与 UP 比较。即使短尾的左残差全为 0，也正常写标签/载荷，不计入 RUN，也不写原值。

### 2.3 GH 块（长度 n，1…16）

`u[0..n-1]` 是 ZigZag 后的残差（LEFT 或 UP 残差，定义见 2.4）。普通完整块 `n=16`；当 `SHORT_TAIL_GH=1` 时短尾也使用本节的公式，仅把 16 换成 `n`。

令 `m = OR(u[i])`，`W(m)` 取值为：`m==0` 时 0；`m<4` 时 2；`m<8` 时 3；`m<16` 时 4；`m<32` 时 5；`m<64` 时 6；`m<128` 时 7；否则 8。

每个块的载荷长度比较以下候选（均为不含标签的载荷位数）：

- 定宽：`n * W(m)` bit；写 4 bit 标签 `0…7`，分别对应 `W = 0, 2, 3, 4, 5, 6, 7, 8`，随后按样本顺序写 `n` 个 `W` bit 值。`W=0` 时没有后续位。
- Rice `k`：`n * (1 + k) + sum_i(u[i] >> k)` bit；写 4 bit 标签 `8 + k`。对每个样本写 `q = u[i] >> k` 个 0、再写 1 bit；若 `k > 0`，再写 `u[i]` 的低 `k` bit（LSB-first）。
- 当 `TAG14_TRUNCATED_RICE=0`：可用 `k=0…6`（标签 `8…14`），其中 `k=6` 即标签 14 的普通 Rice。
- 当 `TAG14_TRUNCATED_RICE=1`：保留 `k=0…5`（标签 `8…13`），原 `k=6` 被标签 14 的截断 Rice 取代：每个样本 `u`，若 `u<4`，写 `u` 个 0 后写 1 bit（共 `u+1` bit）；若 `u>=4`，写 4 个 0 后写 8 bit 的 `u`（LSB-first，共 12 bit）。标签 14 的载荷位数是 `sum_i(u[i]<4 ? u[i]+1 : 12)`。

整块 GH 码长 `H_n(u) = 4 + min(所有可用候选的载荷位数)`（含 4 bit 标签）。定宽 `n * W(m)` 的并列优胜规则与具体编码器无关；本实现按「定宽优先，其次较小 k，最后标签 14」以严格更小才替换的方式选择。任何取得最小值的候选都产生相同码长，解码完全由 4 bit 标签驱动。

### 2.4 残差、LEFT、UP 与选择

有符号差值按 8 bit 环绕后取 ZigZag：`d = s - pred` 解释为 `int8_t`（即先按 256 取模落入 -128…127），`u = 2*d`（`d >= 0`）或 `u = -2*d - 1`（`d < 0`），`u ∈ [0, 255]`。反变换 `unzigzag(u) = (u >> 1) ^ -(u & 1)`，还原加法按 256 取模。

- LEFT 残差：`uL[i] = zigzag(s[i] - prev)`，其中块首 `prev = (x == 0 ? 0 : s[-1])`，块内逐个样本更新 `prev = s[i]`。
- UP 残差：`uU[i] = zigzag(s[i] - a[i])`，其中 `a[i]` 为同一平面上一行 `y-1` 同位置样本。仅当 `y > 0` 时可用 UP。

对完整块，若左残差全零则进入 2.2 的 RUN，不再比较 UP。否则：计算 `H_L = H_n(uL)`；当 `y > 0` 时计算 `H_U = H_n(uU)`，仅当 `H_U + 5 < H_L` 时选择 UP，否则选择 LEFT（相等时选 LEFT；位长相同）。对短尾（`SHORT_TAIL_GH=1`）使用同一比较与同一 `n`；`y == 0` 时只能 LEFT。

- LEFT：直接写上述标准 GH 块，载荷 `uL`，4 bit 标签（定宽/Rice/截断 Rice 按 flags）。
- UP：先写 5 bit 前缀：4 bit 标签 `1111`（15）后接 1 bit 扩展位 `1`，随后写一个嵌套标准 GH 块（4 bit 标签仅允许 0…14，载荷 `uU`，长度仍为 `n`）。UP 总代价是 `5 + H_n(uU)`；`uU` 全零时通常为 `5 + 4 = 9` bit（定宽 0 标签）。嵌套 GH 中不允许扩展块 `1111`，否则 `illegal_nested_tag`。

### 2.5 标签 14 的解码细节

- 当 `TAG14_TRUNCATED_RICE=1`：读到标签 14 后，对 `n` 个样本逐个读取：先最多读 4 个位——若前 4 位内出现 1，则 `u = 该 1 之前的 0 的个数`（取值 0…3）；若前 4 位全为 0，则再读 8 bit 得到 `u`，并要求 `u >= 4`。若转义后 `u < 4`，必须拒绝为 `noncanonical_tag14`。
- 当 `TAG14_TRUNCATED_RICE=0`：标签 14 按普通 Rice `k=6` 解码：每样本读一元 `q`（直到 1）、再读低 6 bit，`u = (q << 6) | low6`；还原值 `u > 255` 为 `u_out_of_range`。

### 2.6 开关组合与 `review-rate8/i420.csv` 六列

| flags 掩码 | 配置名 | 位 0 短尾 GH | 位 1 标签 14 | 位 2 行 COPY | i420.csv 列 |
|---:|---|---:|---:|---:|---|
| 0 | base | 0 | 0 | 0 | `base` |
| 1 | tail | 1 | 0 | 0 | `tail` |
| 2 | tagOnly | 0 | 1 | 0 | 无（仅 oracle / 可选） |
| 3 | tailTag | 1 | 1 | 0 | `tailTag` |
| 4 | rowOnly | 0 | 0 | 1 | `rowOnly` |
| 5 | tailRow | 1 | 0 | 1 | `tailRow` |
| 6 | tagRow | 0 | 1 | 1 | 无（仅 oracle / 可选） |
| 7 | tailTagRow | 1 | 1 | 1 | `tailTagRow` |

`i420.csv` 的 `base` 是 YUV8 的现行候选；`tail` 只启用短尾 GH（完整块仍用原 Rice k=6）；`tailTag` 启用短尾 GH 与标签 14 截断 Rice（两者同时生效，没有单独的“仅标签 14 + 原值短尾”列）；`tailTagRow` 为三项全开；`rowOnly` 为只加整行位；`tailRow` 为短尾 GH 加整行位。任一配置的完整字节数等于 `32 + ceil(payload_bits / 8)`。

## 3. 单遍编码与固定内存

编码器先写 20 B 头与流式 CRC，然后按 `Y → U → V` 顺序通过只允许顺序读取的 `RowSource` 每行读取一次。每个平面的每条行只使用当前行与上一行两条 `w` 字节行缓冲：读入当前行后，先按 flags 与已缓存的上一行比较（行 COPY）或计算块残差；随后逐块写出。它不预读后续行、不回读输入、不重定位输出。`ROW_COPY=1` 时比较与 1 bit 行标志均在同一行缓冲内完成，不重新读取原始输入。

载荷通过固定 64 KiB 缓冲追加到一个仅提供 `write` 的 `ByteSink`；没有 seek 或覆盖操作。载荷结束并补齐最后一个字节后，依次写尾的前 8 B 和由流式 CRC 得到的最后 4 B。整帧码流器的工作内存是 `2*w` 字节行缓冲 + 64 KiB 写缓冲 + 常量状态，与像素总数无关。解码器同样只保留两条 `w` 字节行缓冲，按 `Y → U → V` 逐行输出；位读取器只向前消费 `payload_bits` 位。

## 4. 解码校验顺序与错误码

解码器按以下顺序校验，失败抛出带 `code` 的 `CodecError`：

1. 长度不足 32 B → `truncated_stream`；尾 `total_bytes` 与实际字节数不符，或 `20 + ceil(payload_bits/8) + 12` 不符 → `length_mismatch`；流长超过 u32 范围也为 `length_mismatch`。
2. CRC-32 对 `[0, size-4)` 与尾最后 4 B 不符 → `crc_mismatch`。
3. `bad_magic`、`bad_version`、`unsupported_layout`、`unsupported_flags`（flags 含 bit3…7）、`bad_reserved`；`width==0` 或 `height==0` → `bad_dimensions`。
4. 超过 `CodecLimits::max_dimension` → `dimension_limit`；计算原始字节超过 `max_raw_bytes` → `capacity_exceeded`；超过 32 bit → `size_overflow`；头中 `raw_size` 与几何不符 → `raw_size_mismatch`。默认限制 `max_dimension=65536`、`max_raw_bytes=256 MiB`。
5. 载荷读取越过 `payload_bits` → `truncated_payload`。
6. 语法错误：第一行出现 UP → `up_on_first_row`；UP 内嵌套标签 15 → `illegal_nested_tag`；RUN 的 `count` 超过当前行从当前位置起的完整块数 → `run_crosses_row`；Rice 一元码 0 超过 255 个 → `overlong_unary`；Rice 还原值超过 255 → `u_out_of_range`；标签 14 转义后 `u<4`（仅 `TAG14_TRUNCATED_RICE=1`）→ `noncanonical_tag14`。
7. 解码完全部几何块后，已消费位数不等于 `payload_bits` → `bit_length_mismatch`；末尾未使用位非 0 → `nonzero_padding`。

编码端在收尾检查 `payload_bits <= UINT32_MAX`（`payload_too_large`）与总长度 `<= UINT32_MAX`（`stream_too_large`）。

## 5. 命令行与中间验证边界

构建（WSL，在仓库根或任意目录均可）：`g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -o bin/qoi-next-research/build-yuv9/yuv9_tool research/qoi-next/yuv9/src/yuv9_tool.cpp`。二进制与编译物位于 ignored 的 `bin/qoi-next-research/build-yuv9/`；旧 `research/qoi-next/yuv8/` 保持只读不改。

| 子命令 | 用途与主要参数 |
|---|---|
| `oracle` | 读取 `review-rate8/i420.csv` 与 round6/7/8 与 `ui_control` raw，输出八种 flags 的位数/字节与行属性对账 CSV；`--i420 --raw-root... --out-csv`。 |
| `matrix` | 对指定 `--flags N` 全量真实编码→解码并检查字节/oracle 位/单遍审计；可 `--dump-dir` 导出实际码流、`--trace-item` 写逐事件日志、`--limit` 只跑前 N 条作小样。 |
| `encode` | `--raw <raw> --width W --height H --flags N --out <stream>`；不写 `--flags` 时默认 7。 |
| `decode` | `--stream <stream> --out <raw>`；按头内版本/flags 自动解码并完整校验。 |
| `boundary` | 三个开关的阈值、奇数宽高、标签 14 非规范、行 COPY、flags 组合、头尾布局等合成检查。 |
| `errors` | 穷举截断/翻转、尾随、定向损坏、容量与非法语法检查。 |
| `supplement` | 读取 `round9-newdata` 的 14 条新视频 I420 帧，以给定 flags 实际编码→解码并与 QOY 对比；不进入 306 统计。 |

完整构建、oracle、八配置矩阵、实际码流导出、汇总与报告由 `src/run_all.sh` 串联；结果与汇总位置见 `REPORT.md`。
