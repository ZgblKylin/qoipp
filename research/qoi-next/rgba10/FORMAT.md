# QNA9 v2 / RGBA10 实验码流格式说明（bit-exact）

本文是第十轮 RGBA10 候选（RGBA32，17 bit 单次 hint 颜色表引用）的唯一位流规范，对应实现 [qn_rgba10.hpp](qn_rgba10.hpp)、共享容器 [qn_qna9_v2_common.hpp](qn_qna9_v2_common.hpp)、缓冲区 API [qn_rgba10_buffers.hpp](qn_rgba10_buffers.hpp)、CLI [rgba10_tool.cpp](rgba10_tool.cpp)。**实验格式，不是 QOI/QOY 兼容文件，也不是最终 QNC2 容器；与统一容器的映射见 §9。** 性能/SIMD/CUDA 不在本文范围。

旧第九轮 alpha9 的 QNA9 v1（layout 0 RGBA32 / layout 1 YUVA420P）保持只读、不改义；本文只定义 v2 的 layout 0。

## 1. 版本、兼容与拒绝规则

| magic | version | layout | flags | 含义 |
|---|---:|---:|---:|---|
| `QNA9` = 51 4E 41 39 | 2 | 0 | 0x01 | **本文 RGBA10 / QNA9 v2 RGBA32**，20 B 头 + 载荷 + 12 B 尾 |
| `QNA9` | 1 | 0/1 | 0x01 | 旧 alpha9 v1（RGBA32/YUVA420P），旧解码器可解；**新解码器不接受** |

- **旧 v1 解码器对 v2 流必须拒绝**：v1 在头 CRC 通过后检查 `version==1`，v2 的 version=2 返回 `ERR_VERSION`；不会进入载荷、不会静默改义。
- **新 v2 解码器对 v1 流必须拒绝**：version≠2 一律 `ERR_VERSION`（即使载荷只含 v1 合法码字）。新解码器不兼容 v1 YUVA。
- 新解码器对 version=2 但 layout≠0 的流返回 `ERR_LAYOUT`（v2 未定义 layout 1）；flags 必须恰为 0x01，否则 `ERR_FLAGS`；header_bytes 必须为 20，否则 `ERR_HEADER_BYTES`。
- 两版本同一位置的不同码字解释：v1 中首字节 0xC0..0xFD 全部是非法 QOI 码字（旧 C++ `qn_rgba9.hpp` 对 tag=3 只接受 0xFE/0xFF，其余返回 `ERR_QOI_CODE`；旧 FORMAT 只写了 0xFC/0xFD，此处以旧实现为准补全）；v2 把 0xC0..0xDF 定义为 17 bit 颜色引用，0xE0..0xFD 仍为 `ERR_QOI_CODE`。旧 v1 编码器从未产生 0xC0..0xFD，因此旧流不受影响。
- 没有帧级“回退 QOI/QOY”模式，没有额外版本标志或逐图模式选择。不提供同一流同时按 v1/v2 猜解的路径。

## 2. 容器（20 B 头 + 载荷 + 12 B 尾，固定开销 32 B）

所有多字节整数 little-endian。载荷是 LSB-first 位流：字段值按 bit0→bitN-1 依次写入，字节内低位先填；写满 8 bit 即输出一个载荷字节。**未用高位补 0**。

### 2.1 20 B 头

| offset | 字节 | 含义 |
|---:|---:|---|
| 0..3 | 4 | magic ASCII `QNA9` = `51 4E 41 39` |
| 4 | 1 | version = **2** |
| 5 | 1 | layout = **0**（RGBA32 packed） |
| 6 | 1 | flags = **0x01**（bit0=ALPHA；其它位必须 0） |
| 7 | 1 | header_bytes = **20** |
| 8..11 | 4 | width u32 LE |
| 12..15 | 4 | height u32 LE |
| 16..19 | 4 | header_crc32 = CRC-32/ISO-HDLC（zlib.crc32 口径，反射多项式 0xEDB88320，初值/异或 0xFFFFFFFF）over bytes 0..15 |

- W,H ≥ 1 且 ≤ `1<<24`（16777216）；原始字节数 `4*W*H`。不检查/转换输入内容。
- ALPHA 恒为全分辨率 straight alpha，位于每像素第 4 字节 A。

### 2.2 尾部与长度

- payload 字节数 `P = ceil(payload_bits/8)`；最后一字节未用的高位必须全为 0。
- 12 B 尾：`payload_bits` u64 LE（载荷实际 bit 数，不含补齐） + `payload_crc32` u32 LE（CRC-32/ISO-HDLC over **全部 P 个载荷字节，含最后字节的零补齐位**）。
- 流总长必须恰为 `20 + P + 12`，尾后不允许任何字节。`payload_bits` 不得溢出。
- 编码器单遍追加：先写 20 B 头 → 按 push_row 追加载荷 → finish 时字节补齐、写 12 B 尾；不回填头、不预扫描整帧。

## 3. 位序、状态与哈希

- `prev`：32 bit 打包 `R<<24 | G<<16 | B<<8 | A`，初值 `0x000000FF`=(0,0,0,255)，跨行保持。
- `color[64]`：QOI RGBA 槽，**初值全 0**（因此 (0,0,0,0) 在写槽前可用 INDEX slot 0；零初始化槽的 RGB=(0,0,0) 也可被引用并配上任意新 A）。hash `qoi_slot(v)=(3R+5G+7B+11A)&63`。
- `left`：每行开始 `(0,0,0,0)`，表示左像素的域变换 `(R-G, G, B-G, A)`（mod 256），跨完整组保持，仅行首清零。
- `hint[64]`：**仅编码器使用**的 64×uint8 表，初值全 0；解码器没有 hint、没有第二张解码表。更新规则见 §5。

## 4. QOI RGBA 像素码字（v2）

在 MASK 的已变化像素与短尾 `same=0` 后使用。首字节 b0 为 8 bit 字段（LSB-first 写入/读出）：

| b0 | 码字 | 位数 | 语义 |
|---|---|---:|---|
| 0x00..0x3F | INDEX | 8 | slot=b0&63，v=color[slot]；直接输出 v |
| 0x40..0x7F | DIFF | 8 | dr=((b0>>4)&3)-2, dg=((b0>>2)&3)-2, db=(b0&3)-2；RGB=prev.RGB+(dr,dg,db) mod 256；A=prev.A |
| 0x80..0xBF | LUMA | 16 | 读 b1；dg=(b0&63)-32；dr=dg+((b1>>4)&15)-8；db=dg+(b1&15)-8；RGB=prev.RGB+(dr,dg,db) mod 256；A=prev.A |
| **0xC0..0xDF** | **REF17** | **17** | 见 §4.1；RGB=color[slot].RGB + 新 A |
| 0xE0..0xFD | 非法 | — | 解码返回 `ERR_QOI_CODE`（MASK 与短尾同） |
| 0xFE | RGB | 32 | 读 R,G,B；A=prev.A |
| 0xFF | RGBA | 40 | 读 R,G,B,A |

- 读出 b0 后，若属 INDEX/DIFF/LUMA/RGB/RGBA/REF17，得到像素 `v` 后**总是**执行 `color[qoi_slot(v)]=v; prev=v`（INDEX 也重写同一槽；REF17 按新完整 RGBA 更新；既可能落在引用槽也可能落在另一槽）。短尾/掩码中由码字产出的像素计为 changed；解码器不因“结果恰好等于 prev”拒绝合法码字。不存在 hint 的码流字段。
- 编码器只对 **v≠prev** 的像素选码；v==prev 在 MASK 中 mask bit=0、在短尾 same=1（若整组 v==prev 则走 RUN，见 §6/§7）。

### 4.1 REF17（17 bit 颜色表引用）

设当前位位置为 `P`，`slot∈0..63`，新 alpha 为 `A`：

| 相对位 | 宽度 | 字段 |
|---|---:|---|
| P..P+4 | 5 | `slot` 的 bit0..bit4（写入首字节的低 5 bit） |
| P+5..P+7 | 3 | `0,1,1`（首字节高 3 bit 为 `110`） |
| P+8 | 1 | `slot>>5`（slot 的 bit5） |
| P+9..P+16 | 8 | 新 A，bit0..bit7 |

等价地：先写 8 bit 数值 `0xC0 | (slot & 0x1F)`，再写 1 bit `(slot>>5)&1`，再写 8 bit `A`；共 17 bit。首字节 **0xC0..0xDF** 全部 64 个 slot 合法（高 3 bit=110，低 5 bit=slot 低位）。整个 17 bit 字段若按 LSB-first 组装为一个整数，其值为 `((uint32)A << 9) | ((uint32)(slot>>5) << 8) | (0xC0 | (slot & 31))`。注意位流是 LSB-first，首字节先发送 slot 的低 5 bit，再发送高 3 bit `110`；解码实现应把前 8 bit 作为整个字节判断 `(b0&0xE0)==0xC0`，不要先吞一个“110”前缀。

- 解码：`slot=(b0&31) | (next_bit<<5)`；读 `A`；`RGB=color[slot].RGB`；`v=(RGB<<8)|A`；然后按 §4 更新 `color[qoi_slot(v)]=v` 与 `prev=v`。没有其他查找表。slot 可指向从未写过的零初始化槽（RGB=0），合法。
- 截断：若在 17 bit 内（首字节后缺 1 bit 高位或缺 8 bit A）位流结束，解码返回 `ERR_BITS`（作为显式尾部字段的流）或由外层映射为 `ERR_TRUNCATED`（严格前缀/长度不配）。

## 5. 编码器 hint 与 QOI 选码

`hint[64]` 为 64 个字节，begin 时全 0。对**每个 v≠prev 的像素**（无论它位于 GW8、COPY_UP、MASK、INDEX 还是短尾；即使整组最终选 GW8/COPY_UP 不发送 QOI 码字也一样），按下列顺序处理：

```
rgbkey = (3*R + 5*G + 7*B) & 63
slot   = (3*R + 5*G + 7*B + 11*A) & 63   // = qoi_slot(v)
h      = hint[rgbkey]                     // 先取旧 hint
```

1. 若 `color[slot] == v` → 选 **INDEX**（8 bit，slot）：INDEX 优先级最高，即使 hint 候选 RGB 匹配也不写引用。
2. 否则，若 `A != prev.A` 且 **旧** `color[h].RGB == v.RGB`（即 `((color[h]>>8)&0xFFFFFF) == (R<<16|G<<8|B)`）→ 选 **REF17**，slot=h，A=当前 A（17 bit）。
   - 必须用写入前的 `color` 快照验证；特别地当 h==slot 且旧槽 RGB 与 v.RGB 不同时，必须回落 literal，不能先写入 `color[slot]=v` 再比较。
   - 只做这一次单槽探测，不扫描全表/其它槽；不做“全表参考按槽序取首个匹配”（那是 22 bit 对照实验，不属于 RGBA10）。
3. 否则按旧 QOI 字面量优先级：若 `A == prev.A`，计算 mod-256 signed 差分 `dr,dg,db`、`drdg=(int8)(dr-dg)`、`dbdg=(int8)(db-dg)`：
   - dr,dg,db∈[-2,1] → **DIFF**（8 bit）；
   - 否则 dg∈[-32,31] 且 drdg,dbdg∈[-8,7] → **LUMA**（16 bit）；
   - 否则 → **RGB**（32 bit，0xFE+RGB，A 不变）；
   - 若 A≠prev.A 且 hint 不匹配 → **RGBA literal**（40 bit，0xFF+R+G+B+A）。
4. 选码完成后统一提交状态：`color[slot]=v; prev=v; hint[rgbkey]=(uint8_t)slot`（即 `(rgbkey+11*A)&63`）。同组内逐像素进行，后一像素看到前一像素更新后的 color/prev/hint。
5. v==prev 的像素完全跳过：不选码、不更新 color/prev/hint（MASK 位为 0；短尾 same=1）。整组 8 个都等于当前 prev → RUN（不更新任何状态）。

编码器在决定组模式**之前**就对全组执行上述逐像素选码/状态提交，用所得每像素位数算 `cost_mask`；若最终选 GW8/COPY_UP，这些 color/prev/hint 更新仍然保留（与解码器对 GW8/COPY_UP 普通像素的 note_plain 更新一致；hint 仅编码器有）。参考码字只替代原本会选 0xFF+RGBA 的位置；INDEX/DIFF/LUMA/RGB 的选码不变。

## 6. 载荷语法：完整组与短尾

每行先按 8 像素完整组（32 B 原始）扫描，行尾 `r=W%8`（0..7）像素为短尾。完整组写一个前缀（LSB-first 位序列）：

- `0`（1 bit）= **GW8_4**
- `10`（LSB-first值1，2 bit：先1后0）= **RUN**
- `110`（LSB-first值3，3 bit：先1,1后0）= **MASK**
- `111`（值7，3 bit）= **COPY_UP**

### 6.1 GW8_4
- 4 个 3-bit 宽度码，顺序 (R-G, G, B-G, A)。宽度码 c 解码为 w：c=0→0；c=1..7→c+1（2..8 bit）。
- 残差按 **像素交织（pixel-interleaved）** 写出：对 k=0..7，依次写第 k 像素的 R-G（`w_r` bit）、G（`w_g` bit）、B-G（`w_b` bit）、A（`w_a` bit），全部 LSB-first；即 `for k=0..7 { R-G(w_r), G(w_g), B-G(w_b), A(w_a) }`。宽度码顺序仍是 (R-G, G, B-G, A)。**不是 channel-major**（不是“先 8 个 R-G，再 8 个 G，再 8 个 B-G，最后 8 个 A”）；按 channel-major 解实际流会导致像素错位且无法回环。某通道 w=0 时每个像素该通道的字段均无数据位（残差视为 0）。
- 对域值 V：`d=int8((V-left)&255)`；`u=d>=0?2d:-2d-1`（0..255）；`left` 逐像素更新为该域值。解码 `d=unzigzag(u)=（u&1）?-(u>>1)-1:u>>1`；`tr=(left_r+d_r)&255` 等；像素 `R=(tr+tg)&255,G=tg,B=(tb+tg)&255,A=ta`。域值范围 0..255；行首 left 全 0，行内跨组保持。
- 解码 GW8 的普通像素：若 `v!=prev` 则 `color[qoi_slot(v)]=v; prev=v; changed++`（不改变 hint，解码器无 hint）。

### 6.2 RUN
- 后接 8-bit `count_minus_1`，`groups=count_minus_1+1`（1..256）。
- 仅当组内 8 像素全等于当时 prev 时编码；输出 groups×8 个 prev，prev/color 不变；**不跨行**，groups 必须 ≤ 本行剩余完整组数，否则 `ERR_RUN`。
- 编码器将连续全等组累计；达到 256 组、遇到非 RUN 组、或行尾（含短尾前）flush；每行独立，flush 顺序即出现顺序。

### 6.3 MASK + QOI 像素码字
- 后接 8-bit mask；bit k（值 (mask>>k)&1，k=0..7）表示第 k 像素是否≠当时 prev。
- k=0..7：bit0 → 输出当前 prev（不更新任何状态）；bit1 → 读一个 §4 的 QOI 像素码字（INDEX/DIFF/LUMA/RGB/RGBA/**REF17**），输出 v 并按 §4 更新 color/prev；随后 mask 为 0 的像素输出更新后的当前 prev。
- 编码器选码/状态/位数在扫描时已按 §5 完成。MASK 仅在 `cost_gw > cost_mask` 且非 equal_up 时选择。

### 6.4 COPY_UP
- 仅当 **y>0 且 4W≤49152** 时合法（否则 `ERR_PREFIX`）。该完整组 32 B 与上一行同 x 的 32 B 逐字节相同，解码直接复制；不改变 `left` 之外的组内预测依据（left 由组末输出像素重算，见 §7）。
- 解码复制后对 8 个普通像素按 §6.1 的 note_plain 规则更新 color/prev（v!=prev 才更新），并计 changed。编码器对上一行相同且预算允许的组强制用 COPY_UP（只要 changes>0；changes==0 优先 RUN）；y=0 或预算不足不检查/不使用，改用其它模式。
- 预算恰好 49152 B（W=12288）合法；12289（49156 B）不允许。

### 6.5 短尾（W%8=r，1..7 像素）
- 对 x=W-r..W-1 逐像素写 1 bit `same`：
  - `1`：输出当前 prev；不改 color/prev/hint；不计 changed。
  - `0`：读一个 §4 QOI 像素码字（**可为 REF17**；可为 INDEX/DIFF/LUMA/RGB/RGBA），输出并更新 color/prev；编码器按 §5 同时更新 hint。
- 短尾无组前缀、无 mask；每像素最多 1+40 bit（引用时 1+17）。短尾后行结束；短尾不参与后续完整组，不更新 left（也无后续组使用）。每行都先 flush 未输出的 RUN 再进入短尾。

## 7. 模式选择与状态流（编码器）

每个完整组（8 像素，x 递增）：
1. 计算 8 像素的 GW8 域 ZigZag 值（更新行内 left）；同时按 §5 对每个 v≠prev 的像素做选码候选并更新 color/prev/hint、累计 `pxbits=Σ每变化像素位数`（8/16/32/40/17）。
2. `changes==0`：加入 pending RUN（达 256 先 flush），不写其他位；跳到下一组。
3. 否则先 `flush_run()`（若 pending>0：写 RUN 前缀值1 2 bit + 8 bit count_minus_1；run_bits+=10，run_codes++）。
4. 计算 `cost_gw=13+8*(wR+wG+wB+wA)`；`cost_mask=11+pxbits`（3 bit 前缀+8 bit mask + 每变化像素码字位数；引用像素只计 17 bit）。
5. `equal_up=(y>0 && 4W≤49152 && 本组32B==上一行同x的32B)`；若 equal_up → 写 3 bit 值7（COPY_UP）。
6. 否则若 `cost_gw <= cost_mask` → GW8（相等取 GW8）：写 1 bit 0 + 4×3 bit 宽度码 + 8 个像素交织的 ZigZag 残差（对 k=0..7 依次写 R-G、G、B-G、A 各 w 位，见 §6.1）。
7. 否则 → MASK：写 3 bit 值3（110）+8 bit mask + 按 k 写 mask=1 像素的 QOI 码字（REF17 按 §4.1 字段写 17 bit；其余整字节写 1/2/4/5 字节）。
8. 完整组结束后（无论模式）`left := 域(组末输出像素)`：GW8 等价于逐像素累加；其它模式可直接由最后输出像素重算 `(R-G,G,B-G,A)`。行首 left 重置为 0。

行结束（所有完整组后）：flush pending RUN；写短尾（§6.5）。`finish()`：flush pending RUN（应为0）、把不足 8 bit 的 `acc` 补零成最后载荷字节、写 12 B 尾。编码器不得省略任何被强制选择的 RUN/COPY_UP，也不得对像素逐图选选项——模式完全由上述代价与顺序决定。

## 8. 解码校验、错误码与统计

### 8.1 解码校验顺序（实现）
`stream空→长度≥4→magic→长度≥20→header_crc→version==2→header_bytes==20→layout==0→flags==0x01→宽高合法→长度≥32→读尾字段(payload_bits u64 LE@len-12, crc@len-4)→若 20+ceil(bits/8)+12==len：校验 payload_crc→校验末字节零补齐→容量→解码→consumed==payload_bits；否则按尾字段/显式语法兜底区分 truncated/trailing/crc/padding`。

- 要求：`raw_len_out` 在头合法后返回所需 `4*W*H`；`raw==nullptr` 或 `raw_cap<raw_len` 且其他头/尾检查通过时返回 `ERR_CAPACITY`（可用于容量查询）。
- 任意严格前缀（任意 cut<完整长度）必须返回非 OK。载荷字节被改而未修 CRC → `ERR_PAYLOAD_CRC`；尾后追加/插入多字节 → `ERR_TRAILING` 或非 OK；`payload_bits` 与实际消费位数不一致 → 非 OK（`ERR_BITS` 等）；非零补齐位 → `ERR_PADDING`。
- 头错误：magic≠QNA9→`ERR_MAGIC`；len∈[4,19]→`ERR_TRUNCATED`；头 CRC 不符→`ERR_HEADER_CRC`；version≠2（含 v1）→`ERR_VERSION`；header_bytes≠20→`ERR_HEADER_BYTES`；version=2 layout≠0→`ERR_LAYOUT`；flags≠0x01→`ERR_FLAGS`；W/H=0 或 >1<<24→`ERR_DIMENSIONS`。
- 载荷错误：RUN 计数超过本行剩余完整组→`ERR_RUN`；y=0 或 4W>49152 出现 COPY_UP→`ERR_PREFIX`；QOI 首字节 0xE0..0xFD→`ERR_QOI_CODE`；17 bit 引用在首字节/高位/A 不足→`ERR_BITS`（显式尾流）或外层 `ERR_TRUNCATED`。
- 状态码数值与 alpha9 一致：`OK=0, ERR_ARG=1, ERR_RAW_SIZE=2, ERR_CAPACITY=3, ERR_MAGIC=4, ERR_HEADER_CRC=5, ERR_VERSION=6, ERR_HEADER_BYTES=7, ERR_LAYOUT=8, ERR_FLAGS=9, ERR_DIMENSIONS=10, ERR_TRUNCATED=11, ERR_TRAILING=12, ERR_PAYLOAD_CRC=13, ERR_PADDING=14, ERR_BITS=15, ERR_OVERFLOW=16, ERR_PREFIX=17, ERR_RUN=18, ERR_QOI_CODE=19, ERR_IO=20, ERR_NESTED=21`（ERR_NESTED 仅为旧 YUVA 预留，v2 RGBA 不使用；ERR_IO 仅流式 sink 失败；ERR_ARG/ERR_RAW_SIZE 为 API 参数错误）。

### 8.2 解码器状态与循环
- begin：`color[64]=0`，`prev=0x000000FF`，每行 left 清零；无 hint。每行完整组按 §6 前缀分支，GW8/COPY_UP 用 note_plain 更新，MASK 中 mask=0 输出当前 prev、mask=1 读 QOI 码字并按 §4 更新（REF17 按 §4.1）。短尾按 §6.5。每完整组末用组末输出像素重算 left（或 GW8 累计）。最后读取 consumed 必须等于载荷实际 bit 数。
- 普通像素（GW8/COPY_UP）与显式 QOI 码字的更新差异：**普通像素仅 v!=prev 才更新 color/prev；显式 QOI 码字（含 INDEX/引用）解码后总是赋值 color[qoi_slot(v)]=v、prev=v 并计 changed**。编码器只对 v!=prev 选显式码字，故规范编码流中两者一致。

### 8.3 统计（`qna10::RgbaStats`）
字段：`payload_bits,payload_bytes,total_bytes; groups,gw8_groups,run_groups,mask_groups,copy_up_groups,flat_groups,run_codes; changed_pixels,raw_tail_pixels; qoi_index,qoi_diff,qoi_luma,qoi_rgb,qoi_rgba,qoi_ref17; gw8_bits,run_bits,mask_bits,copy_up_bits,tail_bits`。
- 编码器：`payload_bits`=实际写入位总数= `gw8_bits+run_bits+mask_bits+copy_up_bits+tail_bits`；`mask_bits=11+pxbits`（含引用 17 bit）；`tail_bits=Σ(1+码字位数或1)`；`gw8_bits=13+8*Σw`；`run_bits=10*run_codes`；`copy_up_bits=3*copy_up_groups`。
- 解码器填同样的 `groups/modes/run_codes/changed_pixels/raw_tail_pixels/qoi_*` 与 `payload_bits/payload_bytes/total_bytes`，不填 `gw8_bits/run_bits/mask_bits/copy_up_bits/tail_bits`（编码器专用；测试用 `stats_modes_equal` 比较模式与 qoi 计数）。
- `qoi_*` 只统计**实际写出**的 MASK 内码字与短尾码字（GW8/COPY_UP 中的像素不计入 qoi_*，但仍计入 changed_pixels 与状态）。`qoi_rgba` 只计 0xFF+RGBA literal；引用计 `qoi_ref17`。
- 上界：`encode_bound_rgba10(W,H)=32+8*W*H+64=32+2*4*W*H+64 B`（最坏完整组 GW8 269 bit/MASK 331 bit < 512 bit；短尾最多 41 bit/像素≤64 bit/像素 = 2×原始，够容纳引用）。实现实际输出须 ≤ 该界。

## 9. 与 QNC2 / 旧实验的关系

- 本文实际流容器仍是 **QNA9 v2**（magic QNA9、version=2、layout=0、20 B 头 + 12 B 尾）。QNC2 等统一容器若承载同一 payload，必须保存相同的 LSB-first payload 位串、`payload_bits` 语义与末字节零补齐；容器 magic/字段/CRC 由统一容器规范另行定义，不改变本载荷语法。工具层迁移时用同一 payload 逐位/回环对拍。
- alpha9 v1 QNA9（RGBA/YUVA）与新格式只有“版本+RGBA 码字空间”差异；v2 RGBA 中 GW8/RUN/MASK/COPY_UP/短尾/左状态/COPY_UP 预算/RUN 规则与 alpha9 一致。旧 v1 RGBA 流可继续被旧 alpha9 解码器解；新解码器对旧流明确 `ERR_VERSION`。旧 v1 YUVA 不在本候选读写范围。
- 本候选不实现 22 bit 整表参考、不实现 A 差分/短 A 对照、不逐图挑方案；不报告性能、SIMD、CUDA。

## 10. 测试向量（实际编码，完整流含头尾）

```
t1: W=1,H=1 raw RGBA=[00 00 00 80]
    stream (35 B, sha256=4905350c22146990cd8adffacb04ba3c0daf5f441ff2602a92a128d8983466c8)
    514e4139 02000114 01000000 01000000 cf019b77 | 800102 | 1200000000000000 ff9261e9
    解码：tail same=0 → REF17 slot=0(首字节 C0,高位0), A=80 → (0,0,0,128)；payload_bits=18(0x12)

t2: W=2,H=1 raw RGBA=[01 01 08 FF, 02 02 10 3F]（h==k 旧槽冲突，必须回落 RGBA literal）
    stream (40 B, sha256=b2fb6d03a7be00206fd6969ecb99ae585fa33a878f7df4b1c1b2049558eb0dc4)
    514e4139 02000114 02000000 01000000 2c0614f9 | 421ffd0b0840fc00 | 3a00000000000000 96c6f74c
    payload_bits=58；第1像素 LUMA，第2像素 0xFF literal；qoi_ref17=0、qoi_rgba=1

t3: W=9,H=1 raw RGBA=[(00 00 00 FF)×8, 00 00 00 80]（RUN + 非整组短尾引用）
    stream (36 B, sha256=9457a0b05c68192eec599e1ec23da0dfe9028857a438817ba1ac46f7360777ae)
    514e4139 02000114 09000000 01000000 7a1a7ea4 | 01000608 | 1c00000000000000 cd9779c1
    结构：1 个 RUN 组(值 prev=0,0,0,255) + 1 bit same=0 + REF17 slot0 A=0x80；payload_bits=28
```

（SHA 与流字节由 `rgba10_tool encode` 实际产生；t1/t2/t3 均已实际解码并 `--expect` 逐字节相等。更多 bit-exact/错误用例见 [rgba10_test.cpp](rgba10_test.cpp) 与 [results/test.log](results/test.log)。）

## 11. 变更记录

- RGBA10（本轮）：在 alpha9 QNA9 v1 RGBA 语法上新增 version=2 容器与 17 bit 单次 hint 颜色引用（0xC0..0xDF）；编码器 64×1B hint 全路径逐像素更新；旧 v1 流由新解码器明确 `ERR_VERSION` 拒绝，旧解码器因 version=2 也拒绝本流；0xE0..0xFD 保留非法。其余载荷语法与 alpha9 相同。
- **文档勘误（verify10 复核；仅文字，代码/实际流/数字均不变）**：§6.1 与 §7 第 6 步原先把 GW8_4 残差描述为 channel-major，错误。alpha9 v1 实际流、RGBA10 实际流以及两份实现均为 **pixel-interleaved**：`for k=0..7 { R-G(w_r), G(w_g), B-G(w_b), A(w_a) }`，宽度码顺序仍为 (R-G,G,B-G,A)。实现 [qn_rgba10.hpp] 的编码写作循环与解码读取循环本来就是像素交织，未改任何代码/码流/结果数字。
