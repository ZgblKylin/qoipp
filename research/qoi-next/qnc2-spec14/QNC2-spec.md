# QNC2 v1 规范：八个正式 profile（第十四轮合入候选）

**状态与范围。** 本规范定义 QNC2 外封与八个正式载荷：RGB24 `0x00`、I420 `0x01`、RGBA32 `0x24`、YUVA420P `0x15`、I422 `0x41`、YUVA422P `0x55`、I444 `0x81`、YUVA444P `0x95`。QNC2 外壳与本文字节语义沿用第十一轮正式 C99 / `review-rate11` 的 798 计行基线，第十四轮以 `c99ref14`（八布局正式参考候选，800 计行预算）实现八布局与 copy799 §3.4 编码选择；`c99ref12`（798 计行）为历史四布局基线。各 YUVA profile 的 Alpha 仅定义为全分辨率最后一平面（straight、不预乘）；**最终 Alpha 载荷尚未作产品冻结**；其它 Alpha 优化载荷不在本规范内。NV12、其它 packed/hybrid YUV 适配不在本规范内；不声称任何性能结论。`D` 表示解码器必须遵守，`E` 表示当前 C99 规范编码器的选择规则（只约束编码输出；解码器须接受所有语法合法流，包括非最短编码，除明示的非规范检查外不做最小性判定）。位串一律按**传输先后**书写；数值字段 LSB-first：n-bit 值 v 的 bit j（`(v>>j)&1`）先发，j=0..n−1。

## 1. 容器、位序与校验

```
偏移  0..3   4      5..L-1                  L..L+P-1       L+P..L+P+3
      QNC2   flags  ULEB128 W | ULEB128 H    载荷 p bit      CRC32 u32LE
头长 L = 5 + len(LEB W) + len(LEB H) ∈ [7,11]；P = ceil(p/8)；合法总长 = L+P+4。
```

**正式 profile（只按完整 flags 查表；不拆位猜解）。** 对平面 profile，`cw=ceil(W/sx)`、`ch=ceil(H/sy)`，sx、sy 见下表；raw 为行主序连续字节，无行/平面填充；颜色不做转换，straight alpha 不预乘、透明像素隐藏 RGB 保留。

| flags | 名称 | 采样 sx×sy | raw 布局（按此顺序） | raw 字节数 | 载荷 |
|---:|---|---|---|---|---|
| `0x00` | RGB24 | 1×1（packed） | 每像素 R,G,B（3 B） | `3WH` | §3（RGB8 四模式） |
| `0x24` | RGBA32 | 1×1（packed） | 每像素 R,G,B,A（4 B，A 为 straight） | `4WH` | §3（b=8 第二表，12-bit INDEX2） |
| `0x01` | I420 | 2×2 | Y=`W×H`，U、V=`cw×ch` | `WH+2cwch` | §4（flags7 语法） |
| `0x15` | YUVA420P | 2×2 | Y=`W×H`，U、V=`cw×ch`，A=`W×H`（全分辨率，最后平面） | `2WH+2cwch` | §5（ROW RUN + gap8） |
| `0x41` | I422 | 2×1 | Y=`W×H`，U、V=`cw×H` | `WH+2cwH` | §4（flags7 语法） |
| `0x55` | YUVA422P | 2×1 | Y=`W×H`，U、V=`cw×H`，A=`W×H`（全分辨率，最后平面） | `2WH+2cwH` | §5（ROW RUN + gap8） |
| `0x81` | I444 | 1×1 | Y、U、V 均为 `W×H` | `3WH` | §4（flags7 语法） |
| `0x95` | YUVA444P | 1×1 | Y、U、V 均为 `W×H`，A=`W×H`（全分辨率，最后平面） | `4WH` | §5（ROW RUN + gap8） |

flags 位义仅作定位：bits0..1=LAYOUT（0 packed，1 planar），bit2=ALPHA，bits3..5=SYNTAX，bits6..7=SAMPLING（0=4:2:0，1=4:2:2，2=4:4:4，3=保留）。正式解码器只接受上表八个精确值；其余 248 个任何值（包括 `0x04`、`0x05`、`0x0D`、`0x1C`、`0x2C`、保留组合、保留位非零）→ `ERR_FLAGS`。其中 `0x04`=RGBA10（旧）、`0x05`=YUVA10 基线（旧）、`0x0D`=YUVA ROW RUN（旧 syntax1）、`0x1C/0x2C`=RGBA11 的 b=6/10 实验变体（10/14-bit INDEX2）；它们都**不是**正式 profile，正式核心不自作主张按别的载荷解释。`ERR_UNSUPPORTED` 为部分实现保留（只实现八个正式 profile 的子集时，可对已知合法但未实现的 profile 返回它）；完整参考 C99 对非八值一律 `ERR_FLAGS`。已有旧 magic `QNC1,QNRG,QNRY,QNY8,QNY9,QNA9,QNXT` → `ERR_LEGACY`；其它非 `QNC2` → `ERR_MAGIC`。QNC1/QNRG/QNA9 等旧流须显式重打包，绝不静默迁移。

**位序（表 1）。** 位号 j（0 起，按读/写先后）位于 `payload[j>>3]` 的 bit `(j&7)`；字节内 bit0 先。字段之间、像素之间、组/块/行/平面之间均**不补齐**，连续拼接；仅整帧末尾补到字节边界：若 `p%8≠0`，末载荷字节的高 `8−(p%8)` 位必须为 0（`D`，否则 `ERR_PADDING`）。例外：§5 的 Elias gamma 把计数 n 的 `(k+1)` 位按逻辑 MSB-first 发送，但这些逻辑位仍依次写入字节低位。

```
位序号 j:    0  1  2  3  4  5  6  7 |  8  9 10 11 12 13 14 15 | ...
字节与位:   payload[0] 的 b0..b7   |  payload[1] 的 b0..b7  | ...
含义:       先发字段最低位 → 下一字段；不按字节/行/平面补齐；仅整帧末补零
位串写法:   “10” = 先发 1 再发 0；“1111” = 四个 1；“10”作 2-bit 数值时值为 1
```


**ULEB128 宽高。** 每字节低 7 位数据（小端 7-bit 组），最高位=续位；最多 3 字节；必须最短：多字节编码的末字节不得为 `0x00`。例 `1→01, 127→7F, 128→80 01, 256→80 02, 65536→80 80 04`。`W` 后紧接 `H`。字节不足→`ERR_TRUNCATED`；多字节末零→`ERR_GRAMMAR`；`W==0||H==0`→`ERR_DIMENSIONS`；值>65536、或 3 字节后仍续、或需第 4 字节→`ERR_LIMIT`。宽高用 64-bit 算 raw 字节数（§上表），`>0xFFFFFFFF` 或超 `size_t`→`ERR_LIMIT`；实现可另设更小资源上限（`ERR_LIMIT`/`ERR_CAPACITY`）。头内不另存长度/版本/位长/头 CRC。

**CRC 与尾。** 尾只有末 4 B：`CRC-32/ISO-HDLC(stream[0..L+P))` 的 u32LE（反射多项式 `0xEDB88320`，初值/终异或 `0xFFFFFFFF`，等于 zlib.crc32）。覆盖头全部字节+全部载荷整字节（含末字节零补位）；CRC 自身不参与。无 `payload_bits`、`total_length` 或尾 CRC 之外的字段；载荷长度只能由语法推出。

**一次性解码校验顺序与错误（`D`）：**
1. `stream`、`d`、`out_pixels` 任一 NULL→`ERR_ARG`（不写 `d`/`*out_pixels`）；三者均非空后立即 `d` 清零、`*out_pixels=NULL`，其后任何失败均保持清零。`len<4`→`ERR_TRUNCATED`；magic 属上述旧表→`ERR_LEGACY`；否则≠`QNC2`→`ERR_MAGIC`。
2. `len<5`→`ERR_TRUNCATED`；flags 不在八值→`ERR_FLAGS`（见上）。
3. 依次读 W、H ULEB：依次可能 `ERR_TRUNCATED/GRAMMAR/LIMIT/DIMENSIONS`；算 raw；超限 `ERR_LIMIT`。
4. API 包装：`out_format` 须为 `KEEP=0xFFFFFFFF` 或流原生 format，否则 `ERR_ARG`（在头错误之后、长度检查之前）。再 `len<L+4`→`ERR_TRUNCATED`；`len==L+4`（零载荷；任何合法帧至少 1 bit）→参考 C99 返回 `ERR_LIMIT`；`payload_bytes>0x1FFFFFFFFFFFFFFF`（2^61−1）→`ERR_LIMIT`（参考实现防 `payload_bytes*8` 溢出）。分配输出失败→`ERR_CAPACITY`。
5. 从偏移 `L` 以可用位 `8*(len−L−4)` 为上限按 profile 解析载荷。任何位读取越过上限→`ERR_TRUNCATED`；语法类错误按各 profile（`ERR_GRAMMAR/ERR_BITS/ERR_PREFIX/ERR_RUN`）。完成后得消耗位数 `p`。
6. `P=ceil(p/8)`。若 `P<len−L−4`→`ERR_TRAILING`；若 `P>len−L−4`→`ERR_TRUNCATED`（通常已在读位时报错）；再验末字节未用高位→`ERR_PADDING`；再验尾 CRC→`ERR_CRC`。
7. 全通过才返回 `OK` 并建立 committed 视图；成功时填写 `d->width,height,format`、`flags`（`0x15/0x55/0x95`→1，其余 0）、`colorspace=0`。此前写入调用方缓冲/输出的字节均为 tentative；一次性 C99 失败时释放并返回空输出；流式实现必须到 CRC 通过才可提交。多错并存时按上述顺序的第一个适用检查报告。

## 2. 共用基本量：ZigZag、GH 块、gamma

**ZigZag/预测。** 有符号差 `d=(int8_t)(s−pred)`（模 256 落 −128..127）；`u = d≥0 ? 2d : −2d−1`（0..255）；反变换 `unzz(u)=(u&1) ? −((u>>1)+1) : (u>>1)`；重建 `s=(pred+unzz(u)) mod 256`。`W(m)`：`m=0→0；1..3→2；4..7→3；8..15→4；16..31→5；32..63→6；64..127→7；128..255→8`。GH 4-bit 标签 0..7 的定宽 `w` 依次为 `{0,2,3,4,5,6,7,8}`（标签=w==0?0:w−1；**没有 1-bit 宽度**）。3-bit 宽度码 `q` 解码为 `q==0?0:q+1`。

**GH 块（标签 0..14；长度 n=1..16；§4/§5 共用）。** 先读 4-bit tag；已知预测器 pred（LEFT 或 UP）；对 i=0..n−1 逐样本读残差并立即重建。

| tag | 模式 | 每样本读取（LSB-first） |
|---:|---|---|
| 0..7 | 定宽 `w=WT[tag]` | 读 `w` bit 得 u（w=0 → u=0，无位） |
| 8..13 | Rice `k=tag−8`（0..5） | 读一元 `q`=首个 1 之前的 0 个数（`q>255`→`ERR_BITS`）；读 `k` bit 低余数 low；`u=(q<<k)\|low`，`u>255`→`ERR_BITS` |
| 14 | 截断 Rice | 先读至多 4 bit：其中首个 1 之前有 z 个 0（z=0..3）→`u=z`；若前 4 bit 全 0，再读 8 bit 得 u，**u<4→`ERR_GRAMMAR`**；否则 u∈4..255 |

`tag=15` 不是 GH 体标签（只作外层扩展）。每个样本的重建：UP 时 `pred=above[x+i]`（同平面上一已解码行，y 必须>0）；LEFT 时 pred=prev，块首 `prev=(x==0?0:cur[x−1])`，块内 `prev`=本块前一重建样本；算出 `cur[x+i]=(pred+unzz(u))&255`，LEFT 再令 `prev=cur[x+i]`。位流不足→`ERR_TRUNCATED`。**解码器不要求最短宽度/Rice**（任何合法 tag/位长均接受）；只有标签 14 的转义 u<4 与 Rice 越界是上述结构错误。

**Elias gamma（正整数 n，非 n−1；§5 行 run 与 gap8 计数）。** `k=floor(log2 n)`；传输：k 个 0 bit，随后 n 的 k+1 位二进制，**最高位先**（首个为 1，再 k 个低位由高到低），共 2k+1 bit：`1→1`，`2→010`，`3→011`，`4→00100`，`15→0001111`，`256→8 个 0 + 1 00000000`。解码：数连续 0 到首个 1 得 k；**k>16→`ERR_RUN`**；再读 k bit，先读者为高位：`r=(r<<1)|bit`；`n=(1<<k)|r`（恒≥1）。读到 EOF 仍未结束→`ERR_TRUNCATED`。逻辑 MSB-first 仅指这些逻辑位顺序，字节仍 LSB-first。

## 3. RGB24 `0x00` 与 RGBA32 `0x24`：8 像素组、QOI 码字

### 3.1 状态与更新

RGB：`v=(R<<16)|(G<<8)|B`，`row_bytes=3W`。RGBA：`v=(R<<24)|(G<<16)|(B<<8)|A`，`row_bytes=4W`。`color[64]` 初值 RGB 为 `EMPTY=0xFFFFFFFF`（RGB 有效值只有 24-bit，`0xFFFFFF` 是白色不是 EMPTY）；RGBA 为全 0。`prev` 初值 RGB=`0x000000`，RGBA=`0x000000FF`。RGBA 另有 `tab2[256]`（全 0）与**仅编码器**的 `hint[64]`（全 0）；解码器无 hint。RGB 无 hint/tab2。

- `slot(v)`：RGB `(3R+5G+7B+11·255)&63 = (3R+5G+7B+53)&63`；RGBA `(3R+5G+7B+11A)&63`。`rgbkey`（仅 RGBA hint）=`(3R+5G+7B)&63`。RGBA `bucket(v)=((uint32_t)(v*2654435761u))>>24`（32-bit 乘法回绕后取高 8 位）。
- 每行开始 `left` 域值清零：RGB `(R−G,G,B−G)`，RGBA `(R−G,G,B−G,A)`（mod 256）。完整组无论模式，组末 `left=(最后输出像素的域值)`；短尾不参与 `left`。
- **普通更新**（GW8、COPY_UP、RGB 短尾的每像素）：仅当 `v≠prev`：RGB `color[slot(v)]=v`；RGBA `color[slot(v)]=v; tab2[bucket(v)]=v`；然后 `prev=v`。`v==prev` 不改任何表/prev。
- **显式码字更新**（MASK 的 mask bit=1、RGBA 短尾 `same=0` 后的 QOI 码字）：得 v 后令 `oldprev=prev`；**无条件** `color[slot(v)]=v; prev=v`（即使 v==oldprev；旧的 QOI 语义，目标是 `slot(v)` 而非 INDEX 的源槽）；RGBA 仅当 `v≠oldprev` 时写 `tab2[bucket(v)]=v`。
- **不更新**：RUN 输出的像素；MASK bit=0 重复的 prev；RGBA 短尾 `same=1` 的 prev。`hint` 仅编码器使用：RGBA 编码器每次 `v≠prev` 的普通/显式提交（含 GW8、COPY_UP、MASK 变化像素、短尾）均写 `hint[rgbkey]=slot(v)`；解码器从不读/写 hint。

### 3.2 完整组（8 像素；x=0,8,16,…；仅剩 ≥8 时）

前缀按传输顺序逐位读：首 bit `0`→GW8；否则第二 bit `0`→RUN；否则第三 bit `0`→MASK、`1`→COPY_UP（即位串 `0` / `10` / `110` / `111`）。逐组解码如下：

- **GW8**：读 `nc` 个 3-bit 宽度码（RGB `nc=3` 顺序 R−G,G,B−G；RGBA `nc=4` 顺序 R−G,G,B−G,A），位宽 `w`：`q==0→0`，`q=1..7→q+1`；随后 8 像素**像素交织**：k=0..7，依次对每个通道 j 读 `w_j` bit 的 u（`w_j=0` 则无位、u=0），域值 `tv[j]=(left[j]+unzz(u[j]))&255`，更新 `left[j]=tv[j]`。输出（域值非最终 RGB）：RGB `R=(tv[0]+tv[1])&255,G=tv[1],B=(tv[2]+tv[1])&255`；RGBA 同式且 `A=tv[3]`。每像素输出后做普通更新。总位数 RGB `10+8Σw`，RGBA `13+8Σw`。
- **RUN**：读 8-bit `cm1`，`n=cm1+1`（1..256 组）；必须 `n ≤ floor(W/8)−x/8`（当前行剩余完整组数），否则 `ERR_RUN`。输出 `n×8` 个当前 `prev`；不改 prev 和颜色表，组末照常更新 left；只覆盖完整组，不进入短尾/不跨行；首组/行首也可用（`prev` 为初值或上行保留值）。
- **MASK**：读 8-bit `mask`（bit k 对应组内第 k 像素，k=0 最左）。k=0..7：bit=0 → 输出当前 `prev`，不改 prev 和颜色表；bit=1 → 读一个 §3.3 码字得 v，输出 v 并执行显式码字更新。后一像素看到更新后的 prev/表。
- **COPY_UP**：仅 `y>0` 且 `row_bytes≤49152`（RGB `3W≤49152`，即 W≤16384；RGBA `4W≤49152`，即 W≤12288）；否则 `ERR_PREFIX`。把上一行同 x 的 8 个像素原样复制到输出（RGB 24 B / RGBA 32 B），再按 k=0..7 对每个像素做普通更新；组末 `left=最后复制的像素域值`。

**短尾**（每行所有完整组之后，`r=W%8` 个像素，x=W−r..W−1；无组前缀/掩码）：RGB 每像素依次读 R,G,B 三个 8-bit 字段并普通更新；RGBA 每像素读 1-bit `same`：`1`→输出当前 prev 且不改状态，`0`→读一个 §3.3 码字并显式更新。短尾前不读/不写 RUN；短尾不更新 `left`。

### 3.3 QOI 像素码字（MASK bit=1 与 RGBA 短尾 same=0 共用；LSB-first 连续位流，非字节对齐）

先读 8-bit 字段 `b0`（数值；各位在流中仍低位先）。总位数含 b0。

| b0（数值） | 总位 | 解码（RGB 与 RGBA 的差异明示） |
|---:|---:|---|
| `0x00..0x3F` | 8 | **INDEX**：`s=b0&63`，`v=color[s]`。RGB：`v==EMPTY`→`ERR_GRAMMAR`；否则 R,G,B 取 v。RGBA：`color` 初值 0 合法（INDEX 0 可得 (0,0,0,0)）；R,G,B,A 取 v。 |
| `0x40..0x7F` | 8 | **DIFF**：`dr=((b0>>4)&3)−2, dg=((b0>>2)&3)−2, db=(b0&3)−2`；RGB=prev.RGB+(dr,dg,db) mod256；RGBA 同且 A=prev.A。 |
| `0x80..0xBF` | 16 | **LUMA**：再读 8-bit b1；`dg=(b0&63)−32, dr=dg+((b1>>4)&15)−8, db=dg+(b1&15)−8`；RGB 按 prev RGB 加；RGBA 同且 A=prev.A。 |
| `0xC0..0xDF` | 17 | **仅 RGBA — REF17**：读 1-bit hi，再读 8-bit 新 A；`slot=(b0&31)\|(hi<<5)`；`v=(color[slot].RGB, A)`（R,G,B 取 color[slot]，A 用新值；从未写过的零初始化槽 RGB=0 也合法）。RGB 下非法。 |
| `0xE0..0xEF` | 12 | **仅 RGBA（0x24）— INDEX2**：读 4-bit hi；`idx=(b0&15)\|(hi<<4)`；`v=tab2[idx]`；必须 `idx==bucket(v)`，否则 `ERR_GRAMMAR`；然后 R,G,B,A 取 v。未写过的非 0 槽读 0→bucket(0)=0≠idx 被拒；仅槽 0/v=0 合法。RGB 下非法。 |
| `0xF0..0xFD` | — | 两种 profile 均 `ERR_GRAMMAR` |
| `0xFE` | 32 | **RGB literal**：再依次读 R,G,B 各 8-bit（字段低位先）；RGB 得 (R,G,B)；RGBA 得 (R,G,B,prev.A)。 |
| `0xFF` | 40 | **RGBA literal**：再依次读 R,G,B,A 各 8-bit；RGB 下非法→`ERR_GRAMMAR`。 |

因此 RGB 非法首字节为 `0xC0..0xFD` 与 `0xFF`（`0xFE` 为 RGB literal）；RGBA 非法首字节恰为 `0xF0..0xFD`。码字完成后按 §3.1 的显式码字更新统一提交（REF17 的 A 只来自流中的 8 bit；INDEX2 写回 `tab2[bucket(v)]=v` 是幂等的，且只在 `v≠oldprev` 时）。

### 3.4 规范编码器选择（E；解码不依赖）

完整组按 k=0..7 扫描：先像素计算 GW8 域残差并更新行内 `left`（即使 v==prev 也更新）；v==prev 时 mask bit=0、不选码、不改表；v≠prev 时置 mask bit、`changes++`、用当前 `prev,color,hint,tab2` 选码（RGB 只有 `prev,color`）、累计 `pxbits`，并**立即提交**（`color[slot(v)]=v; prev=v`；RGBA 同时 `hint[rgbkey]=slot(v); tab2[bucket(v)]=v`）。同组后续像素看到新状态；即使最终选 GW8/COPY_UP 未发送码字，这些提交也保留。选码优先级：
1. RGB（仅此一类）：`color[slot(v)]==v`→INDEX 8；否则 DIFF 条件（dr,dg,db 均∈[−2,1]）→DIFF 8；否则 LUMA 条件（dg∈[−32,31]，`rd=(int8_t)(dr−dg)`、`bd=(int8_t)(db−dg)` 均∈[−8,7]）→LUMA 16；否则 RGB 32。此处 dr,dg,db 为 `(int8_t)(R−prevR)` 等模 256 差。
2. RGBA：① `color[slot(v)]==v`→旧 INDEX 8（最高优先，命中第二表也不换）；② 否则若 `A≠prev.A`：取旧 `h=hint[rgbkey]`，若旧 `color[h].RGB==v.RGB`→REF17（slot=h, 新 A）17，否则 RGBA literal 40；③ 否则（A 未变）按 RGB 的 DIFF 8/LUMA 16/RGB literal 32 规则（RGB 字段不变）；④ 若 `tab2[bucket(v)]==v` 且旧最佳位数>12（即严格更短；旧长集合 {8,16,17,32,40}，12 只胜 16/17/32/40）→INDEX2 12。查表必须先于写表。

组模式：`changes==0` 的完整组进入挂起 RUN 段（长度 L=1..256 组）；达到 256 组先 flush；遇到 `changes>0`、短尾或行末先 flush；pending 期间不写其它位。**RGBA 的挂起 RUN 段同时记录 `all_up`：段内每组均满足 `up=(y>0) ∧ (row_bytes≤49152) ∧ (本组 8 像素字节==上一行同 x 8 像素)`；flush 时若 L∈{1,2,3} 且 `all_up`，写 L 个 COPY_UP 前缀 `111`（共 3L bit=3/6/9），否则写一个 RUN token（`10`+8-bit `cm1=L−1`，共 10 bit，覆盖 L×8 像素）。** RGB 与其余情况保持 RUN（任一不匹配、L≥4、y=0 或 row_bytes>49152 均 RUN）。随后处理当前组：若 `equal_up`（y>0、row_bytes≤49152、本组 8 像素字节==上一行同 x 8 像素）→COPY_UP（3 bit；即使 changes>0；RGB 24 B / RGBA 32 B）；否则 `cg=(RGBA?13:10)+8Σw`（w 对各通道 OR 后的 ZigZag 残差取 `W(·)`）、`cm=11+pxbits`；`cg≤cm`→GW8（平手取 GW8），否则 MASK。GW8 写前缀0+各通道3-bit宽度码 `q=w?w−1:0`+像素交织残差；MASK 写前缀 `110`+8-bit mask+按 k 递增写 mask=1 的已选码字。RUN flush、短尾前均先结束挂起 RUN。行首 `left=0`；组末按最后输出像素重算（GW8 等价）。行末先 flush RUN，再写短尾。`finish`：末字节补零、追加 CRC 尾。所有 v≠prev 像素（含 GW8/COPY_UP/短尾）都更新 `hint[rgbkey]=slot(v)`（RGBA）；`qn_slot` 用 A 项，`rgbkey` 不含 A。**D 不依赖 E：同一个 8 像素组允许 RUN 或 COPY_UP 等任意语法合法表示；解码器接受旧 RUN-only 编码器的流，也接受新的短段 COPY_UP；不新增解码操作码，不改变码字/状态语义。**

## 4. 无 alpha 平面 flags7：I420 `0x01` / I422 `0x41` / I444 `0x81`

三个 profile 共用本节语法，仅各平面维度按 §1 表：I420 `cw=ceil(W/2),ch=ceil(H/2)`；I422 `cw=ceil(W/2),ch=H`；I444 `cw=W,ch=H`。平面顺序 Y,U,V；每平面 `pw×ph` 独立解码、独立重置首行/LEFT/上一行状态（无跨平面复制或预测）。无 alpha，无 ROW RUN/gamma，无 gap8。行内块长 `n=min(16,pw−x)`；n=16 为完整块，行末 n=1..15 为短尾，**短尾也走 GH，无原始字节短尾**。每平面的行：
- `y=0`：无行标志位，直接从 x=0 读块。
- `y>0`：行首先读 1 bit：`1`→COPY_ROW：立刻把上面一行本平面的 `pw` 字节复制为当前行，不读块、不再有其它位；`0`→CODED_ROW：继续按下面读块直到 x=pw。

**CODED_ROW 块（x=0,16,…；每块先读 4-bit tag）。**
- tag 0..14：按 LEFT GH 块（§2）解 n 个样本，预测器块首 `prev=(x==0?0:cur[x−1])`。
- tag=15：读 1-bit `ext`。`ext=0`→**zero-RUN**：仅 n=16，否则 `ERR_RUN`；再读 8-bit `c−1`，`c=1..256`；必须 `c≤(pw−x)/16`，否则 `ERR_RUN`；把当前左值 `pv=(x==0?0:cur[x−1])` 连续填 `c×16` 个样本，`x+=16c`，继续（不跨行/不覆盖短尾）。`ext=1`→读 4-bit `inner`：**顺序是先读 inner 再判首行**；`inner=15`→`ERR_GRAMMAR`（无 alpha flags7 的 I420/I422/I444 没有 gap8 体）；`inner=0..14` 且 `y==0`→`ERR_PREFIX`；`y>0` 时用 UP 预测器 `above[x+i]` 解 GH 体（长度 n，body tag=inner）。即 UP 总前缀 5 bit（`1111`+`1`）加内部 GH 的 4-bit 标签（UP 相对 LEFT 多 5 bit）。

填充位只在三平面全部完成后补一次；平面/行之间不齐。截断/补零/尾随/CRC 按 §1。`tag14`/Rice 错误同 §2；首行直接出现 tag0..14 的 LEFT 块合法；首行 tag15+ext1+inner0..14→`ERR_PREFIX`；首行 inner=15 先报 `ERR_GRAMMAR`。**E（规范编码器）：** 每行 y>0 且整行==上行→写行位1并结束该行，否则写0（y=0 无位）。完整块 LEFT 残差全零→累计 zero-RUN；在非零完整块/短尾/行末 flush：每满 256 块写 `1111 0`+8 bit `count−1=255`（256 块）；余数 r：`4≤r<256` 写一个 `1111 0`+`r−1`，`1≤r≤3` 写 r 个独立 `0000`，r=0 不写。其它块（非零完整块、所有短尾）：对 LEFT/UP 各算 GH 最小候选（定宽按 `W(OR u)`、Rice k=0..5、tag14；代价分别为 n·w、n(1+k)+Σ(u>>k)、Σ(u<4?u+1:12)；平手优先定宽，再较小 k，再 tag14；`H_n=4+最小代价`）。y>0 时 UP 仅当 `H_n(uU)+5 < H_n(uL)` 严格成立才选（写 tag15+ext1+inner=最优GH标签+UP 体）；否则 LEFT。y=0 只 LEFT。完整全零 LEFT 块直接进 RUN，不比较 UP（flags7 无 gap8）；短尾左残差全零仍按上述 GH 选择（不并入 RUN）。三 profile 的 I422/I444 仅按 §1 表改变 pw/ph，其余块语法与错误规则完全同 I420。

## 5. 带 alpha 的平面 ROW RUN + 四平面 gap8：YUVA420P `0x15` / YUVA422P `0x55` / YUVA444P `0x95`

三个 profile 共用本节语法，几何按 §1 表（0x15 为 2×2，0x55 为 2×1，0x95 为 1×1）；四平面 Y,U,V,A 顺序，**A 始终全分辨率 `W×H` 且为最后平面（straight）**；每平面 `pw×ph` 独立；四平面完成后只补一次零。**行级包络**（每平面 y=0..ph−1，行首按位读前缀，不按字节对齐）：

| 传输位 | 名称 | 后续 | 解码（D） |
|---|---|---|---|
| `0` | CODED_ROW | 该行块流 | 调用下方块解码一行，y+=1；y=0 也显式写此 0；y>0 时它兼作非复制信号 |
| `10` | REPEAT_RUN | gamma(n) | 仅 y>0，否则（在 gamma 之前）`ERR_PREFIX`；读 n；`1≤n≤ph−y` 否则 `ERR_RUN`；把上一已解码行的 pw 字节复制为接下来 n 行；y+=n |
| `11` | CONST_RUN | 8-bit v，gamma(n) | 任意 y（含 0）；读 v（0..255）再 gamma(n)；`1≤n≤ph−y` 否则 `ERR_RUN`；接下来 n 行全部填 pw 个 v；y+=n |

run 不跨平面；平面开始时无上一行，各记录清零。CODED_ROW 的 `above`=同平面第 y−1 行（y>0 时；若此前是 run，则 above 是 run 填出的行内容）。LEFT 在每个 CODED_ROW 行首重置为 0；RUN/复制不改写本平面之外状态。gamma 及错误见 §2。

**CODED_ROW 内块（x=0,16,…；n=min(16,pw−x)；每块先读 4-bit tag）：**
- tag 0..14：LEFT GH 块（§2），长度 n，含短尾 n=1..15。
- tag=15：读 `ext`。`ext=0`→legacy zero-RUN，与 §4 的 zero-RUN 完全相同（仅 n=16；`ERR_RUN` 否则；8-bit c−1；c≤(pw−x)/16；填 c×16 个左值 pv；x+=16c；短尾位置出现→`ERR_RUN`）。`ext=1`→读 4-bit `inner`：
  - `inner=0..14`：legacy UP GH：`y==0`→`ERR_PREFIX`；否则用 above 预测器按 §2 解 GH 体（body tag=inner，长度 n）。**必须读完 inner 后才判首行**。
  - `inner=15`：**gap8**（0x15/0x55/0x95 的合法扩展，不是 flags7 的嵌套错误）。再读 1-bit `pred`（0=LEFT，1=UP；**y=0 时该位仍必须存在且只能为 0**；`pred==1 && y==0`→`ERR_PREFIX`；y>0 两者均可）。块头共 10 bit：`tag=1111 | ext=1 | inner=1111 | pred`。

**gap8 体（长度 n 个样本，n=16 或 1..15 短尾）。** 按 pred 取预测器：LEFT 时块首 `pv=(x==0?0:cur[x−1])`，块内 pv=上一重建样本；UP 时每个样本的预测器为 `above[x+i]`。从 i=0 循环到 i=n：
1. 读 `gamma` 得 `gn≥1`；`g=gn−1`。若 `g > n−i`→`ERR_RUN`（零段越过块尾）；`k>16` 的 gamma 错误见 §2。
2. 写 g 个零残差样本：LEFT 每个都等于当前 pv（pv 不变）；UP 每个等于 `above[x+i+j]`。令 i+=g。
3. 若 i==n → 块结束（允许以零段结尾：编码器只写了 `gamma(g+1)`，无其它计数/结束符）。否则读 8-bit `u`：**u==0→`ERR_GRAMMAR`**；`d=unzz(u)`；预测器 `p = UP ? above[x+i] : pv`；`cur[x+i]=(p+d)&255`；LEFT 令 `pv=cur[x+i]`；i++，回到 1。

`g=0` 合法（先读 gamma(1)=单个 `1`，再读非零 8-bit u）；如果块以非零残差结束，写完该 8 bit 即结束、**没有终止符**。解码器接受合法但非最短的 gap8（例如完整全零 LEFT 块用 `gamma(n+1)` 的 gap8 也可解），只做结构/范围/值检查。`tag14`、Rice 错误同 §2。

**E（规范编码器）：** 行包络按整行单遍：若整行 pw 个样本全等→CONST_RUN（即使 y>0 且该行也等于上行，**常量优先于 REPEAT**）；否则若 y>0 且整行==上一行→REPEAT_RUN；否则写 `0`+CODED_ROW。相邻行同类合并：CONST 须 v 相同；REPEAT 只要求同类；遇到不同类/CODED/平面末先 flush 旧 run；编码器只保存 kind/value/count，不预扫描整图。块：先按 §4 的完整块规则处理 LEFT 全零完整块的 zero-RUN（flush 规则/代价完全同 §4；短尾左全零不并入 RUN）。对其余每个块（非全零完整块、所有短尾 n=1..15）：`H_old=min(H_LEFT, y>0 ? H_UP : ∞)`，其中 `H_LEFT=H_n(uL)`，`H_UP=5+H_n(uU)`（§4 的 GH 最优候选及平手规则）；`G_LEFT=10+Σ gammaBits(g+1)+8·nz(uL)`，`G_UP` 同式（仅 y>0）；`gammaBits(m)=2⌊log2 m⌋+1`，g 为各零残差段长度，nz=非零残差个数；`G=min(G_LEFT,G_UP)`（y=0 时只 `G_LEFT`）。**仅当 `G<H_old` 严格更短**才选 gap8，pred 取 LEFT 当 `G_LEFT≤G_UP`（平手 LEFT）否则 UP；否则选旧模式：UP 仅当 `H_UP<H_LEFT` 严格（平手 LEFT），否则 LEFT。y=0 时 pred 恒 0、只比较 gap8 LEFT。每个平面的最后 flush 行 run 与零残差 run；四平面连续、整帧末只补一次零。

## 6. 示例、最小流、边界与 800 行口径

**示例（完整流，hex 字节按传输顺序）。** `check_examples.py` 按本文规则独立解码下表全部流并生成 `examples.json`；`crosscheck_ref.py` 用 `c99ref14` 的 C99 参考核心重编码/解码同一输入做交叉核对。任一行都可由头长 L、载荷 P 字节与尾 CRC 逐字节复算；`p` 为载荷位数，`P=ceil(p/8)`，总长 `L+P+4`。

| 名称 | flags | W×H | p | P | 完整 hex |
|---|---:|---|---:|---:|---|
| RGB24_RUN1 | 0x00 | 8×1 | 10 | 2 | `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E` |
| I420_16x1_zero | 0x01 | 16×1 | 12 | 2 | `51 4E 43 32 01 10 01 00 00 1E 4C DD EF` |
| RGBA32_1x1_INDEX0 | 0x24 | 1×1 | 9 | 2 | `51 4E 43 32 24 01 01 00 00 90 DC 59 0E` |
| RGBA_COPY_UP_1group | 0x24 | 8×2 | 13 | 2 | `51 4E 43 32 24 08 02 01 1C 4D 40 0D 7C` |
| RGBA_COPY_UP_2groups | 0x24 | 16×2 | 16 | 2 | `51 4E 43 32 24 10 02 05 FC 41 18 C6 2D` |
| RGBA_COPY_UP_3groups | 0x24 | 24×2 | 19 | 3 | `51 4E 43 32 24 18 02 09 FC 07 95 7F FA 74` |
| RGBA_RUN_4groups | 0x24 | 32×2 | 20 | 3 | `51 4E 43 32 24 20 02 0D 34 00 EB EC E5 7F` |
| I422_8x1_zero | 0x41 | 8×1 | 12 | 2 | `51 4E 43 32 41 08 01 00 00 27 6B 83 22` |
| YUVA422P_8x1_zero | 0x55 | 8×1 | 44 | 6 | `51 4E 43 32 55 08 01 03 1C E0 00 07 08 AB A2 A0 D8` |
| I444_8x1_zero | 0x81 | 8×1 | 12 | 2 | `51 4E 43 32 81 08 01 00 00 FC 83 96 CB` |
| YUVA444P_8x1_zero | 0x95 | 8×1 | 44 | 6 | `51 4E 43 32 95 08 01 03 1C E0 00 07 08 E3 A1 67 60` |

RGBA COPY_UP 例的像素均为 `(0,0,0,255)`（首行与初始 `prev=0x000000FF` 相同→1 个 RUN/多个完整组；第二行同上一行→按 §3.4 写 1/2/3 个 COPY_UP，4 组仍写 RUN），故载荷 10+3/6/9/10 bit；raw 为 2 行同色。新四布局全零例中，I422/I444 每平面仅 GH tag0（4 bit×3=12）；YUVA422P/YUVA444P 每平面 CONST_RUN（`11`+8-bit 0+gamma(1)，11 bit×4=44）。旧布局其余逐 bit 例（RGBA literal、REF17→REF17→INDEX2、YUVA gap8/短尾）继续由 `check_examples.py` 的独立解码器覆盖并保留在 `examples.json`。

**边界摘要（D）：** 非法首字节、INDEX(EMPTY)、INDEX2 校验失败、tag14 u<4、Rice 越界、越行 RUN、首行 UP、gap8 零段越界或 u==0、截断/补零/尾随/CRC 错、旧 magic、非正式 flags 一律非 OK；完整枚举见 §1–§5 与验证脚本。合法非最短码字/宽度/Rice/UP/gap8/行包络必须接受；四个 alpha YUV profile（0x15/0x55/0x95）首行合法 LEFT gap8 不得误拒；I422/I444 的奇数宽高按 §1 表取整，无边缘填充样本。

**800 行口径与不做：** C99 参考核心为单头文件 `qoi_next.h` 的整图 API，按 `c99ref14/count_lines.py` 口径计行：去掉 `//` 与 `/* */` 注释后，任一非空白物理行计 1 行（预处理、宏、typedef、表、校验均计）；`qnref.c` CLI、测试、规范与构建器不计。`c99ref14` 候选实测 **799 计行**（物理 848，预算 800，余 1；模块 api / bit+crc / RGB+RGBA / planar / container = 35/62/274/305/123）；后续规范功能不得突破 800。本规范不定义 NV12、其他 packed/hybrid YUV 适配或流式/工程层接口；不声称性能结论；`hint/tab2` 与 cost 平手规则只约束编码一致性，解码器只执行上述语法与结构检查。
