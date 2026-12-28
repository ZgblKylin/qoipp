# QOI Next 正式 C99 参考核心 FORMAT（c99ref12 / 798 计行基线）

> 第十三轮文档同步：文件名保留 `c99ref12`，但本文件对应已由用户采纳为当前四布局正式 C99 参考基线的 798 计行头文件（SHA-256 `D8D2A977…84F0`）。其码流语义与旧 `c99ref11` 873 行基线经对拍一致；本文所列为现行四布局正式规则。

本文件描述 [qoi_next.h](qoi_next.h) 实际实现与接受的最终 QNC2 码流。正式核心只接受以下 layoutflags：`0x00` RGB24、`0x01` I420（flags7）、`0x24` RGBA32（RGBA10 + 第二表 b=8）、`0x15` YUVA420P（ROW RUN + gap8）。旧 `0x04/0x05/0x0D` 与候选 `0x1C/0x2C` 不是正式入口，统一 `ERR_FLAGS`；旧目录/旧工具保留历史语义。所有多 bit 整数在 payload 中 **LSB-first** 先写低位；显式写出的字段位序在下面逐项说明。

## 1. QNC2 外壳

```
"QNC2" 4B | layoutflags 1B | width ULEB128 1..3B | height ULEB128 1..3B
| payload (位流按 LSB-first 打包，末字节未用高位必须为 0) | CRC32 u32LE 4B
```

- `layoutflags` 合法值仅 `0x00, 0x01, 0x15, 0x24`。位含义沿用 QNC2：bit0..1 基础布局（1=平面）、bit2 ALPHA、bit3..5 SYNTAX；但**只按完整 flags 查表，不猜解其它组合**。
- ULEB128：每字节低 7 位有效、最高位续；最多 3 字节（21 bit）；必须最短：多字节最后一字节不得为 `0x00`。解码 `w==0||h==0`→`ERR_DIMENSIONS`；`w>65536||h>65536`→`ERR_LIMIT`；超 3 字节/第4字节→`ERR_LIMIT`；字节不足→`ERR_TRUNCATED`；非最短→`ERR_GRAMMAR`。
- 宽高合法 1..65536。raw 字节数用 u64 推导：RGB `w*h*3`，RGBA `w*h*4`，I420 `w*h+2*cw*ch`，YUVA `2*w*h+2*cw*ch`，其中 `cw=ceil(w/2), ch=ceil(h/2)`；raw >0xFFFFFFFF 或超 `size_t`→`ERR_LIMIT`。
- 头长=7..11B（magic4+flags1+LEB w1..3+LEB h1..3），尾固定 4B。头/尾/长度均不另存 raw_size、bits、总长度、宽度版本。
- 解码全序：magic（旧 `QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT`→`ERR_LEGACY`，未知→`ERR_MAGIC`，不足4B→`ERR_TRUNCATED`）→flags→ULEB/宽高/raw 上限→payload 语法→长度（`need=ceil(pos/8)`：`need<payload_bytes`→`ERR_TRAILING`，`need>payload_bytes`→语法读取先报 `ERR_TRUNCATED`）→末字节未用高位（`pos%8 != 0` 且最高未用位非0→`ERR_PADDING`）→CRC32/ISO-HDLC（初值/反射多项式 0xEDB88320/终异或同 zlib；覆盖 `[0,total-4)`，u32LE 存尾）不符→`ERR_CRC`→成功。任一失败释放、清零输出、不返回部分 raw。
- 编码只接受 `d->width/height∈[1,65536]`、`d->format∈{RGB,RGBA,I420,YUVA420P}`、flags 约束见 §7；生成最短 ULEB、末字节补零、全流 CRC。分配/写失败 `ERR_CAPACITY`。

## 2. RGB24（layoutflags 0x00，RGB8 四模式组）

- 像素 3B R,G,B。每行按 x 从左到右处理，8 像素为一组（仅当剩余≥8）；不足 8 的短尾按行尾单独处理。颜色状态 `QnState`：64 槽 `color[64]` 初始全 `0xFFFFFFFF`，`prev=0x00000000`，无 hint 条目用于 RGB。`rgbkey=(3R+5G+7B+11·255)&63=(3R+5G+7B+53)&63`，`k=rgbkey`；`qn_note(v)` 仅在 `v!=prev` 时 `color[k]=v; prev=v`。（勘误：c99ref11/FORMAT 原文漏写 `11·255=53`；RGBA 的 hint 键不同，见 §3。）
- 每组计算 8 像素的通道预测残差：对 4 通道编码 vv=(R-G,G,B-G,A)（RGB 仅前3）；相对当前行上一重建像素的 vv 差做 ZigZag → `z[j][k]=zz(vv_cur−vv_prev)`（以字节回绕差值）；每通道所需宽度等级 `W(m)=0 if m=0; 2 if <4; 3 if <8; 4 if <16; 5 if <32; 6 if <64; 7 if <128; 8`。全零变化像素组（8 像素 v==prev）累计 RUN。
- 组模式（前导码）：
  - 组前缀按位判定（LSB-first 读）：先读 1bit：`0`→GW8（再读每个实际通道 3bit `q`：q=0 表示该通道 W=0，否则 W=q+1；随后 8 个像素，每像素按 R-G,G,B-G,A 的顺序各写 W bit 的 ZigZag 残差；4 通道共 13bit 头，3 通道共 10bit 头）；若首 bit=`1`，再读 1bit：`0`→RUN（`10`+8bit `run−1`，计数1..256，只覆盖整组，编码端超过256先 flush）；若仍为`1`，再读 1bit：`0`→MASK（`110`+8bit mask+置位像素码字），`1`→COPY_UP（`111`）。
  - COPY_UP 仅 y>0 且 `row_bytes≤49152`（RGBA W≤12288、RGB W≤16384）且 8 像素整组与上一行同位置逐字节相等；否则该前缀为错误（`ERR_PREFIX`）。解码复制上行 8 像素并按顺序对每像素 `qn_note`（v!=prev 时更新状态）。
  - GW8 解码按预测逐像素重建并 `qn_note`，块末以最后输出像素重算 left 预测；残差在每像素内按 R-G,G,B-G,A 通道顺序（像素交错，不是 channel-major）。
  - MASK：`110` + 8bit mask + 对每个置位 bit 从低位到高位重发该像素的一个 QOI 码字（见 §3 码字）；未置位像素重复 `prev`。
  - COPY_UP：`111`，仅当 y>0 且 `row_bytes<=49152`（4W≤49152 即 W≤12288 for RGBA，RGB 对应 3W≤49152）且 8 像素整组与上一行同位置逐字节相等。解码复制上行 8 像素并按顺序对每个像素 `qn_note`（v!=prev 时更新 color/prev/hint/tab2）。
  - 编码每组的模式选择：若整组全等 prev→累计 RUN；否则先尝试 COPY_UP（若条件满足）；否则按预算：GW8 成本 `cg = (ch==4?13:10) + Σ 8*W(通道最大残差)`（13/10=前缀+通道宽度码的位数），MASK 成本 `11 + Σ 被改变像素的实际选码位数（pxbits）`（11=前缀 1+1+1+8）；`cg <= 11+pxbits` 取 GW8（平局取 GW8），否则 MASK。注意编码器为算成本会为每个变化像素调用统一选码/提交函数（见 §3、§4），即使最终用 GW8/COPY_UP 也会按最终重建像素更新所有表。
- 行尾（width 非8倍数）：RGB 每像素直接写 24bit R,G,B（LSB-first 字节序），并 `qn_note`；RGBA 每像素 1bit `same`：`1` 不写码字重复 prev；`0` 写一个 RGBA QOI 码字（含 REF17/INDEX2）。短尾不受 8 像素组预测/GW8 影响。
- 所有模式解码后 `prev`=最后重建像素；GW8 的 left 预测值在每组末由最后输出像素重新初始化。解码 GW8 的 zigzag 反变换：`unzz(u)= u&1 ? -((u>>1)+1) : u>>1`，逐通道加回预测并按字节回绕。

## 3. RGBA32（layoutflags 0x24：RGBA10 + 第二表 b=8、12-bit INDEX2）

### 3.1 状态与槽

- 像素打包 `v = R<<24 | G<<16 | B<<8 | A`。`prev` 初始 `0x000000FF`。`color[64]` 初始全 0；`hint[64]` 初始全 0；`tab2[256]` 初始全 0。
- `qoi_slot(v) = (3R+5G+7B+11A)&63`；`rgbkey=(3R+5G+7B)&63`；`bucket(v) = (uint32_t)(v * 2654435761u) >> 24`（32 位乘法回绕后取高 8 位）。
- 编码器统一提交（只有 v!=prev 才调用）：先选码（读取旧表/第二表），随后 `color[qoi_slot(v)]=v; hint[rgbkey]=qoi_slot(v); tab2[bucket(v)]=v; prev=v`。查找必须先于写入；v==prev 不发码也不改任何表。
- 解码器维护 `color[64], tab2[256], prev`（不需要 hint）：显式 QOI 码字/REF17/INDEX2 解码成功后，照旧无条件 `color[qoi_slot(v)]=v; prev=v`；其中 `tab2` 仅在 **v!=旧 prev** 时写 `tab2[bucket(v)]=v`（INDEX2 写回同一 bucket 是幂等）。非码字重建路径（GW8 8像素逐个、COPY_UP 每像素）仅在 v!=prev 时更新 color/tab2/prev；RUN 输出 prev 不改；MASK 未置位与短尾 same=1 不改。

### 3.2 码字（按优先级）

对 v!=prev，编码端先算旧 RGBA10 最佳码字（原语义完全保留）：
1. 若 `color[qoi_slot(v)] == v` → 8-bit INDEX（首字节 0..63，后无字段）。
2. 否则，若 A 变了（`a!=pa`）：若旧 hint 命中：`slot=hint[rgbkey]`，`(color[slot]>>8)==(v>>8)`（同 RGB，取旧 RGB 表项）→ 17-bit REF17：首字节 `0xC0 | (slot & 31)`，随后 1 bit `slot>>5`，随后 8-bit 新 A（共17）；否则 40-bit RGBA literal：首字节 `0xFF`，随后 R,G,B,A 各8bit（共40）。
3. 否则（A 未变）：DIFF 8bit：`0x40 | (dr+2)<<4 | (dg+2)<<2 | (db+2)` 当 dr,dg,db∈[-2,1]；LUMA 16bit：首字节 `0x80 | (dg+32)`（dg∈[-32,31]），次字节 `((rd+8)<<4) | (bd+8)`（rd,bd∈[-8,7]，rd=dr−dg,bd=db−dg 按 8bit 有符号差）；否则 RGB literal 32bit：`0xFE`，随后 R,G,B 各8bit，A 保持 prev A（共32）。
4. **新增**：若 `tab2[bucket(v)] == v` 且 `old_bits > 12`，改用 INDEX2：首 8bit `0xE0 | (idx & 15)`，随后 4bit `idx>>4`，共 **12 bit**。`old_bits` 是上面选出的旧最佳价；旧 INDEX8/DIFF8 仍优先，REF17/LUMA16/RGB32/RGBA40 命中第二表时被 12bit 替代；并列不用（实际旧码长集合 {8,16,17,32,40} 与12无并列）。若第二表未命中或 12 不严格更短，用旧码字。

解码：首字节 `b` 的判定：
- `b < 0x40`：INDEX8，`v=color[b&63]`（RGBA color 初始 0 合法，无未初始化拒绝）。
- `0x40..0x7F`：DIFF；`0x80..0xBF`：LUMA（多读1字节）；`0xC0..0xDF`：REF17（多读1bit slot 高+8bit A）；`0xE0..0xEF`：**INDEX2**（新 profile）：读4bit hi，`idx=(b&15)|(hi<<4)`，`v=tab2[idx]`，校验 `idx == (uint32)(v*2654435761u)>>24` 否则 `ERR_GRAMMAR`（未写非0槽 tab2=0 → bucket(0)=0 ≠ idx；仅零初始化槽0/v=0合法）；`0xF0..0xFD`→`ERR_GRAMMAR`；`0xFE` RGB literal（读3字节，A=prev A）；`0xFF` RGBA literal（读4字节）。
- 所有显式码字解码后执行 §3.1 的 color/prev/tab2 更新；短尾 same=0 与 MASK 置位像素可发任意上述合法码字（含 INDEX2）。
- 17bit REF17 的旧 color 表/hint 仍完全有效；hint 的更新随每次 v!=prev 的提交执行，因此第二表不会改变旧 hint 语义。

## 4. I420（layoutflags 0x01，flags7 原义）

- 三平面 Y(U,V) 固定顺序：Y=W×H，U=V=ceil(W/2)×ceil(H/2)；每平面独立重置 left 预测与上一行；无 alpha。完整块 16 样本，短尾 n=1..15 用 GH；每平面 y=0 行直接 CODED 行（无 row COPY 位）；y>0 行首 1bit：`1`=COPY_ROW（整行复制上一行，不读块）；`0`=CODED 行（继续块码流）。短尾全用 GH，无旧原始字节短尾。
- 行内：16 样本全零 LEFT 块优先累计 zero-RUN（连续 full 块）；zero-RUN token `tag15(1111)+ext0+8bit count−1`：count 1..256，仅整 16 样本块；编码 count≥4 用 token，<4 用多个 tag0（全零 GH）；解码 RUN 越过行尾/短尾→`ERR_RUN`。其它块按 GH/Rice/tag14/UP。
- GH 基础：按 LEFT 残差 `u[i]=zz(sample−prev)`（块首 prev=0/上一像素）计算，标签 tag 0..7 定宽（`W={0,2,3,4,5,6,7,8}`，标签=W−1；tag0 全零），8..13 Rice k=0..5（一元 q 个 0+1，再 k bit 低位），14 截断 Rice（u<4：u 个0+1；u≥4：四个0+8bit u；解码 u<4→`ERR_GRAMMAR`）；**没有 k=6 普通 Rice**。
- UP 块（仅 y>0 有上行）：`tag15+ext1+4bit inner（0..14）` 后跟 GH 块；编码选 `pu.bits+5 < lp.bits` 才用 UP；解码 `inner==15`→`ERR_GRAMMAR`（I420 无 gap8），无上行 UP→`ERR_PREFIX`（实际旧顺序先读 inner，inner15先判GRAMMAR），首行其它 ext1 也 UP→PREFIX。`qn_gh_get` 对 Rice q>255/u>255→`ERR_BITS`；位不足→TRUNCATED。
- 本核心 I420 **不含** ROW RUN 与 gap8；0x15 的 gap8 解析不在 0x01 启用。

## 5. YUVA420P（layoutflags 0x15：ROW RUN + gap8，SYNTAX=2）

### 5.1 平面与行包络

- 四平面固定 Y→U→V→A；Y=W×H、U=V=ceil(W/2)×ceil(H/2)、A=W×H（全分辨率，straight alpha）。每平面独立 row-run 状态与首行判定；四平面都结束后只在整个 payload 末尾补零一次。
- 每平面逐行 y=0..ph−1：
  - `0`：CODED_ROW，后接该行块码流（见 §5.2）；y=0 也写 `0`，显式确定。
  - `10`：REPEAT_RUN（仅 y>0，否则 `ERR_PREFIX`）+ gamma(n)：把上一行复制到接下来 n 行；`n∈[1, ph−y]`，否则 `ERR_RUN`；n 行共享同一行内容。
  - `11`：CONST_RUN（任意 y）+ 8bit v + gamma(n)：把常量 v 填接下来 n 行；`n∈[1, ph−y]`，否则 `ERR_RUN`。
- gamma(n) 编码：`k=floor(log2 n)` 个 `0`，随后 n 的 k+1 bit（MSB-first；含最高位1），总 2k+1。解码读连续 0 至首个 1 得 k（k>16→`ERR_RUN`），再读 k bit 低位 r，n=(1<<k)|r；n 必≥1。编码先按整行常量→CONST、否则 y>0 且整行等上行→REPEAT、否则 CODED_ROW；同类同值的相邻行合并计数（CONST 要求 v 同，REPEAT 无值），平面末 flush。
- 解码接受任何合法包络（不强制最短/同编码策略），只需 n 范围合法；各平面结束重置待定状态。

### 5.2 CODED_ROW 块结构与 gap8

完整 16 样本块/短尾 n=1..15 的原 flags7 过程（zero-RUN/GH/Rice/tag14/legacy UP）与 §4 相同，**另增加 gap8 候选**：

- 读 4bit `tag`。若 tag!=15：直接按 GH 读 LEFT 块（短尾同）。若 tag==15：读 1bit `ext`。
  - ext=0：zero-RUN：8bit count−1，count∈[1, 可容纳 full 块数]；短尾 n!=16→`ERR_RUN`；只在完整 16 样本块；全零 LEFT 编码优先仍走 RUN，不比较 gap8。
  - ext=1：读 4bit `inner`。若 inner==15→**gap8**：读 1bit `pred`（0=LEFT,1=UP）。即使 y=0 也写该 bit；`pred==1 && y==0`→`ERR_PREFIX`；`pred==0` 首行合法。**先识别 gap8 再做首行 UP 检查**。若 inner∈0..14→旧 UP/GH：`y==0`→`ERR_PREFIX`，否则按 `inner` 作 GH 标签解码 UP 块。
- gap8 body（对 n 个样本，predictor 由 pred 选）：
  - `u[i]=zigzag((int8_t)(sample[i]−pred_i))`；LEFT 的 pred_i 为块首上一重建样本（x==0 为0）或块内前一重建样本；UP 的 pred_i 为同平面上一行同列样本。
  - 从左到右：每个零残差连续段长度 g≥0（`g=0` 合法）后若有非零：写 `gamma(g+1)`，再写该非零 u 的 8bit（LSB-first）；然后继续。若末尾是零残差段：写 `gamma(g+1)` 后块结束。若末尾是非零：写完其 8bit u 即块结束，无额外结束符。
  - 解码：循环 `i=0`；读 gamma→`g = n_gamma−1`；若 `g > n−i`→`ERR_RUN`（跨块）；将接下来 g 个样本写成预测值（UP 逐列取上行，LEFT 取上一重建样本（块首= x==0?0:cur[x−1]）），令 i+=g；若 i==n 结束；读 8bit u：`u==0`→`ERR_GRAMMAR`；按当前 predictor 应用 `cur=pred+unzz(u)`（字节回绕），i++；重复。所有 zero 段都实际写回重建值；未用位补零/长度/CRC 规则见 §1。gamma k>16→`ERR_RUN`。
  - 编码选择：对非 full 全零的任意块（含短尾）：`H_LEFT=4+bestGH(left)`；若有 up：`H_UP=5+4+bestGH(up)`（旧 UP 候选前缀 5bit）；`H_old=min(H_LEFT,H_UP)`；`G_LEFT=10+Σ_gamma(g+1)+8*nz(left)`，`G_UP` 同式（仅 y>0）；`G=10+min(G_LEFT,G_UP)`；仅 `G < H_old` 选 gap8；否则沿旧规则（UP 需 `H_UP<H_LEFT`）。gap8 内 `G_LEFT<=G_UP` 取 LEFT，否则 UP。完整 16 样本全部 u==0 的块由 RUN 处理，不选 gap8。
- 解码接受合法非最短 gap8（与旧码一样不做最小性检查）；只做结构/范围/值校验。

## 6. 编码 API 约束与错误码

```c
enum { QOI_NEXT_RGB=0, QOI_NEXT_RGBA=1, QOI_NEXT_I420=2, QOI_NEXT_YUVA420P=3 };
#define QOI_NEXT_KEEP 0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u
typedef struct { uint32_t width, height, format, colorspace, flags; } qoi_next_desc;
typedef struct { uint32_t width, height, format, flags; size_t header_size; } qoi_next_header;
int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
```

- encode：`format`→flags `RGB 0x00 / RGBA 0x24 / I420 0x01 / YUVA420P 0x15`；I420/RGB/RGBA 必须 `flags==0`；YUVA420P 必须 `flags==QOI_NEXT_ROW_RUN(1)`；否则 `ERR_FLAGS`。`pixels==NULL||d==NULL||out_stream==NULL||out_size==NULL`→ARG；w/h 0→DIMENSIONS，>65536→LIMIT；非法 format→FLAGS；raw 超限→LIMIT；分配/编码错误→CAPACITY。成功 `*out_stream=malloc`、`*out_size=完整流字节`。
- decode：`!stream||!d||!out_pixels`→ARG；先清零 d/输出；`out_format` 必须 KEEP 或等于流原生 format，否则 ARG。成功仅在所有检查通过后写 d（width/height/format/flags/colorspace=0）与 malloc 的 raw 指针；`flags` 对 0x15 为 1，其余 0。失败返回语法/容器错误码，`*out_pixels=NULL`、d 全零。
- 状态码：`OK=0, ERR_ARG=1, ERR_MAGIC=2, ERR_LEGACY=3, ERR_FLAGS=4, ERR_UNSUPPORTED=5（保留未用）, ERR_GRAMMAR=6, ERR_LIMIT=7, ERR_DIMENSIONS=8, ERR_TRUNCATED=9, ERR_TRAILING=10, ERR_PADDING=11, ERR_CRC=12, ERR_BITS=13, ERR_PREFIX=14, ERR_RUN=15, ERR_CAPACITY=16`。
- 正式核心只输出上述四 flags；不保留 YUVA 0x05 baseline、旧 flags 开关、旧 Rice k=6、旧 QNA9/QNC1 语法。旧流不静默猜测，返回 `ERR_FLAGS`/`ERR_LEGACY`；迁移/重封只在工具层。

## 7. 行数归属与未实现范围

- 正式核心=头文件 `QOI_NEXT_IMPLEMENTATION` 全部（容器必要校验、RGB/RGBA 码字/表、I420 flags7、YUVA ROWRUN+gap8、全部边界检查），**798 非空非纯注释/852 物理行（800 预算余 2；模块 29/66/270/303/130）**。旧 873/923 行为 `c99ref11` 历史基线。可选 CLI、测试、只读参考工具、工具层变体/重封不计。
- **固定历史/原位行编解码 API 未集成**：本核心只提供整图 malloc 接口，无流式 feed/finish、无固定历史/原位接口；不在 798 行内，也未在 C99 实测。C++14 工程原型独立于本 800 行预算，见 stream12/stream13 报告；不能当作已集成或 C99 净增。
- 可选 b6/b10 工具层适配不属正式格式；正式核心不接受 0x1C/0x2C。
