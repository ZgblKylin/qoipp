# QNC2 0x15 — YUVA11：ROW RUN + 四平面 gap8 稀疏残差块规范

状态：第十一轮实验 profile，**由 lead 确认错误分类后冻结本文字节级语义**（本轮不冻结最终 Alpha 载荷，不宣称最终格式）。对应实现 `qn_yuva11.hpp`、`yuva11_tool.cpp`、`yuva11_compare.cpp`、`yuva11_test.cpp` 与独立解码器 `yuva11_py.py`。实测见 [REPORT.md](REPORT.md)、[results/comparison.csv](results/comparison.csv)、[results/summary.json](results/summary.json)。

本文定义新的 QNC2 `layoutflags=0x15`（LAYOUT=1, ALPHA=1, SYNTAX=2）里的 **YUVA420P ROW RUN + 四平面 gap8 稀疏残差块**。QNC2 外壳与 `0x05`（YUVA10 基线）、`0x0D`（YUVA ROW RUN）的含义完全不变；旧 profiles 的既有码流逐位同义。`packed`/`hybrid` 只是 [review-rate10] 的估算消融列，**不是本规范的一部分，没有实际码流语法**。

相关旧文档（只读参考，未修改）：[container10/FORMAT.md](../container10/FORMAT.md) 定义 QNC2 容器、ROW RUN 行包络及错误顺序；[yuva10/FORMAT.md](../yuva10/FORMAT.md) 定义四平面几何、flags7 块语法（GH/Rice/tag14/zero-RUN/UP）；[review-rate10/REVIEW.md](../../../bin/qoi-next-research/review-rate10/REVIEW.md) 定义候选成本口径。

## 1. 容器外壳与 profile（沿用 QNC2，不改）

```
0..3   magic 'QNC2' = 51 4E 43 32
4      layoutflags
5..    width  ULEB128（规范最短，1..3 B，1..65536）
       height ULEB128（同上）
       载荷位流（LSB-first；仅整帧末补零到字节边界）
末4B   CRC32/ISO-HDLC u32LE，覆盖 stream[0 .. len-5]（头全部字节+载荷整字节，含末字节零补位）
```

- 所有多字节固定字段/CRC 小端；位流 LSB-first：字段值 bit0 先写，字节内低位先填。
- 头长 `H = 4+1+len(width)+len(height)`（7..11 B）。没有 version/header_bytes/payload_bits/显式长度；载荷长度由语法完全确定：解码消耗 `p` bit 后 `payload_bytes=ceil(p/8)`，合法总长必须恰为 `H+payload_bytes+4`。
- 尾后无字节；`H+payload_bytes+4<len` → `ERR_TRAILING`；`>` → `ERR_TRUNCATED`（输入真截断时）。末载荷字节高于 `p%8` 的位必须为 0，否则 `ERR_PADDING`；CRC 不等 → `ERR_CRC`。
- 宽高 ULEB128：多字节末字节为 `0x00` 是非最短 → `ERR_GRAMMAR`；需要第 4 字节或值>65536 → `ERR_LIMIT`；`w==0` 或 `h==0` → `ERR_DIMENSIONS`；raw 字节数>0xFFFFFFFF → `ERR_LIMIT`。
- **0x15 没有新外壳**：magic、ULEB、载荷位序、全流 CRC、尾/补零/长度规则与 container10 的 QNC2 完全相同。

### 1.1 layoutflags 取值与互操作

`layoutflags`：bits0..1=LAYOUT（0 packed RGB, 1 planar I420）, bit2=ALPHA, bits3..5=SYNTAX（0 baseline, 1 ROW RUN, 2 gap8 ROW RUN）, bits6..7 必须 0。合法组合表沿用 container10 §2，并新增 0x15：

| layoutflags | LAYOUT | ALPHA | SYNTAX | 载荷 |
|---|---:|---:|---:|---|
| `0x00` | 0 | 0 | 0 | RGB24 / RGB8（本 YUVA 原型不支持，合法但 `ERR_UNSUPPORTED`） |
| `0x04` | 0 | 1 | 0 | RGBA32 / RGBA10（同上 `ERR_UNSUPPORTED`） |
| `0x01` | 1 | 0 | 0 | I420（同上 `ERR_UNSUPPORTED`） |
| `0x05` | 1 | 1 | 0 | YUVA420P YUVA10 基线（**语义不变**） |
| `0x0D` | 1 | 1 | 1 | YUVA420P ROW RUN（**语义不变**） |
| **`0x15`** | **1** | **1** | **2** | **YUVA420P ROW RUN + gap8（本文）** |

- 其它任何取值（如 0x11、0x16、0x1D、0x25、0x35、0x40..）→ `ERR_FLAGS`。
- **新解码器**（`qn_yuva11.hpp`）实现 `flagsSupported={0x05,0x0D,0x15}`：对合法的 0x00/0x01/0x04 返回 `ERR_UNSUPPORTED`，不猜解。
- **旧 container10 解码器**不认识 0x15，parseHeader 直接 `ERR_FLAGS`；不把 0x15 当 0x0D/0x05。
- 旧 0x0D/0x05 流用新解码器逐位同义；新编码器 syntax=1/0 的 0x0D/0x05 输出与旧实际流逐字节一致（119 项回归见 REPORT）。
- 新 profile 追加仅改变：`layoutflags=0x15` 时 CODED_ROW 内块扩展 `tag15|ext1|inner15` 的解释（见 §3）；ROW RUN 行包络、旧块码字和旧 profiles 的解析分支完全不变。

### 1.2 原始几何与四平面（与 YUVA10/0x0D 相同）

`cw=ceil(W/2), ch=ceil(H/2)`；raw 连续布局（无行填充、无颜色转换、不检查 alpha 与 YUV 一致性）：

```
Y: W×H | U: cw×ch | V: cw×ch | A: W×H（全分辨率，位于 V 之后，straight alpha）
raw_bytes = W*H + 2*cw*ch + W*H
```

四平面按 **Y,U,V,A** 依次编码/解码；每平面使用相同块语法（只有 `pw,ph` 不同：Y/A 为 W×H，U/V 为 cw×ch）。每平面独立重置上一行、LEFT 首样本为 0；A 不参与也不接收 Y/U/V 的预测，且 A 是全分辨率而不是 4:2:0。不按平面/行对齐字节，仅整帧末尾补齐一次。

## 2. 行级 ROW RUN 外壳（与 0x0D 逐位相同）

对每个平面 `pw×ph`，`y=0..ph-1`，行首按位读一个前缀码（不按字节对齐）：

| 前缀 | 名称 | 后续字段 | 语义 |
|---|---|---|---|
| `0` | CODED_ROW | 该行 CODED_ROW 块载荷（§3） | 该行 y+=1；y>0 时这个 `0` 即“非复制行”信号 |
| `10` | REPEAT_RUN | Elias gamma(n) | 仅 y>0；把上一行 `pw` 字节原样复制成接下来 n 行；`1<=n<=ph-y`，否则 `ERR_RUN`；y==0 → `ERR_PREFIX` |
| `11` | CONST_RUN | 8bit v（LSB-first）+ Elias gamma(n) | 接下来 n 行每行均为 pw 个字节 v；`1<=n<=ph-y`，否则 `ERR_RUN`；任意 y（含 y=0）；v∈0..255 |

- CODED_ROW 的 `above` = 同一平面上一已解行（y>0 时）；若前一 token 是 run，above 就是该 run 的行内容。y=0 时无 above/UP。
- **gamma(n)**（n 为正整数，**不是 n-1**）：`k=floor(log2 n)`；写 k 个 `0` bit，随后写 n 的 k+1 位无符号二进制，**最高位先**（先 `1`，再 k 个低位从高到低）。总长 `2k+1` bit。解码：读到第一个 `1` 前的零个数 k（k>16 → `ERR_RUN`），再读 k bit 得 r（先读为高位），`n=(1<<k)|r`；n 恒 ≥1，故 gamma 无 0 编码（“gamma0”非法只能表现为 overlong/超界，按 `ERR_RUN`）。
- gamma 只按位逻辑顺序“MSB-first”；位流字节内仍 LSB-first，不冲突。
- 编码器（规范化但解码端不依赖）：单遍逐平面读入一行，常量行→CONST_RUN（同值连续合并），非 y0 且等于上一行→REPEAT_RUN（连续合并），否则 flush 待定 run 后写 CODED_ROW `0`；常量优先于 REPEAT。只保存行缓冲与待定 run 的 kind/value/count，不预扫描整图、不回读输入、不回填输出。

## 3. 0x15 的 CODED_ROW 块语法

对当前行 `y`，`x=0,16,32,...`；完整块长度 n=16，行末剩余 `n=pw-x=1..15` 为短尾（SHORT_TAIL）。每平面全部样本都必须由完整块和短尾覆盖；RUN 不能覆盖短尾。块内残差定义：

- 有符号差 `d=(int8_t)(sample-pred)`（环绕）；ZigZag `u = d>=0 ? 2d : -2d-1`（u∈0..255）；反变换 `d=(u>>1)^-(u&1)`；重建 `(pred+d)&255`。
- **LEFT**：块首 `prev = (x==0 ? 0 : row[x-1])`（row 为本平面当前行已重建前缀），块内逐样本 `prev=sample`；`u_L[i]=ZigZag((int8)(sample[i]-prev))`。
- **UP**：仅 y>0 合法；`u_U[i]=ZigZag((int8)(sample[i]-above[x+i]))`；above 为同平面上一行同位置。

### 3.1 块标签与扩展识别顺序

每个块（完整或短尾）先读 4 bit `tag`：

| tag | 含义 |
|---:|---|
| 0..14 | 旧 LEFT GH 块（payload 为 LEFT 残差，长度 n=16 或短尾 1..15），语义同 YUVA10 见 §3.4 |
| 15 | 读 1 bit `ext`：见下 |

`tag==15`：

- `ext==0`：**旧 RUN token**，仅完整块：再读 8 bit `count-1`，`count∈1..256`，要求 `count <= 本行从当前 x 起的剩余完整块数`，否则 `ERR_RUN`；输出当前 `prev`（x==0 则 0）常量 16×count。短尾位置出现 `ext==0` → `ERR_RUN`。RUN 不跨行、不覆盖短尾。
- `ext==1`：读 4 bit `inner`。**顺序：在 SYNTAX=2 中先读 inner 识别是否 gap8，再判断首行/旧 UP**。

对 **0x15（SYNTAX=2）**：

| inner | 后续 | 语义 |
|---:|---|---|
| 0..14 | 无额外前缀位 | 旧 **UP** GH 块：若 y==0 → `ERR_PREFIX`；否则按 above 预测，长度为 16（完整块）或短尾 n，GH 体用 inner 作为 body 标签（0..14），`inner=15` 在此分支不可能（见下） |
| 15 | 读 1 bit `pred`：0=LEFT，1=UP | **gap8 稀疏残差块**；y==0 时此 bit 仍必须存在且只能为 0；若 y==0 且 pred==1 → `ERR_PREFIX`；y>0 两者均可；随后是 gap8 body（§3.2），长度 n=16 或短尾 n |

对**旧 profiles**（0x05/0x0D）解析分支保持 container10 原顺序：tag15+ext1 后先判 `y==0 → ERR_PREFIX`；否则读 4bit inner；inner==15 → `ERR_GRAMMAR`（旧“嵌套 tag15 非法”）；inner 0..14 → 旧 UP GH 体。旧流/旧解码器不会进入 gap8 分支。

注意：旧 profiles 的嵌套 tag15 非法错误与 0x15 的 gap8 扩展是**不同 profile 的不同语法**；对 0x15，`tag15|ext1|inner15` 是合法 gap8 前缀，不是“嵌套错误”。0x15 的其他非法结构见 §4。

### 3.2 gap8 块头与 body（本文新增）

**块头共 10 bit**（在 CODED_ROW 行 token 之后）：

```
1111    ext=1    1111    pred
tag15  1bit     inner15 1bit (0=LEFT, 1=UP)
4 bit   1 bit    4 bit   1 bit
```

即 9 bit 保留扩展前缀（外层 tag15 + 1 + 内层 tag15）再 1 bit 预测选择。`pred` 在首行也写；首行仅允许 `pred=0`，`pred=1 → ERR_PREFIX`。

**body**（n 个样本，n=16 完整块；n=1..15 短尾；单位 bit，不含上面的 10 bit）：按 pred 得到块内残差序列 `u[0..n-1]`（0..255）。从左向右扫描（`i=0..n-1`）：

- 记 g 为从上一个非零后开始、或块首开始连续 `u==0` 的个数。
- 遇到非零 `u[i]`：写 `gamma(g+1)`，再写 `u[i]` 的 **8 bit 普通值**（LSB-first；`bw.put(u,8)`），清零 g，继续。
- 若块在最后一段零残差处结束（即末尾 `u[n-1]==0`）：写完该段 `gamma(g+1)` 后**结束**，不写非零值。
- 若块在非零残差处结束（`u[n-1]!=0`）：写完它的 8 bit 即结束，**没有额外结束符/计数**。
- `g==0` 合法：先写 `gamma(1)`（单独 1 bit `1`），再写该非零 8 bit。
- g 是该段**实际零残差个数**（不是 g+1）；gamma 的参数是 `g+1`（正整数）。

**解码**：循环直到恰好填满 n 个样本：`gn=readGamma()`；必须 gn>=1（解码器恒真，防御检查否则 `ERR_RUN`）；`g=gn-1`；若 `g > 剩余块长 n-pos` → `ERR_RUN`（零段跨块）；重建 g 个零残差样本（LEFT: sample=prev；UP: sample=above[x+pos]）并 pos+=g；若 pos==n → 块正常结束；否则读 8 bit `u`，**u==0 → `ERR_GRAMMAR`**（写出的非零残差必须非零）；d=unzigzag(u)；重建一个非零样本（LEFT: prev=(prev+d)&255, sample=prev；UP: sample=(above[x+pos]+d)&255）；pos++；重复。不允许跨块，不允许越出 n；EOF 时返回截断。

**成本**（供编码选择与 rate.ps1 的 `Extra.z[0]` 对照）：`C_gap(P) = 10 + Σ gammaBits(g+1) + 8*nz`，其中 nz=非零残差个数，gammaBits(m)=2*floor(log2 m)+1；即 10 bit 头 + `rl+8*nz`。

**整块全零**：完整 16 样本块若 LEFT 残差全零，编码器仍按原 RUN 规则处理（计入 pending zero RUN，不比较 UP，也不比较/不选择 gap8）；短尾 LEFT 全零仍按旧 GH 短尾（通常 4 bit tag0，不并入 RUN）；gap8 候选对短尾仍参与成本比较，**并且可能更短**（第十二轮spec12勘误：原文“对短尾不可能更短”不成立）。例如 W=15,H=1、Y=[0×14,128]、U/V/A=0 时，GH tag14 为30 bit，而短尾 gap8 为 `10+gamma(15)(7)+8=25 bit`，实际编码选择 gap8，实测19字节流`514e4332150f01fec3ff0f70800304407fdd7c`且独立解码复原。解码端只拒结构非法，不禁止合法的非最短 gap8（例如 g=n 的全零 LEFT gap8 可解），但编码器绝不发出这种全零完整块 gap8。

### 3.3 未改动的旧 GH/Rice/tag14/UP 子语法（解码按 tag 驱动）

完整 GH 块/短尾 GH（tag0..14）沿用 YUVA10 §2.3：设 body 残差 u[i]（LEFT 或旧 UP），m=OR u[i]。

- tag 0..7 = 定宽：tag→w 为 `{0,2,3,4,5,6,7,8}`（没有 1 bit 宽度）；写/读 n 个 w-bit 值（LSB-first；w=0 无 payload bits）。
- tag 8..13 = Rice k=0..5（tag-8）：每样本写 q=u>>k 个 0、一个 1、再 k bit 低余数 `u&((1<<k)-1)`（k=0 无余数）；解码 q>255 → `ERR_BITS`，`(q<<k)|low>255` → `ERR_BITS`。
- tag 14 = 截断 Rice：u<4 写 u 个 0 再写 1（u+1 bit）；u>=4 写 4 个 0 再写 8 bit u（共12 bit）；解码前 4 bit 内见 1 → u=前导 0 个数；4 个 0 后读 8 bit u，若 u<4 → `ERR_GRAMMAR`（非规范 tag14）。
- tag 15 不能作为 GH body 标签（旧 UP 内 inner=15 在旧 profile → `ERR_GRAMMAR`；在 0x15 的 inner15 是 gap8，不是 GH 体）。
- 旧 UP 前缀：块 token `tag15` + `ext1` + 4bit inner（0..14），再 inner GH 体；总成本 `5 + (4+payload)`，UP 仅在 `H_U+5 < H_L` 严格更短时选，平手选 LEFT。旧 profiles 的 y==0 UP → `ERR_PREFIX`。
- 原 zero-RUN（完整块）：连续 pending 的完整全零 LEFT 块 flush：每满 256 块写 13 bit `1111 0` + `count-1=255`；余数 r：`4<=r<256` 写 13 bit `1111 0` + 8bit `r-1`；`1<=r<=3` 写 r 个独立 4 bit `0000`；`r=0` 不写。RUN 在非零完整块前、短尾前、行末 flush；不跨行、不覆盖短尾。
- 解码器对旧 GH 不强制最小码长（合法非最短编码同样按 tag 解）；编码器按 YUVA10 规则在原 GH 定宽/Rice/tag14/旧 UP 候选中取最小（定宽优先→较小 k→tag14，仅严格更小替换；UP 严格更短才选）。
- 完整块非全零 LEFT：`H_L=old GH 总成本`，y>0 时 `H_U`；旧候选最小 `C_legacy=min(H_L, 5+H_U)`（y=0 仅 H_L）。

### 3.4 编码器选择策略（仅决定编码端输出，解码端按语法接受）

保留原 ROW RUN、zero-RUN 与所有 GH/Rice/tag14/旧 UP 候选，然后对每个**非全零完整 LEFT 块**以及**所有短尾**额外比较 gap8 候选：

```
C_legacy = min(H_L, y>0 ? 5 + H_U : +inf)          # 含 4bit GH tag；旧 UP 含 5bit 前缀
C_gap_L  = 10 + gap8BodyBits(u_L, n)
C_gap_U  = 10 + gap8BodyBits(u_U, n)                 # 仅 y>0 可用；y=0 不可用
C_gap    = min(C_gap_L, C_gap_U)                     # y=0 时仅 C_gap_L
若 C_gap < C_legacy（严格）：选 gap8；其内 C_gap_L <= C_gap_U 选 LEFT，否则 UP；
否则：选原最佳旧模式（旧 UP 严格更短才选 UP；平手/其它按旧规则选 LEFT）。
```

- gap8 只有在**严格更短**时才选；相等保留旧模式。
- 完整块 LEFT 全零不参与 gap8 比较（继续原 RUN 优先级）；UP 也不比较（原规则也不比较零 LEFT 块的 UP）。
- 首行只有 LEFT 候选（包括 gap8 只允许 LEFT），但 gap8 10bit 头中的 pred 位仍写 0。
- 短尾 n=1..15 同样比较：旧 GH 候选、旧 UP（y>0）与 gap8 LEFT/UP 均按同一 `n` 成本；短尾 LEFT 全零不触发 RUN，仍可写旧 GH `0000` 等。
- 本策略与 `rate.ps1` 的 `Review10.Plane/Extra` 逐位一致：对每个非全零完整块/短尾，以 `alt=min(H_left,5+H_up)`、`val=10+min(z0_left,z0_up)`，仅 `val<alt` 时替换；zero 完整块不入 Extra。实际 119 项逐项字节数=rate.csv `all_gap8`（见 REPORT）。

## 4. 错误语义与校验顺序

错误码沿用 QNC2 `Status`：`OK, NEED_MORE, ERR_ARG, ERR_IO, ERR_CAPACITY, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_DIMENSIONS, ERR_LIMIT, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_GRAMMAR, ERR_BITS, ERR_PREFIX, ERR_RUN, ERR_UNSUPPORTED, ERR_OVERFLOW`。

### 4.1 一次性/流式总顺序（与 container10 §5 相同）

1. `stream==NULL → ERR_ARG`；`len<4 → ERR_TRUNCATED`；前 4 B 已知旧 magic（QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT）→ `ERR_LEGACY`；否则 !=QNC2 → `ERR_MAGIC`。
2. 不足 5 B → `ERR_TRUNCATED`；layoutflags 不在合法表（§1.1，含 0x15）→ `ERR_FLAGS`；合法但未实现 profile（0x00/0x01/0x04 在本 YUVA 原型）→ `ERR_UNSUPPORTED`。
3. 读 w/h ULEB：字节不足 → `ERR_TRUNCATED`；非最短/末尾零组 → `ERR_GRAMMAR`；超 65536/第4字节/超限 → `ERR_LIMIT`；w==0 或 h==0 → `ERR_DIMENSIONS`；raw 字节数>0xFFFFFFFF → `ERR_LIMIT`；raw 输出缓冲不足/空 → `ERR_CAPACITY`。
4. 从偏移 H 按 §2/§3 逐平面逐行解码（位流 LSB-first）。合法载荷所需位不足（输入真结束）→ `ERR_TRUNCATED`；语法/前缀/运行类错误按 §4.2/§4.3。
5. 四平面完成后得消耗 p bit：`payload_bytes=ceil(p/8)`；`H+payload_bytes+4<len` → `ERR_TRAILING`；`>len` → `ERR_TRUNCATED`。
6. 若 p%8!=0，末载荷字节高 `8-(p%8)` 位必须全 0，否则 `ERR_PADDING`。
7. 校验 `crc32(stream[0..H+payload_bytes-1]) == 尾 u32LE`，否则 `ERR_CRC`。
8. 全部通过才提交输出；之前均为 tentative，非 OK 调用方必须丢弃输出。

流式：HEADER→PAYLOAD→TAIL→COMPLETE，错误粘滞 FAILED；`feed` 仅 `NEED_MORE` 或错误；`finish` 只有 COMPLETE 才 `OK` 且 committed；COMPLETE 后非零额外字节 `ERR_TRAILING`。不足单元回滚该单元草稿（我们的实现按行/块单元重新从位游标解码，不提交半块）；CRC 前不 commit。

### 4.2 gap8 专属错误（本文件名冻结）

| 条件 | 错误码 |
|---|---|
| 0x15，tag15+ext1+inner15，`y==0` 且 `pred==1` | `ERR_PREFIX` |
| 0x15，tag15+ext1+inner<15，`y==0`（旧 UP 首行规则） | `ERR_PREFIX` |
| 0x15，gap8 gamma 解码 k>16（前 17 个 0 仍未见 1；复用 readGamma） | `ERR_RUN` |
| 0x15，gamma 得 gn，g=gn-1 > 当前块剩余样本数（跨块/越界） | `ERR_RUN` |
| 0x15，gamma 解码值 gn==0（不可达；防御分支） | `ERR_RUN` |
| 0x15，gap8 后续 8bit 值 `u==0`（“写入的非零残差”实际为 0） | `ERR_GRAMMAR` |
| 0x15，gap8 body 中位流提前结束（包括 gamma 途中/8bit 途中） | 一次性 `ERR_TRUNCATED`；流式 NEED_MORE，finish 后 `ERR_TRUNCATED` 且不 commit |
| 0x15，gap8 头/body 其它位长合规但后续行/平面/容器不足 | 按 §4.1/流式截断/长度/补零/CRC |
| 0x15/0x0D/0x05，tag15+ext0 RUN token 出现在短尾、count>本行剩余完整块数、或 gamma overlong | `ERR_RUN` |
| 旧 profile 0x0D/0x05，tag15+ext1+inner15（非首行） | `ERR_GRAMMAR`（不变） |
| 旧 profile 首行 tag15+ext1 | `ERR_PREFIX`（不变，先于读 inner） |
| 旧 GH Rice q>255 或 u>255 | `ERR_BITS`（沿用） |
| 旧 tag14 4 个零后读 8bit u<4 | `ERR_GRAMMAR`（沿用） |
| 其它未列出的语法错误/保留标签 | 沿用 container10/YUVA10 对应规则；无静默接受路径 |

**解码只拒结构非法，不强制最小码长**：只要语法有效、块恰好填满、不越界/无非法零值、长度/补零/CRC 正确，即使存在更短旧码字或更短 gap8 表示也接受。典型：完整全零 LEFT 块用 gap8 `gamma(n+1)` 合法可解（但编码器永不发出）；旧 GH 非最短宽度可解。

**固定校验顺序提醒（首行扩展）**：对 0x15 的 tag15+ext1，必须先读 4bit inner；inner==15 时再读 pred；然后才做首行检查（pred=1→ERR_PREFIX）；inner<15 时此时才按旧 UP 检查 y==0→ERR_PREFIX。不能在读到 inner 前以“首行 UP”直接拒绝 0x15 的 gap8；0x0D/0x05 则仍先在 ext1 后判首行（旧顺序）。

### 4.3 互斥/版本边界（实测见 REPORT）

- 旧 container10 解码器对任何 0x15 流：`ERR_FLAGS`（flags 不识）；新解码器对 0x05/0x0D/0x15 均可解，对合法但非 YUVA 的 0x00/0x01/0x04 返回 `ERR_UNSUPPORTED`，对保留值返回 `ERR_FLAGS`。
- 把含 gap8 的 0x15 流仅改 flags=0x0D 并重算 CRC：旧/新 0x0D 分支均拒绝（gap8 出现在首行→`ERR_PREFIX`；非首行→`ERR_GRAMMAR`），因为旧 0x0D 把 inner15 当嵌套非法。
- 不含任何 gap8 的 0x15 流（如两张纯色图：无 CODED_ROW 块，全走 CONST_RUN）与改旗标 0x0D 的旧 ROW RUN 流字节兼容（同载荷）；这是旧 0x0D 语法的子集，非“互拒漏洞”。

## 5. 最小位级示例

`W=16,H=1,layoutflags=0x15`，raw：Y=[100,0,...,0]（16 B），U/V/A 全 0。头 `51 4E 43 32 15 10 01`（7 B）。

- Y：`0`（CODED_ROW）+ `1111|1|1111|0`（gap8 10bit，LEFT）+ 残差 `[200,199,0×14]`：`gamma(1)=1` + `200` 8bit、`gamma(1)=1` + `199` 8bit、末尾 14 个零 `gamma(15)`（7bit）→ 36 bit（Y 的 body 25bit）。
- U/V/A：各一个全零 CONST_RUN：`11`+8bit `0`+`gamma(1)`=11bit，共 33bit。
- 总 payload 69bit→9 B（最后 3 个补零 bit=0），总文件 7+9+4=20 B；尾 CRC32(头+9B载荷) u32LE。

另一个最小的“末尾非零无结束符”例：Y=[0×15,5]，U/V/A=0：Y 残差 `[0×15,10]`；`0`+10bit gap8 头+`gamma(16)`(9bit)+`10`(8bit)=28bit；U/V/A 33bit；共61bit。解码到第16个样本写完8bit即块结束，不读结束符。

## 6. 实现、测试与复跑

- C++17 单头原型 `qn_yuva11.hpp`（仅依赖标准库）：`encodeYuva(RowSource&,width,height,int syntax,out,Stats*)`，syntax 0=0x05、1=0x0D、2=0x15；`decode(stream,len,raw,rawcap,&rawlen)` 支持 0x05/0x0D/0x15；`StreamDecoder` 流式逐字节/块；旧 0x05/0x0D 路径语义不变。`Stats` 记录 `payload_bits/plane_bits/...` 和 gap8 计数（gap8 不计入 legacy left_blocks/up_blocks）。
- 独立纯 Python 审计解码器 `yuva11_py.py`（标准库，只按本文实现）重解全部 119 条实际流并核对原始像素/SHA/payload 位数/gap8 计数；`verify_results.py` 并行运行并生成汇总。
- `yuva11_test.cpp`：203 项断言（见 `results/tests_summary.json`），覆盖位级手算流、成本/严格更短/平手保留、完整块/短尾 LEFT/UP、奇宽、首行 pred、非法 gamma/值0/跨块、旧嵌套、RUN 优先级、补零/CRC/尾随/截断、流式分片、四平面全分辨率 A、325 组随机几何×三 syntax。
- 旧 profile 回归：`legacy_check.py` 用未修改的 `research/qoi-next/container10/qnc2_tool.cpp` 在 ignored `build-yuva11/legacy/` 重编译，重产生 119 条旧实际 0x0D/0x05 流，和 round10 已发布实际字节/位数核对；`yuva11_legacy_compare.cpp` 验证新编码器逐字节等于旧流、新解码器回环旧流；并验证旧解码器对 0x15 全拒、改旗标互拒。
- 构建/复跑：`bash research/qoi-next/yuva11/build.sh`；全量：`bash research/qoi-next/yuva11/run_all.sh`（WSL）。实际流、编译物、旧流只在 ignored `bin/qoi-next-research/build-yuva11/`；tracked 只源码/文档/匿名 CSV/JSON/小日志/SHA。

## 7. 本规范不包含

- `packed` / `hybrid` gap8 变体：仅在 `review-rate10/rate.csv` 中作为估算消融列（`all_packed`、`all_hybrid`），**没有码流、未实现、正式规范不定义**；不可把估算当实际。
- 未做性能/SIMD/CUDA/最终 Alpha 载荷冻结；未把第十轮/旧 45/新 74 设计集称作新留出。

## 8. 变更记录

- 第十一轮 yuva11：在 QNC2/ROW RUN 外壳上新增 0x15 的 gap8 扩展（10bit 头+gamma(g+1)+8bit 非零残差），保留旧 0x05/0x0D 与全部旧块候选；错误分类经 lead 确认。
