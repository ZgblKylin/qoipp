# QNC3 v1 规范：四布局统一 16 样本残差块（第十六轮参考）

**范围与标记。** 本规范定义 QNC3 外封与四个正式 profile：RGB24 `0x00`、RGBA32 `0x24`、I420 `0x01`、YUVA420P `0x15`。内容与 `c99ref16/qoi_next.h`（SHA-256 `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`；`count_lines.py` 口径 724 计行）的实际编解码行为一致；注释与代码不一致处以本文（代码行为）为准。未标 E 的规则均为 `D`：解码器必须遵守，并须接受所有语法合法流（含非最短表示），不得按编码代价、预测选择或最小性拒绝。**§6 全部为 `E`**，只约束参考编码器。所有多字节整数为小端；所有位字段 LSB-first（值 v 的 bit j 先读/先写，样本 i 的字段位于位偏移 i·w）；算术均模 256。无 CRC、无长度字段、无颜色空间语义、无 alpha 预乘；`A=0` 像素的隐藏 RGB 或 YUV 样本必须原样保留。

## 1 容器、raw 布局与错误（D）

| 偏移 | 0..3 | 4 | 5 | 6..9 | 10..13 |
|---|---|---|---|---|---|
| 字段 | `QNC3` | fmt flag | hflags=0 | W u32le | H u32le |

| fmt flag | profile | raw 布局（行主序连续，无行/平面填充） | raw 字节数 |
|---|---|---|---|
| `0x00` | RGB24 | 每像素 R,G,B | 3WH |
| `0x24` | RGBA32 | 每像素 R,G,B,A（straight alpha） | 4WH |
| `0x01` | I420 | 平面 Y=`W×H`，U、V=`cw×ch` | WH+2cwch |
| `0x15` | YUVA420P | 平面 Y=`W×H`，U、V=`cw×ch`，A=`W×H`（全分辨率，最后平面） | 2WH+2cwch |

`cw=ceil(W/2)=(W+1)/2`，`ch=ceil(H/2)=(H+1)/2`。头固定 14 B；载荷自偏移 14 起至流末，长度只能由语法推出。**必须恰好消费全部载荷字节**：剩字节→`ERR_TRAILING`；载荷中任何截断/非法语法→`ERR_GRAMMAR`（不是 TRUNCATED）。头检查按固定先报先得顺序：`size<4`→`ERR_TRUNCATED`；`size≥4` 时**先验 magic**，`magic≠QNC3`→`ERR_MAGIC`（4≤size≤13 时亦然，不再看长度）；magic 正确后才 `size<14`→`ERR_TRUNCATED`；随后 byte5≠0 或 fmt 不在四值→`ERR_FLAGS`；`W==0‖H==0`→`ERR_DIMENSIONS`；`W>65535‖H>65535`→`ERR_LIMIT`；raw+32 超 `SIZE_MAX`→`ERR_LIMIT`；分配失败→`ERR_CAPACITY`。`qoi_next_decode` 在头错误后校验 `out_format` 为 `KEEP=0xFFFFFFFF` 或等于流 format，否则 `ERR_ARG`；参数非空并清零后任何失败均使 `d` 保持全零且 `*out_pixels=NULL`；成功时填 W、H、format、`colorspace=0`、`flags=0` 并返回 raw 缓冲。枚举中 LEGACY/UNSUPPORTED/PADDING/CRC/BITS/PREFIX/RUN 参考解码器从不返回。

## 2 共享残差块（D）

每个块 n（1..16）个样本，调用方给定预测器 LEFT 或 UP。残差 `d[i]=(s[i]-pred[i]) mod 256`；重建 `s[i]=(pred[i]+d[i]) mod 256`。LEFT：`pred[0]=blk_prev`，其后 `pred[i]=s[i-1]`（即逐样本前缀和）；UP：`pred[i]=up[i]` 逐样本点对点（`up` 必须存在）。块 tag 读自组头；解码器不要求 tag/宽度最短。

| tag | 语义 | 载荷（D） |
|---:|---|---|
| 0 | ZERO | 无字节；全部 d=0 |
| 1..8 | FIXED，w=tag | 每样本 w bit 有符号二进制补码码 c，`d=(c-2^(w-1)) mod 256`；LSB-first 紧排；共 `ceil(n*w/8)` B；末字节高位未用比特忽略。n=16 时恰 2w B（前 8 样本 w B + 后 8 样本 w B，等价于顺序位打包） |
| 9 | SPARSE1 | 1 B：低 nibble=pos，高 nibble=4-bit 有符号补码 d（bit3 为符号，值域 -8..7，按 mod 256 还原）。要求 `pos<n`；其余 d=0 |
| 10 | SPARSE-SMALL | 位图 `B=ceil(n/8)` B（LSB-first：样本 i 在字节 i>>3 的 bit i&7；**bit=1 表示非零**）+ 对置位样本按索引升序的 c 个 4-bit 有符号补码残差，每字节两个（低 nibble 在前，高 nibble 在后）；c 为奇数时末字节高 nibble 忽略。位图必须非零且 bits n..8B-1 全 0 |
| 11 | SPARSE8 | 与 tag10 相同的 B 字节位图及同样的非零/越界检查；随后按索引升序每置位样本 1 个原始 8-bit 残差字节（无符号字节即 mod 256 差值） |
| 12 | SPARSE2 | 3 B：byte0 低 nibble=p0、高 nibble=p1，byte1=d[p0]，byte2=d[p1]。必须 `p1>p0` 且 `p1<n`；其余 d=0 |
| 13/14/15（YUV） | ESCAPE2/4/3 | k=2/4/3；`bias=2^(k-1)`，`esc=2^k-1`。先 `ceil(n*k/8)` B 的 k-bit 码（样本 i 在位偏移 i·k，LSB-first），再按索引升序每异常位置 1 个原始 8-bit 残差字节。码 c≠esc：`d=(c-bias) mod 256`；c=esc：d=下一个异常字节。末字节高位未用比特忽略；n=16 时打包段恰 2k B（两半各 k B） |
| 13（RGB/RGBA） | CONST | 1 B v；全部 n 个残差 d=v |
| 14/15（RGB/RGBA） | 非法 | 任何 n→`ERR_GRAMMAR` |

RGB/RGBA 中 tag 0..12 与 YUV 含义相同，tag13 是 CONST 而非 ESCAPE2。位图（tag10/11）高位越界比特必须为 0（严格）；固定宽/ESCAPE/SPARSE-SMALL 末字节未用高位与奇数个残差的末高 nibble 必须接受任意值（宽松）。n=0 的槽只在 YUV 出现：不读任何块载荷，其组头字段整 5-bit 忽略（不检查 pred/tag）。

## 3 YUV 宏组：I420 与 YUVA420P（D）

```
cw=(W+1)/2, ch=(H+1)/2, ngx=(W+31)/32, ngy=(H+1)/2
for gy=0..ngy-1, for gx=0..ngx-1:
  y0=2*gy, rows=(y0+1<H)?2:1, x0=32*gx, pw=min(32,W-x0)
  n0=min(pw,16), n1=max(pw-16,0), xc=16*gx, nc=min(16,cw-xc)
```

每组覆盖：Y 行 y0 的 (x0,n0) 与（若 n1>0）(x0+16,n1)；rows==2 时 Y 行 y0+1 同样两块；U、V 各一块在色度行 gy、列 xc 起 nc 样本；YUVA 的 A 在行 y0（及 y0+1）与 Y 同宽。块顺序 `Y0,Y1,Y2,Y3,U,V`（Y1 需 n1>0，Y2/Y3 需 rows==2，Y3 还需 n1>0；n=0 槽无载荷且字段忽略）。U/V 的 nc 恒 ≥1。

**块首 LEFT/UP 基值。** Y 行 y0 的 Y0：LEFT=`(gx>0‖y0>0)?Y[y0·W+x0-1]:0`，UP=上一行 y0-1 的 x0 起；Y1：LEFT=Y0 块最后一样本（`Y[y0·W+x0+15]`，因 n1>0 必有 n0=16），UP=上一行偏移 16。Y 行 y0+1 的 Y2：LEFT=`gx>0?Y[(y0+1)·W+x0-1]:0`（gx=0 时恒 0，不继承上行末像素），UP=本组已解码行 y0 的 x0 起；Y3：LEFT=Y2 块最后一样本（`Y[(y0+1)·W+x0+15]`），UP=当前行 y0 偏移 16。Y 的 UP 仅 `gy>0`（have_up）。U/V：LEFT=`(gx>0‖gy>0)?U[gy·cw+xc-1]:0`，UP=`gy>0` 时上一色度行 `U[(gy-1)·cw+xc]`。A：LEFT 行 y0 为 `(gx>0‖y0>0)?A[y0·W+x0-1]:0`，行 y0+1 为 `gx>0?A[(y0+1)·W+x0-1]:0`；半块（slot1/3）LEFT=行内前一样本（前一块最后样本）；UP 几何同 Y（行 y0 块的 UP 是上一组行 y0-1，行 y0+1 块的 UP 是当前已解码行 y0）。A 子头使用的行首 LEFT 值：`pa0=(gx>0‖y0>0)?A[y0·W+x0-1]:0`；`pa1=(rows==2&&gx>0)?A[(y0+1)·W+x0-1]:0`（gx=0 时 pa1=0）。

**组 token（首字节 bits1:0=kind）。**

- `00`：正常 YUV 块（4 B 头，见下）。I420 到此结束；YUVA 忽略 A 载荷，A 行 y0 全填 `pa0`（pw 字节），rows==2 时行 y0+1 全填 `pa1`。
- `11`：正常 YUV 块 + A 子头；仅 YUVA；I420→`ERR_GRAMMAR`。
- `01` 零游程：`dir=(tok>>2)&1`（0=LEFT，1=UP），`count5=tok>>3`；count5=0→GRAMMAR；count5=31 时读 1 扩展字节，`cnt=31+ext`（31..286），否则 cnt=count5。填充从当前组起 cnt 个连续宏组（含当前）。dir=UP 要求每个填充组 `gy>0`（当前 gy=0 即失败）；计数越过图像末（剩 run>0）→GRAMMAR。填充语义：LEFT 时每个宏组内 Y 行 y0 重复其行首 LEFT 值 pw 次，行 y0+1（rows==2）重复其行首 LEFT 值 pw 次，U/V 各重复其行首 LEFT 值 nc 次，YUVA 的 A 两行重复各自行首 LEFT 值（所有行首值按上段从已填数据现算，故沿光栅传播）；UP 时 Y 行 y0←上一行 y0-1 同 x0 的 pw 字节，rows==2 时行 y0+1←新行 y0（即两行都等于上一组行 y0-1），U/V←上一色度行，YUVA A 行 y0←上一行 y0-1、行 y0+1←新行 y0。
- `10` 短组：`yconst=(tok>>2)&1`，`achg=(tok>>3)&1`，`yup=(tok>>4)&1`；`tok&0xE0` 必须为 0；achg 仅 YUVA；yup 要求 `gy>0` 且 `yconst==0`；违反→GRAMMAR。载荷与语义：若 yconst，读 6 字节 q0..q5：Y 行 y0 前半=q0、前半第二块（n1>0）=q1、行 y0+1 前半（rows==2）=q2、第二块（rows==2&&n1>0）=q3，U=q4（nc 次），V=q5；缺失段的字节仍存在但忽略。否则若 yup：Y 行 y0←上一行 y0-1（pw），rows==2 时行 y0+1←新行 y0，U/V←上一色度行（nc）。否则（LEFT-zero）：Y 行 y0 全填其行首 LEFT 值（pw），行 y0+1 全填其行首 LEFT 值（pw，rows==2），U/V 各全填其行首 LEFT 值（nc）。YUVA 的 A：achg=1 时随后是 A 子头；achg=0 时 A 行 y0 全填 pa0（pw），rows==2 时行 y0+1 全填 pa1（注意即使 yup=1，A 也按 LEFT 填，不随 YUV 复制上行）。

**正常组头（kind 00/11）。** 首字节后还需 3 字节；`hdr=tok+b1·256+b2·65536+b3·16777216`。bits1:0=kind；六个 5-bit 字段从 bit2 起依次位于偏移 2,7,12,17,22,27：f0=Y0、f1=Y1、f2=Y2、f3=Y3、f4=U、f5=V。每字段 `pred=f&1`，`tag=f>>1`（0..15）。按块顺序解码：n=0 槽忽略；n>0 时 tag 按 §2（YUV 用 13/14/15 ESCAPE 语义）；pred=0 用上段 LEFT 基值，pred=1 用 UP 基值，但 `gy==0`（无上行）时任何 n>0 的 pred=1→GRAMMAR。六个块之后：kind 11/YUVA 走 A 子头；kind 00/YUVA 填 A 为 pa0/pa1；I420 的 kind 00 结束。

**A 子头（YUVA）。** 读 a0，`am=a0&3`：

- `am=0`：要求 a0==0 且 gy>0；A 行 y0←上一行 y0-1 的 pw 字节，rows==2 时行 y0+1←新行 y0。无更多字节。
- `am=1`：要求 a0==1，再读 v；A 行 y0（及 rows==2 的行 y0+1）全填 v（各 pw 字节）。
- `am=2`（A 块按 YUV tag 语义：13/14/15 为 ESCAPE 而非 CONST）：再读 2 字节；`ah=a0+b1·256+b2·65536`（共 3 B）；四槽字段在 bit2,7,12,17（共 bits2..21），`pred=f&1`，`tag=f>>1`。槽 0=A 行 y0 前半 n0（LEFT=pa0，UP=上一组行 y0-1 偏移 0）；槽 1=A 行 y0 后半 n1（LEFT=槽0最后样本 A[y0·W+x0+15]，UP=上一行偏移 16）；槽 2=A 行 y0+1 前半 n0（需 rows==2；LEFT=pa1，UP=当前行 y0 偏移 0，需 gy>0）；槽 3=A 行 y0+1 后半 n1（rows==2&&n1>0；LEFT=槽2最后样本 A[(y0+1)·W+x0+15]，UP=当前行 y0 偏移 16，需 gy>0）。槽 n=0 时无载荷且字段忽略；n>0 时按 §2 解码，pred=1 无 UP 指针→GRAMMAR。ah 的 bits22..23 忽略。
- `am=3`：令 `m6=a0>>2`（高 6 位），必须 `m6!=0` 且 `k=popcount(a0&0x3C)<=2`，否则 GRAMMAR；槽位掩码只有 bits2..5（`mask=a0&0x3C`），bits6..7 是第一个 5-bit 字段的低两位。**边界偏差**：若 bits2..5 全 0 而 bits6..7 非零，k=0 仍被接受——不读任何字段、四槽全按 LEFT 填充，但仍须读入 b1（`ah=a0+b1·256`）并丢弃；参考编码器从不产生 k=0。再读 b1 后 `ah=a0+b1·256`；j 从 0 起，槽 0..3：mask 置位（bits2..5）则 `f=(ah>>(6+5j))&31`、j++，按该字段 pred/tag 与该槽几何解码（n>0；pred=1 需 UP）；未置位且 n>0 则该槽全部样本填该槽 LEFT 起始值 pv（等价 tag0+LEFT）：槽 0 pv=pa0；槽 1 pv=n1?槽0最后样本（A[y0·W+x0+15]，n1>0 时槽0 已解码/填充）:0；槽 2 pv=(rows==2&&gx>0)?pa1:0；槽 3 pv=(rows==2&&n1)?槽2最后样本 A[(y0+1)·W+x0+15]:0。所有槽 n=0 不读载荷；即使 mask 对 n=0 槽置位也消耗其 5-bit 字段并 j++（字段忽略）。k=1 时 ah 未用高位忽略。

## 4 RGB/RGBA 宏组：RGB24 与 RGBA32（D）

**几何与状态。** nch=3（RGB）或 4（RGBA）。宏组为 16×1，按 y=0..h-1 外层、x=0,16,32.. 内层遍历；每组 n=min(16,w-x) 个像素，起点 (x,y)。`prev[4]` 初值 `{0,0,0,255}`（RGB 恒有 prev[3]=255）；`cache[64][4]` 初值全零字节；槽 `h=(3R+5G+7B+11A)&63`，写 cache[h]=该 4 字节像素（RGB 记入时 A=255；RGBA 用真实 A；初始槽的 A=0 是合法值）。cache 跨组、跨区域持续存在。颜色域：`R'=(R-G) mod 256`、`G'=G`、`B'=(B-G) mod 256`，A 原值。组内 LEFT 预测基值为 `pt=(prevR-prevG, prevG, prevB-prevG)`（各 mod 256），三通道块首残差 d=s'-base，块内前缀和；UP 预测逐样本用正上方像素的同域值。重建 `R=(R'+G') mod 256`、`G=G'`、`B=(B'+G') mod 256`，A 直接。alpha 块 LEFT 基值=prevA（前缀和），UP=正上方样本的 A。组末 `prev`=该组最后输出像素（全部 nch 字节；RGB 的 A=255）。

**组 token（首字节 b0，kind=b0&3）。**

- `00` 正常组：再读 1 字节，`h16=b0+b1·256`；bit15 必须为 0 否则 GRAMMAR；`pred=(h16>>2)&1`，`t0=(h16>>3)&15`，`t1=(h16>>7)&15`，`t2=(h16>>11)&15`。按 t0,t1,t2 顺序解码三个颜色块（R',G',B' 各一块，n 样本，RGB tag 语义：0..13 有效，14/15→GRAMMAR）。只有 RGB 时无 alpha 载荷；RGBA 时 alpha 隐式取 `prevA`（该组全部 n 像素 A=组前 prevA，无 alpha 块/字节）。pred=1 要求 y>0。组末 prev=最后像素（RGB A=255），并 `cache note(prev)` 一次。
- `01` LEFT 零游程 / `10` UP 零游程：`count6=b0>>2`；count6=0→GRAMMAR；count6=63 时读 1 扩展字节，`cnt=63+ext`（63..318），否则 cnt=count6。cnt 为含当前组在内的连续宏组数，必须不超过从当前位置到图像末的剩余组数（当前行剩余组 + 余下行全部组），否则 GRAMMAR；kind=10 要求 y>0，否则 GRAMMAR。LEFT：每个被填组的 n 个像素全等于游程前 prev（prev 不变）；UP：每组从上一行 y-1 同 x 复制 n 个像素，每复制一组后 prev=该组最后像素（4 字节，RGBA 含 A；RGB A=255）。整个游程结束后 `cache note(prev)` **仅一次**（中间组末像素不单独记入 cache）。
- `11` 子类 `sub=b0>>2`：
  - `sub=0` 仅 RGBA（RGB→GRAMMAR）：`0x03` 后读 3 字节，`h24=b1+b2·256+b3·65536`；bits18..23 必须为 0 否则 GRAMMAR。`pred=h24&1`，`t0=(h24>>1)&15`，`t1=(h24>>5)&15`，`t2=(h24>>9)&15`，`apred=(h24>>13)&1`，`atag=(h24>>14)&15`。若 pred 或 apred 为 1 要求 y>0。依次解码颜色块 t0,t1,t2（pred 选 LEFT 基 pt 或 UP 基上方变换值）与 alpha 块 atag（apred 选 LEFT 基 prevA 或 UP 基上方 A；atag 0..13，14/15→GRAMMAR）。组末 prev=最后像素；先 `cache note(prev)`，再对组内 n 个像素按顺序逐个 `cache note(pixel)`（净效果：该组每个像素都更新 cache，最后一次为最后像素）。
  - `sub=4` B2R 区域：`0x13` 后读 1 字节 cntg；cntg=0→GRAMMAR；区域覆盖从当前组起的 cntg 个连续宏组（必须都在图像内，否则 GRAMMAR），`target`=这些组像素总数（按上面每组 n 求和）。`cur` 初始化为 `prev`（RGB 的 A=255）；按下列 op 字节流输出恰好 target 个像素（按行优先、越行回绕），done==target 结束。每 op 输出 1 像素（RUN 为 cnt 个）：

| op 字节 | 名称 | 读取与作用（全部 mod 256；A 未提及则保持 curA 不变；RGB curA 恒 255） |
|---|---|---|
| `00..3F` | INDEX | `cur=cache[code]`（4 字节）；RGB 随后 curA=255 |
| `40..7F` | DIFF | `dr=((code>>4)&3)-2`，`dg=((code>>2)&3)-2`，`db=(code&3)-2`；curR/G/B 各加对应差值 |
| `80..BF` | LUMA | 再读 b2；`dg=(code&63)-32`，`dr=dg-8+(b2>>4)`，`db=dg-8+(b2&15)`；curR/G/B 各加对应差值 |
| `C0..FB` | RUN | `cnt=(code&63)+1`（1..60）；输出 cur 重复 cnt 次；要求 done+cnt≤target |
| `FC`,`FD` | 非法 | GRAMMAR |
| `FE` | RGB | 再读 R,G,B 三字节，写 curR/G/B；curA 不变（RGB 恒 255） |
| `FF` | RGBA | 仅 RGBA（RGB→GRAMMAR）；再读 R,G,B,A 四字节写 cur 全部 |

  每个 op 先确定 cnt（INDEX/DIFF/LUMA/FE/FF 为 1，RUN 为 `(code&63)+1`）；若 `done+cnt>target`→GRAMMAR；否则 `cache note(cur)` 一次（含 RUN，只记一次、不按输出次数记）、输出 cnt 个像素、`done+=cnt`。读到流末仍不足 target 或 op 载荷截断→GRAMMAR。区域结束时 `prev=cur`（RGB A=255），x,y 前移 target 个像素（等价 cntg 个宏组），cache 保持 ops 的更新。区域内部不按组界做任何 cache/prev 额外操作。
  - 其它 sub 值（1,2,3,5..63）→GRAMMAR。

**cache 更新汇总（D）。** 初始 64×4 全零。RGB/RGBA 正常组或 alpha 隐式组：仅组末最后像素记一次。RGBA sub=0：组内逐像素（以及最后像素）各记一次。宏组零游程：整个 token 结束时用最终 prev 记一次（UP 游程中间组末像素不记）。B2R 区域：每个 op 记一次（RUN 一次）。YUVA/I420 不使用 cache。

## 5 校验汇总与宽松点（D）

严格失败→`ERR_GRAMMAR`（除已列容器码与 TRAILING）：容器/头按 §1；共享块越界与截断、RGB 的 tag14/15、YUV 的截断异常载荷；YUV kind2 保留位 bits5..7 非零、achg 非 YUVA、yup 与 yconst 同置或 gy=0、yconst 不足 6 B、kind11 非 YUVA、正常组头不足 3 额外字节、n>0 且 pred=1 无上行、零游程 count=0/UP 在 gy=0/计数越过图像末、A 子头 am=0 非零或 gy=0、am=1 非 1 或缺 v、am=2 不足 2 B、am=3 `(a0>>2)==0` 或 `popcount(a0&0x3C)>2` 或缺 b1、槽块非法；RGB/RGBA kind0 bit15 非零、sub0 的 bits18..23 非零或非 RGBA、sub4 cntg=0/区域越界/FC/FD/FF 非 RGBA/done 超过 target/截断、零游程 count=0/UP 在 y=0/计数越过剩余组；全部组解完 `p!=end`→ERR_TRAILING。语义性的零游程/短组/UP 复制不校验数据是否真等于左/上；编码代价/预测/最小性全不校验。**必须容忍**：固定宽、ESCAPE、SPARSE-SMALL 末字节未用高位任意；tag10 奇数残差末高 nibble 任意；YUV n=0 槽字段任意；am=2 的 bits22..23 任意、am=3 未用高位任意、am=3 对 n=0 槽置位仍合法（其字段丢弃）、am=3 bits2..5 全 0 且 bits6..7 非零（k=0）仍合法（四槽全 LEFT，仍读第 2 字节）；yconst 缺失段字节任意；游程 count=1 合法；任何合法 tag 选择（RGB 可用 9..12 与 CONST13，RGBA 正常头即使 alpha 也本可用 sub0）；B2R 非最短 op 流；tag10/11 位图超出 n 的位必须为 0（属严格校验，不是容忍点）。

## 6 编码器选择（E，仅参考编码器）

容器：W/H 非零且 ≤65535（否则 DIMENSIONS/LIMIT）；format≥4→FLAGS；flags 仅 0 或 `format==YUVA420P` 且 `flags==QOI_NEXT_ROW_RUN(1)`（否则 FLAGS）；colorspace 忽略；输出 hflags 恒 0。预测与 tag 代价（qn_plan）：每块先查全等 prev→tag0/pred0，再查全等 up→tag0/pred1（仅 YUV 每块；RGB 组内对全组做游程判断）；否则比较 LEFT/UP 估计代价，UP 仅在严格更小时选（YUV 逐块；RGB 三色共用 pred，RGBA alpha 的 apred 独立估）。tag 候选按代价取最小（平手保留先出现者）：零；RGB/RGBA 常数非零残差→CONST13；固定宽 w=最小有符号位宽；c==1 且 w≤4→SPARSE1；w≤4→SPARSE-SMALL（位图+半字节）；c==2 且 3<best→SPARSE2；SPARSE8；YUV（esc=1）仅在 `n≠16 || (w≤4 ? (w≥3 && c>6) : c≥4)` 时评估 ESCAPE 候选，按代价 `ceil(k·n/8)+#exception` 比较 ESCAPE2(k=2)、ESCAPE4(k=4，仅 w>4)、ESCAPE3(k=3，仅 w≥4)。`width(d)` 为 sign-fold 后所需有符号位宽；tag 选择非规范。正常组判定：YUV 每块全等左→tag0；全等上→tag0/pred1；YUVA A 按行/槽变化决定 kind00（A≡left）、A 子头 am0（上行为同且 rows 规则）、am1（全等）、am3（仅 1..2 槽偏离 left）、否则 am2；YUVA/RGB 的游程只吸收整组等 prev（LEFT）或整组等上行（UP）的组（YUVA 还要求 A 同时等左/等上）；YUV 未被游程吸收且 YUV 全等左、全等上或全常数时走短组（left-zero 或 yup，yconst 仅在非 lz_yuv 且非 yup 时判定；A 是否等左决定 achg），其余走正常组。RGB/RGBA：整组等 prev→LEFT 游程，否则 y>0 且整组等上→UP 游程，否则正常组（RGBA 全组 A==prevA→2 B 头隐式 A，否则 sub0 四块）；B2R 区域由编码器按代价 `region_bytes+2 <= 正常组 base_cost+1` 开关，组数 ≤255，区域 RUN 每 op ≤60 像素，区域关闭时冲刷挂起 run；零游程 token 最大：RGB 318 组、YUV 286 组、跨行合并，遇变化/结束冲刷。编码器在所有忽略/保留位写 0（包括 h16 bit15、h24 bits18..23、ah 未用位、掩码空槽、n=0 字段、yconst 缺失段、填充高位、tag10 奇数高 nibble）。

**计行口径。** `c99ref16/count_lines.py`：去注释后非空白物理行，预处理/宏/typedef/表均计；本头文件 724 计行（`wc -l` 物理 771 行），模块 api/swar/rgb/yuv/container=33/162/265/213/51。头注释中“cache 更新由每组最后像素”在 RGB/RGBA 零游程处仅对 token 末 prev 记一次（中间组末像素不记），与代码实际行为不符；头注释 A 子头 `am=3` 写 k(1..2)，但实现还接受 bits2..5 全 0 且 bits6..7 非零的 k=0 情形（见 §3）；头注释“strict ... reserved fields fail”也未覆盖 am=2 bits22..23、am=3 未用位等被忽略的位（见 §5）。以上均以正文 D 规则为准。