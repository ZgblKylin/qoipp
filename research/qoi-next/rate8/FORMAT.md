# QOI Next 第七轮 W8 / GW8 码流格式（实验 v1）

本文件是 `research/qoi-next/rate8/` 标量参考实现的**位精确**格式说明。它是第七轮压缩率专项的验证对象，不是 QOI Next 定稿规范。实现见 [qn_rate8.hpp](qn_rate8.hpp)，回归测试见 [rate8_test.cpp](rate8_test.cpp)。

## 1. 两个 profile

| 名称 | 适用 layout | 定义 |
|---|---|---|
| W8 | RGB24 / I420 / NV12 | 每 8 样本一个 3-bit 位宽标签 + `w` bit/样本的 ZigZag(LEFT 差分) 载荷；行尾不足 8 样本的 remainder 逐样本 8-bit raw。 |
| GW8 | RGB24 | 先做可逆变换 `R'=(R-G) mod 256, G'=G, B'=(B-G) mod 256`，再在变换域按 W8 编码（flags bit1 = 1）。 |
| GW8 | I420 / NV12 | 不变换，**码流与 W8 完全相同**（flags bit1 = 0）。 |

完整码流字节数恒为 `32 + ceil(payload_bits / 8)`：32 B 帧头 + 连续位流（帧末只补零一次）。

## 2. 32 B 帧头（小端）

| 偏移 | 字节 | 字段 | 取值 / 含义 |
|---:|---:|---|---|
| 0 | 4 | magic | 固定 `51 4E 52 38`（ASCII `QNR8`） |
| 4 | 1 | version | 固定 `1` |
| 5 | 1 | layout | `0`=RGB24，`1`=I420，`2`=NV12 |
| 6 | 1 | flags | bit0 `BLOCK8`=1（必须）；bit1 `GREEN_TRANSFORM`（仅 RGB24 允许）；bit2–7 必须为 0 |
| 7 | 1 | header_bytes | 固定 `32` |
| 8 | 4 | width | u32 LE，`1..2^24`（16,777,216） |
| 12 | 4 | height | u32 LE，`1..2^24` |
| 16 | 8 | payload_bits | u64 LE，有效载荷位数（不含帧末补零） |
| 24 | 4 | payload_crc32 | 载荷字节（偏移 32 起，共 `ceil(payload_bits/8)` B）的 CRC-32 |
| 28 | 4 | header_crc32 | 帧头前 28 B（偏移 0..27）的 CRC-32 |

- CRC-32 使用标准 CRC-32/ISO-HDLC，即 Python `zlib.crc32(data) & 0xffffffff` 的值（反射多项式 `0xEDB88320`，init `0xFFFFFFFF`，xorout `0xFFFFFFFF`）。
- 解码器先校验 `header_crc32` 再信任其它字段；`payload_crc32` 覆盖实际载荷字节（含最后一个字节中的补零位）。
- 非法组合：magic/version/header_bytes/layout/flags/维度越界/两个 CRC/长度不符/补零非零/载荷位数不符 均报错；详见 §6。

## 3. 位序

载荷是一段跨所有行、所有平面连续的位流。位号 `j`（从 0 起，按写入顺序递增）位于 `payload[j >> 3]` 的第 `j & 7` 位（LSB-first）：`(payload[j>>3] >> (j&7)) & 1`。

- 一个 `n` bit 字段值 `v` 的位按 `v` 的低位到高位依次占据连续 `n` 个位：第 `i` 位 = `(v >> i) & 1`（`0 <= i < n`）。
- 标签/块/行/平面之间**不做任何字节对齐**。
- 帧末若 `payload_bits % 8 != 0`，在最后字节的高位补零到下一字节边界；`payload_bytes = ceil(payload_bits/8)`。补零位必须全 0，否则 `ERR_PADDING`。

## 4. 平面顺序与样本取值

记 `cw = ceil(width/2) = (width+1)/2`，`ch = ceil(height/2) = (height+1)/2`。

| layout | raw 布局 | 平面扫描顺序 | 样本地址 |
|---|---|---|---|
| RGB24 | `width*height*3`，行主序 R,G,B 三元组 | R, G, B（每平面 `width × height`） | `raw[(y*width + x)*3 + c]` |
| I420 | Y `width*height`，U `cw*ch`，V `cw*ch` | Y, U, V | Y: `raw[y*width+x]`；U: `raw[p + y*cw+x]`；V: `raw[p + cw*ch + y*cw+x]`，`p=width*height` |
| NV12 | Y `width*height`，UV 交错 `2*cw*ch` | Y, U, V | Y: `raw[y*width+x]`；U: `raw[p + 2*(y*cw+x)]`；V: `raw[p + 2*(y*cw+x) + 1]` |

- RGB24 GW8 的平面值不是原始字节，而是变换域值：`R'=(R-G)&255`、`G'=G`、`B'=(B-G)&255`。解码完成后按像素恢复 `R=(R'+G)&255`、`B=(B'+G)&255`。
- 每个平面每一行独立做 LEFT 预测：行首 `prev = 0`；块内 `prev` 更新为刚还原/刚读取的样本值；块末的 `prev` 延续到下一块；换行重置为 0；换平面重置为 0。

## 5. 行内分块与短尾

对每个平面的每一行（`x` 为行内列号）：

```text
x = 0
while x + 8 <= width:      # 完整 8 样本块
    emit_block(x .. x+7)
    x += 8
while x < width:           # 行尾 remainder 0..7 个样本，raw
    emit_raw8(val(x))
    x += 1
```

等价于每行 `floor(width/8)` 个 8 样本块，随后 `width % 8` 个 raw 样本。与 `probe.ps1` 的「16 样本组」写法等价：16 是 8 的倍数，组内完整 8 块仍走标签，只有不足 8 的部分才是 raw（例如 `width=14`：1 个 8 块 + 6 raw；`width=24`：3 个 8 块 + 0 raw）。

### 5.1 8 样本块

对 `k = 0..7`：

1. `d_k = int8((val(x+k) - prev) mod 256)`（模 256 的有符号 8 bit 差分）；`prev = val(x+k)`。
2. ZigZag：`u_k = ((d_k << 1) ^ (d_k >> 31)) & 255`，即 `d>=0` 时 `u=2d`，`d<0` 时 `u=-2d-1`（`d=-128→255`，`d=-1→1`，`d=0→0`，`d=1→2`，`d=127→254`）。
3. `m = u_0 | u_1 | ... | u_7`。
4. 位宽 `w = 0 if m==0; 2 if m<4; 3 if m<8; 4 if m<16; 5 if m<32; 6 if m<64; 7 if m<128; else 8`。
5. 3-bit 标签 `tag = 0 if w==0 else w-1`。先写 3 bit 标签，再对 `k=0..7` 依次写 `u_k` 的低 `w` bit（`w=0` 不写载荷；`w=8` 写完整 8-bit `u_k`）。

| 3-bit tag | w | 块载荷位 | 整块位（含标签） |
|---:|---:|---:|---:|
| 0 | 0 | 0 | 3 |
| 1 | 2 | 16 | 19 |
| 2 | 3 | 24 | 27 |
| 3 | 4 | 32 | 35 |
| 4 | 5 | 40 | 43 |
| 5 | 6 | 48 | 51 |
| 6 | 7 | 56 | 59 |
| 7 | 8 | 64 | 67 |

- **w=0**：8 个残差全 0，即 8 个样本都等于块前 `prev`（行首时 `prev=0`，故全 0）。解码端不读载荷，8 个 `u_k=0`。
- **w=8**：载荷是完整 8-bit ZigZag 残差 `u_k`（0..255），不是原始样本值；raw tail 才直接存样本字节。`sizes.csv` 只约束位数，此选择不改变任何字节数。
- 3-bit 标签是 `{0,2,3,4,5,6,7,8}` 位宽集合的双射：**8 个标签值全部合法，没有保留/非法标签值**。损坏标签由 `payload_crc32`（首选）或消费位数与 `payload_bits` 不符（`ERR_BITS`）检出；测试覆盖了 CRC 损坏与位计数不符两条路径。

### 5.2 raw tail

行尾不足 8 的每个样本直接写 8-bit 样本值 `val`（RGB24 GW8 时为变换域值），无标签、无 ZigZag，LSB-first。解码读出即为该样本值。

## 6. 解码校验与错误码

`qn_rate8.hpp` 的 `Status`：`OK, ERR_ARG, ERR_RAW_SIZE, ERR_CAPACITY, ERR_MAGIC, ERR_HEADER_CRC, ERR_VERSION, ERR_HEADER_BYTES, ERR_LAYOUT, ERR_FLAGS, ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PAYLOAD_CRC, ERR_PADDING, ERR_BITS, ERR_OVERFLOW`。

参考实现的校验顺序：

1. `stream_len < 4` → `ERR_TRUNCATED`；magic 不符 → `ERR_MAGIC`；`stream_len < 32` → `ERR_TRUNCATED`。
2. `header_crc32` 不符 → `ERR_HEADER_CRC`；version != 1 → `ERR_VERSION`；`header_bytes != 32` → `ERR_HEADER_BYTES`。
3. layout > 2 → `ERR_LAYOUT`；flags 含未知位 / bit0=0 / bit1 用于非 RGB24 → `ERR_FLAGS`。
4. width/height 为 0 或 > 2^24 → `ERR_DIMENSIONS`；`payload_bits > 2^64-8` 或长度算术溢出 → `ERR_OVERFLOW`。
5. 实际长度 `stream_len` 小于 `32 + ceil(payload_bits/8)` → `ERR_TRUNCATED`；大于 → `ERR_TRAILING`。
6. `payload_crc32` 不符 → `ERR_PAYLOAD_CRC`；最后字节的高 `8-(payload_bits%8)` 位非零 → `ERR_PADDING`。
7. 输出缓冲不足 → `ERR_CAPACITY`（若 `raw==nullptr` 或 cap 不够，`raw_len` 返回所需字节数，便于查询）。
8. 位流读取越界 → `ERR_BITS`；所有平面解完 `consumed_bits != payload_bits`（多出或缺少）→ `ERR_BITS`。

raw 字节数：RGB24 = `3*width*height`；I420/NV12 = `width*height + 2*ceil(width/2)*ceil(height/2)`。编码端 `raw_len` 不符 → `ERR_RAW_SIZE`；`out_cap` 不足（或 `out==nullptr`）→ `ERR_CAPACITY` 且 `out_len` 返回所需总字节数。

## 7. 手工可复算的样例（十六进制）

### 样例 1：RGB24 8×1，W8（transform=0）

- raw：`010a00 020a00 030a00 040a00 050a00 060a00 070a00 080a00`（像素 `(i+1, 10, 0)`，i=0..7）。
- 三个平面各 1 个 8 块：R 差分全为 1 → `u=2` → `w=2` → tag 1，19 bits；G 首差分 10 → `u=20`，其余 0 → `m=20` → `w=5` → tag 4，43 bits；B 全 0 → `w=0` → tag 0，3 bits。合计 `19+43+3=65` bits。
- `payload_bits=65`，`payload_bytes=9`（末字节高 7 位补零），总字节 `32+9=41`（= `sizes.csv` 口径）。
- `flags=0x01`，`payload_crc32=0x53AE3BB1`，`header_crc32=0x42CB9B29`。
- 完整 41 B：`514e5238 01000120 08000000 01000000 4100000000000000 b13bae53 299bcb42 515525050000000000`。

### 样例 2：RGB24 3×1，GW8（transform=1）

- raw：`64320a 65320c 66330c`（像素 `(100,50,10) (101,50,12) (102,51,12)`）。
- 变换域：R' = `50,51,51`（`32 33 33`）；G = `50,50,51`（`32 32 33`）；B' = `216,218,217`（`d8 da d9`）。
- `width=3 < 8`，三个平面全是 raw tail，各 3 个 8-bit 样本，共 72 bits = 9 B；**顺序是平面优先（R' 三个、G 三个、B' 三个）**，载荷 `323333323233d8dad9`。
- `flags=0x03`，`payload_bits=72`，`payload_bytes=9`，总字节 41；`payload_crc32=0x03882EC9`，`header_crc32=0xDF93C878`。
- 完整 41 B：`514e5238 01000320 03000000 01000000 4800000000000000 c92e8803 78c893df 323333323233d8dad9`。

样例原始字节与码流生成脚本在 ignored `bin/qoi-next-research/build-rate8/examples/`；复算可用 `rate8_cli roundtrip <layout> <w> <h> <transform> <raw>` 与 `rate8_cli info <stream>`。

## 8. 口径对照（与 review-rate6 估算）

- 每个 8 块成本 = `3 + 8*w` bit，`w` 由块内 ZigZag 残差按位或的最大位宽决定；raw tail 每样本 8 bit；与 `probe.ps1` 的 `z[4]` 公式逐项相同。
- 帧头固定 32 B；`总字节 = 32 + ceil(bits/8)`；跨行/平面连续打包，帧末仅一次补零。
- 196 条 round6 raw 的 W8/GW8 实际字节与 `sizes.csv` 的 `W8`/`GW8` 两列 196/196 相等（392/392）；逐流证据见 `results/streams.csv`。
