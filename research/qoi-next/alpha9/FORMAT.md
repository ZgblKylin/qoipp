# QNA9 v1（alpha9）实验码流格式说明

本文档是 `research/qoi-next/alpha9/` 的实验码流 `QNA9` v1 的 bit-exact 规范；对应实现 [qn_rgba9.hpp](qn_rgba9.hpp)、[qn_yuva9.hpp](qn_yuva9.hpp)、共享容器 [qn_qna9_common.hpp](qn_qna9_common.hpp)、CLI [alpha9_tool.cpp](alpha9_tool.cpp)。**实验格式，不是 QOI/QOY 兼容文件，也不是第九轮统一容器 QNC1 的定稿**；与 container9 的映射见 §8。

## 1. 布局与 alpha 语义

| layout | 名称 | 原始字节布局（无行填充） | alpha |
|---:|---|---|---|
| 0 | RGBA32 | 每像素 4 B：R,G,B,A 交错，行主序，共 W×H×4 B | 每像素第 4 字节，straight alpha（非预乘） |
| 1 | YUVA420P | Y(W×H) | U(cw×ch) | V(cw×ch) | A(W×H)，cw=ceil(W/2)，ch=ceil(H/2)；四平面首尾相接，无填充 | A 是 **全分辨率** 独立平面，位于 V 后，逐行 W 字节 |

- W、H 必须 ≥1；`W,H ≤ 1<<24`（`kMaxDimension=16777216`）。不检查/转换输入内容；RGBA 与 YUVA 的 RGB↔YUV 转换由数据集外部完成，codec 内不做颜色转换。
- alpha 标志不在 layout 内：两种布局都要求 `flags bit0=ALPHA=1`（以后若需要 alpha=0 的 QNA9 变体，用 flags=0；当前 v1 解码器只接受 flags=0x01）。
- 原始数据大小：RGBA32 = `W*H*4`；YUVA420P = `W*H + 2*cw*ch + W*H`。

## 2. 容器（20 B 头 + 12 B 尾，总固定开销 32 B）

所有多字节整数 little-endian。LSB-first 位流：一个字段的值按 bit0→bitN-1 依次写入，字节内低位先填；写满 8 bit 即输出一个 payload 字节。

### 2.1 20 B 头

| offset | 字节 | 含义 |
|---:|---:|---|
| 0..3 | 4 | magic ASCII `QNA9` = `51 4E 41 39` |
| 4 | 1 | version = 1 |
| 5 | 1 | layout：0=RGBA32，1=YUVA420P |
| 6 | 1 | flags：bit0=ALPHA=1；其它 bit 必须为 0（值必须恰为 0x01） |
| 7 | 1 | header_bytes = 20 |
| 8..11 | 4 | width u32 LE |
| 12..15 | 4 | height u32 LE |
| 16..19 | 4 | header_crc32 = CRC-32/ISO-HDLC（zlib.crc32）over bytes 0..15 |

### 2.2 载荷与 12 B 尾

- payload 是 §3/§4 的 LSB-first 位流，字节数 = `ceil(payload_bits/8)`；最后一个字节未用高位必须为 0。
- 尾固定 12 B：`payload_bits u64 LE`（payload 的实际 bit 数，不含尾部补齐）+ `payload_crc32 u32 LE`（CRC-32/ISO-HDLC over 全部 payload 字节，含最后字节的零补齐位）。
- 总长必须恰为 `20 + ceil(payload_bits/8) + 12`；不允许尾随字节。`payload_bits` 不得溢出。
- 编码器严格单遍追加：先写 20 B 头，再 append payload，finish 时写 12 B 尾；不回填头，不预扫描整帧；RGBA 每行调用一次 push_row，YUVA 按 Y 各行→U 各行→V 各行→A 各行顺序读取原始行。

### 2.3 错误码（`qna9::Status`）

`OK=0, ERR_ARG=1, ERR_RAW_SIZE=2, ERR_CAPACITY=3, ERR_MAGIC=4, ERR_HEADER_CRC=5, ERR_VERSION=6, ERR_HEADER_BYTES=7, ERR_LAYOUT=8, ERR_FLAGS=9, ERR_DIMENSIONS=10, ERR_TRUNCATED=11, ERR_TRAILING=12, ERR_PAYLOAD_CRC=13, ERR_PADDING=14, ERR_BITS=15, ERR_OVERFLOW=16, ERR_PREFIX=17, ERR_RUN=18, ERR_QOI_CODE=19, ERR_IO=20, ERR_NESTED=21`。
解码校验顺序（实现）：stream 非空→长度≥4→magic→长度≥20→header_crc→version→header_bytes→layout→flags→宽高→容量查询/raw_len→长度≥32→尾字段→(长度是否恰配；不配时按尾字段在末尾/显式语法兜底区分 truncated/trailing)→payload_crc→padding→raw 容量→载荷解码→consumed==payload_bits。
- `ERR_TRUNCATED`/`ERR_TRAILING`/`ERR_PAYLOAD_CRC`/`ERR_PADDING` 的精确归类要求码流长度/尾字段完整；任何严格前缀都必须返回非 OK。
- RGBA 专用错误：`ERR_QOI_CODE`（0xFC/0xFD 等非法 QOI 首字节）、`ERR_RUN`（RUN 超过本行剩余完整组）、`ERR_PREFIX`（y=0 或 width*4>49152 时出现 COPY_UP）。
- YUVA 专用错误：`ERR_PREFIX`（y=0 出现 UP）、`ERR_NESTED`（UP 内 body tag=15）、`ERR_RUN`（RUN 计数超过本行剩余完整块/尾部前仍有未完成 RUN）、`ERR_BITS`（位流提前结束、Rice 一元码 q>255、u>255）。`ERR_IO` 仅用于流式 RowSource/ByteSink 失败。

## 3. layout 0：RGBA32 载荷

状态：
- `prev`：QOI 像素状态，32-bit 打包 `R<<24 | G<<16 | B<<8 | A`，初值 `0x000000FF`（0,0,0,255），跨行保持。
- `color[64]`：QOI RGBA 槽，**初值全 0**（与 qoi.h 的 `index[64]={0}` 一致；因此像素 (0,0,0,0) 在写槽前即可通过 INDEX slot 0 编码）。hash = `(3R+5G+7B+11A) & 63`。
- 每行开始 `left=(0,0,0,0)`，表示左像素的域变换值 `(R-G, G, B-G, A)`（mod 256）。

每行按 8 像素完整组（32 B 原始）扫描，最后 0..7 像素为短尾（§3.2）。每个完整组写一个前缀（LSB-first 的 bit 序列）：
- `0`（1 bit）= **GW8_4**；
- `10`（2 bit）= **RUN**；
- `110`（3 bit）= **MASK+QOI RGBA**；
- `111`（3 bit）= **COPY_UP**。

### 3.1 完整组四种模式

**GW8_4**
- 随后 4 个 3-bit 宽度码，顺序 (R-G, G, B-G, A)。宽度码 c 解码为 w：`c=0→w=0`；`c=1..7→w=c+1`（即 2..8 bit）。
- 按像素 k=0..7 交错写每像素的 4 个有符号域残差（每通道 w bit，LSB-first）：依次写 R-G(wR)、G(wG)、B-G(wB)、A(wA)，再处理下一个像素。对域值 V，`d = int8(V - left)`，`u = d>=0 ? 2d : -2d-1`；`left` 每像素更新为该域值。通道宽度码顺序仍为 (R-G,G,B-G,A)。
- **文字勘误（第十轮 verify10 独立复核）**：此处原写“先写完 R-G 的 8 个，再 G、B-G、A”与旧实现和实际流不符；实际是逐像素交错（先4个宽度码，再每组8个像素逐像素写4个w-bit残差）。位长、字节数与所有估算/胜负数不变。
- 解码：`d=unzigzag(u)`（`(u>>1) ^ -(u&1)`）；`tr=(left_r + d_r)&255`，`tg=(left_g+d_g)&255`，`tb=(left_b+d_b)&255`，`ta=(left_a+d_a)&255`；像素 `R=(tr+tg)&255, G=tg, B=(tb+tg)&255, A=ta`。域 left 更新为 (tr,tg,tb,ta)。
- 域值范围 0..255；初始 left 全 0。

**RUN（`10`）**
- 后接 8-bit `count_minus_1`，`groups = count_minus_1+1`（1..256）。
- 仅当组内 8 个像素都等于当前 `prev` 时编码；输出 `groups×8` 个 `prev`，`prev` 不变；不跨行，`groups` 必须 ≤ 本行剩余完整组数（否则解码 `ERR_RUN`）。
- 编码器：连续全等组累计；达到 256 组或遇到非 RUN 组或行尾时 flush。每行独立；flush 顺序与出现顺序一致。

**MASK + QOI RGBA 码字（`110`）**
- 后接 8-bit `mask`，bit k（LSB-first，k=0..7）表示本组第 k 像素是否不等于**当时**的 `prev`（逐像素更新 prev；mask bit 0 的像素不改变 prev/color）。
- 按 k=0..7：bit 0 → 输出当前 `prev`；bit 1 → 读一个 QOI RGBA 像素码字（见下），更新 `color[hash(v)]=v`、`prev=v`，输出 v。
- QOI RGBA 像素码字（首字节 b0，LSB-first 读取时字节内顺序即正常字节序）：
  | b0 | 码字 | 字节数 | 语义 |
  |---|---|---:|---|
  | 0x00..0x3F | INDEX | 1 | slot=b0&63，v=color[slot]（槽零初始化，始终合法）；prev=v |
  | 0x40..0x7F | DIFF | 1 | dr=((b0>>4)&3)-2, dg=((b0>>2)&3)-2, db=(b0&3)-2；R,G,B=prev.RGB+(dr,dg,db) mod 256；A=prev.A |
  | 0x80..0xBF | LUMA | 2 | 读 b1；dg=(b0&63)-32；dr=dg+((b1>>4)&15)-8；db=dg+(b1&15)-8；R,G,B=prev.RGB+(dr,dg,db)；A=prev.A |
  | 0xFE | RGB | 4 | 读 R,G,B；A=prev.A |
  | 0xFF | RGBA | 5 | 读 R,G,B,A |
  | 0xFC,0xFD | 非法 | — | 解码返回 `ERR_QOI_CODE` |
  非 INDEX 码字：解码出 v 后设置 `color[hash(v)]=v`、`prev=v`。INDEX：值已在槽中，直接 prev=v。
- 编码器选码（与 qoi.h channels=4 相同的语义）：设 slot=hash(v)；若 `color[slot]==v` → INDEX(slot)；否则写 `color[slot]=v`，若 `v.A==prev.A` 计算 `dr,dg,db`（signed int8，mod 256）与 `drdg=(int8)(dr-dg)`, `dbdg=(int8)(db-dg)`：dr,dg,db 均∈[-2,1] → DIFF；否则 dg∈[-32,31] 且 drdg,dbdg∈[-8,7] → LUMA；否则 RGB；若 A 不同 → RGBA。逐像素按此更新 prev。
- 本模式下每变化像素的码字字节数 1..5；width 编码按每字节 8 bit 完整写出，无额外对齐。

**COPY_UP（`111`）**
- 仅当 y>0 且 `row_bytes = 4*W ≤ 49152` 时合法（否则 `ERR_PREFIX`）。该组 32 B 与上一行同一 x 的 32 B 完全相同；解码直接复制；不改变 prev/color（但对每个像素按“普通像素”规则更新 QOI 状态：若 v != prev 则 color[hash(v)]=v, prev=v）。
- 编码器当 8 像素组与上一行相同且预算允许时**强制**用 COPY_UP（不再比较 GW8/MASK）；y=0 或预算不足不检查/不使用。

**模式选择（编码器）**：先计算本组逐像素域值与 QOI 码字：
1. `changes==0`（全组等于当前 prev）→ RUN（累计；见上）。
2. 否则 flush pending RUN；若 `equal_up` 且允许 → COPY_UP。
3. 否则 `cost_gw = 13 + 8*(wR+wG+wB+wA)`；`cost_mask = 11 + Σ_{changed} 8*qoi_bytes`；`cost_gw <= cost_mask` 选 GW8_4，否则 MASK。等值选 GW8_4。
4. 每行末尾 flush RUN 后写短尾。

**左状态（left）更新**：每行开始清 0；每个完整组处理完（无论 RUN/COPY_UP/MASK/GW8_4）后，`left := 域(last output pixel)` = `(R-G,G,B-G,A)` mod 256。等价于：GW8 模式逐像素累加；其它模式由组末像素重算。短尾之后无后续完整组（行结束），不需要更新。

### 3.2 短尾（W % 8 = r，1..7 像素）

按 x=W-r..W-1 逐像素：写 1 bit `same`：
- `1`：该像素等于当前 `prev`，输出 prev（不改 color/prev）；
- `0`：读一个 QOI RGBA 像素码字（同上 INDEX/DIFF/LUMA/RGB/RGBA），输出并更新 color/prev。
短尾无组前缀、无 mask；每像素最多 1+40 bit。编码器对 `same` 像素写 1；对变化像素写 0 + QOI 码字。短尾后本行结束，`prev/color` 保持到下一行。

### 3.3 编码上界与统计

- 最坏完整组：GW8 269 bit / MASK 331 bit / 组 32 B；短尾最多 41 bit/像素；`encode_bound_rgba9(W,H) = 32 + 2*4*W*H + 64` 字节。
- `RgbaStats`：groups, gw8_groups, run_groups, mask_groups, copy_up_groups, flat_groups, run_codes, changed_pixels, raw_tail_pixels, qoi_index/diff/luma/rgb/rgba, gw8_bits/run_bits/mask_bits/copy_up_bits/tail_bits, payload_bits/bytes,total_bytes。编码/解码统计必须相等（tests 校验）。

## 4. layout 1：YUVA420P 载荷

四平面按 **Y, U, V, A** 顺序各自独立编码；每平面 `pw×ph`：Y、A 为 W×H；U、V 为 cw×ch。每平面有自己的上一行缓冲与 LEFT 首样本 0；A 不参与 Y/U/V 预测，反之亦然；A 全分辨率，不是 4:2:0 子采样。

对每个平面每一行 y：
1. 若 y>0：先写 1-bit `copy_row`：`1` = 本行与同一平面上一行逐字节相同（解码直接复制上一行，无块数据）；`0` = 下面按块编码。y=0 无此 bit。编码器当且仅当行字节完全相同且 y>0 时写 1。
2. 若 copy_row=1：该行结束；不写块。
3. 否则把行切成 `full = floor(pw/16)` 个 16 样本完整块 + 至多一个 `rem = pw%16` 短尾。
   - **短尾**（rem>0）：先 flush 尚未输出的 zero RUN；然后写 rem 个原始 8-bit 样本（无 tag，无前缀）；行结束。短尾固定 8*rem bit。短尾在行末，后续行重置 x/prev；不需要更新 left/above 状态给别的块。
   - **完整块**（16 样本）按 x 递增：
     - 计算 LEFT 残差：`prevL = (x==0 ? 0 : cur[x-1])`（**仅 x==0 为 0**；x>0 是当前行前一样本，不是上一块末样本以外的状态——等价于逐样本 LEFT），`uL[i]=zigzag((cur[x+i]-prevL_i)&255)`，`prevL_{i+1}=cur[x+i]`。`zigzag(d)=d>=0?2d:-2d-1`（d 为 signed int8 差值）。
     - 若 y>0：`uU[i]=zigzag((cur[x+i]-above[x+i])&255)`。
     - **全零 LEFT 块**：若 16 个 uL 全 0，加入 pending zero-RUN（不立即输出）；记 fullBlocks++、zeroRunBlocks++。
     - 否则：flush pending zero-RUN；计算 LEFT 的 GH16 计划 `PL`；若 y>0 计算 UP 计划 `PU`。选 UP 当且仅当 `PU.totalBits + 5 < PL.totalBits`（严格）；否则 LEFT。
     - **GH16 body**（用于 LEFT 或 UP）：
       - 4-bit tag：0..7 → 固定位宽 `{0,2,3,4,5,6,7,8}` bit/sample；8..14 → Rice k=0..6；15 保留给外层，不得作为 body。
       - 固定宽 w：随后 16 个 w-bit 值，LSB-first；w=0 时无数据位（全零块；4-bit tag 0000 亦可作为 RUN 外的单独零块，解码按零残差处理）。
       - Rice k：对每个 u 写 `q=u>>k` 个 0 bit，再写 1 bit，再写 k-bit 低余数 `u&((1<<k)-1)`（k=0 无余数）；解码 `u=(q<<k)|rem`；`u>255` 非法；一元码 q>255 非法（`ERR_BITS`）。
       - 重建：`d=unzigzag(u)`；LEFT：`val=(prevL_i + d)&255`（逐样本更新 prevL_i）；UP：`val=(above[x+i]+d)&255`。
       - 单块成本：固定 `4+16*w` bit；Rice `4+Σ((u_i>>k)+1+k)` bit。分析器取最小者；固定/Rice 同成本选固定；Rice 同成本取较小 k。
       - **UP 外层**：4-bit `1111` + 1-bit `1` + 4-bit body tag（0..14；15 非法 `ERR_NESTED`）+ body 数据；总成本 = body+5 bit，仅 y>0 允许（y=0 出现返回 `ERR_PREFIX`）。
     - **zero RUN 输出**：flush pending n（仅同一行、连续全零 LEFT 完整块）：
       - 每次 `n>=256`：13 bit = `1111` + `0` + 8-bit `255`，n-=256；
       - 余数 `r>=4`：13 bit = `1111` + `0` + 8-bit `r-1`；
       - 余数 1..3：写 r 个 4-bit `0000`（固定宽 0 的独立零块）。
       RUN 不跨行；短尾前 flush；行尾 flush。编码器 flush 时机唯一，解码器按 RUN 计数与 4-bit 零块重建相同块序列。
       - 解码 RUN：读 4-bit 1111、1-bit 0、8-bit c → count=c+1（1..256），要求 `count ≤ 该行剩余完整块数`（否则 `ERR_RUN`）；当前块与后续 count-1 个完整块都输出同一常量：值为 `x==0 ? 0 : cur[x-1]`（该值是本行此前重建结果；若前一块是 RUN，则沿用其常量；若 x==0，常量 0）；这等价于编码器“16 个 uL 全 0”。RUN 结束后 x 前进 count*16。4-bit `0000` 单块同理输出当前左值 16 次（x==0 时为 0）。
     - 解码器循环每个完整块：先处理未完成 RUN（直接复制常量 16 个）；否则读 4-bit tag；tag=15 再读 ext：ext=0 → RUN（见上）；ext=1 → 读 4-bit body tag（15 → ERR_NESTED），若 y==0 → ERR_PREFIX，按 UP 重建。tag=0..14 → LEFT 重建（tag=0 视为零残差独立块）。
     - 行结束后拷贝 curRow 到输出；swap 上一行缓冲。下一行 y>0 的 copy_row 比较/引用该上一行。
4. 编码器按 Y 全部行 → U 全部行 → V 全部行 → A 全部行流式读取与写出；每行必须先经过 `copy_row` 比较（需要上一行）；不预扫描整帧、不回填。内存：两个 width 字节行缓冲 + 64 KiB payload 缓冲（与 yuv8 同量级；A 复用同两个行缓冲，因列宽相同；U/V ≤ W）。

### 4.1 编码上界与统计

`encode_bound_yuva9(W,H) = 32 + 2*raw_bytes + 1024` 字节（raw_bytes = 2WH + 2*cw*ch）；最坏每完整块 4+16*8=132 bit + UP 5 bit、短尾 8 bit/样本、copy_row 1 bit/行，均远低于 2 倍 raw。
`YuvaStats`：`plane[4].payloadBits`（该平面实际 payload bits，含其行 copy 标志、RUN、tag、尾）、`rowFlags`, `rowCopiedRows`, `fullBlocks`, `tailBlocks`, `tailRawBytes`, `leftBlocks`, `upBlocks`, `zeroRunBlocks`, `leftFixed[8]`, `leftRice[7]`, `upFixed[8]`, `upRice[7]`, `runShortTags`, `runLongTokens`, `runTokens256`, `runSegments`, `maxRunBlocks`；总 `payloadBits = Σ plane.payloadBits`（= 尾 payload_bits），`payloadBytes`, `padBits`, `totalBytes`。解码统计填相同计数字段（`payloadBits` 按平面）与 `fullBlocks/tailBlocks/leftBlocks/upBlocks/zeroRunBlocks/rowCopiedRows`。

## 5. 版本与模式区分

- magic `QNA9` + version=1 与旧 `QNRG`/`QNRY`/`QNY8` 容器完全区分；不要复用旧头。
- layout 0/1 区分 RGBA32/YUVA420P；flags bit0 必须为 1（当前无 alpha=0 profile）；flags 其它位、header_bytes≠20、version≠1、layout∉{0,1} 均拒绝。
- 没有帧级/块级“回退到 QOI/QOY”模式：QNA9 是独立单模式码流，不嵌入 QOI/QOY 码字流；RGBA 的 MASK 只复用 QOI 的像素码字语法。
- 与统一容器 QNC1 的映射（给 container9）：base layout 0=packed RGB 系列 + flags bit0=ALPHA → RGBA32；base layout 1=planar I420 系列 + flags bit0=ALPHA → YUVA420P；alpha 每像素 R,G,B,A 顺序（packed）或 V 后全分辨率 A 平面逐行（planar）；alpha 始终 full-resolution、straight；无 A 时 ALPHA=0。QNA9 v1 头中的 layout/flags/扫描顺序与 container9 草案一致；若统一容器改用 QNC1 magic/版本/头尾，应保留本节语义并把 QCI1 版本与 QNA9 v1 区分。

## 6. 上游对照口径（不是 QNA9 的一部分）

- QOI RGBA32：原版 `third_party/qoi.h`，channels=4，完整文件/流含 14 B 头 + 8 B 尾（`qoi_encode` 返回），解码 4 通道逐字节等于输入。
- QOY YUVA420P：原版 `third_party/qoy.h` channels=4（QOY_FORMAT_YCBCR420A），输入为同一 Y/U/V/A 平面构造的 10 B/2×2 块（`benchmark/qoypp_bench_image` 的 `make_reference_blocks(planar,true)`），完整 QOY 流（含其头尾）由 `qoy_ref_encode_blocks(...,4,0)` 产生；`qoy_ref_decode_blocks(...,4)` 回块与输入块逐字节相同。
- alpha 增量对照：QOI RGBA − QOI RGB（同一 RGBA 的 RGB 三通道，channels=3 完整流）；QOY4 − QOY3（同一 YUV 的 3 通道 QOY 完整流，`make_reference_blocks(planar,false)` / `qoy_ref_encode_blocks(...,3,0)`）；候选 YUVA 用 `plane[3].payloadBits/8` 精确计 A 平面 bits。RGBA 候选的 alpha 分离未定义（四通道联合编码），不单独给 RGBA alpha 增量。

## 7. CLI、样例流与复跑

- CLI：`bin/qoi-next-research/build-alpha9/alpha9_tool encode|decode|verify --layout rgba32|yuva420p --width W --height H --raw R --stream S --out F [--stats]`。
- 样例流：`bin/qoi-next-research/build-alpha9/streams/{legacy15,round8_alpha,round9_holdout}/<id>.qna9-rgba|.qna9-yuva`；上游流在 `streams/upstream/<id>.{qoi-rgba,qoi-rgb,qoy4,qoy3}`。SHA-256 与逐项往返见 [results/comparison.csv](results/comparison.csv)。
- 参考实现：`alpha9_test`（4,881 checks/0 failures：25 项尺寸×6 图案×2 布局矩阵 = 150 RGBA+150 YUVA roundtrip、统计一致、极窄/奇尺寸/短尾、1,539 条截断严格前缀、crafted RUN/COPY_UP/非法 QOI 码/嵌套/填充/头 CRC/容量/尾随等 42 项负例）与 `alpha9_compare`（45 项实际流 + QOI/QOY 上游 + 交叉校验）。
- 已知限制：QNA9 是纯标量参考（未做性能测量）；RGBA 短尾按逐像素 QOI 码字（v1 修订，不再 raw 32bit）；YUVA A 平面与 Y 共用同一 GH16/RUN/copy_row 语法（没有单独 alpha 专用 RLE/预测器）；不承诺所有 alpha 类都严格小于上游（见 REPORT 硬约束一节）。

## 8. 变更记录

- v1（本轮）：QNA9 初稿；RGBA32 短尾由 raw 32-bit/像素改为“1-bit same + QOI RGBA 码字”（改善 30×30 等窄宽/稀疏透明），其余语法同上；c99ref/container9 请以本文件为准。
