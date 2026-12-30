# QNC4 v1 扩展规范：4:2:0/4:2:2 采样 Trait 块核（第22轮终版）

**范围与标记。** 本规范定义 `QNC4` 外封与四个子采样 profile：I420 `0x01`、YUVA420P `0x15`、I422 `0x41`、YUVA422P `0x55`；参考实现为 `c99ref21_yuv/qoi_yuv.h`（SHA-256 `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`）。本规范取代已作废的 `QNC3-spec16`（旧）与历史草稿 `QNC3-spec21`；`QP` 核心规范不变。本扩展**不含 RGB/RGBA QNC4 profile，也不含 4:4:4**（4:4:4 只用 `QP` 核心规范）。未标 E 的规则均为 D：解码器必须遵守并接受所有语法合法流（含非最短 tag/预测选择），不得按编码代价或最小性拒绝。§6 为 E。所有多字节整数小端；位字段 LSB-first（样本 i 位于位偏移 i·w）；残差算术 mod 256。Alpha 为全分辨率（straight，无预乘），`A=0` 的隐藏 YUV 样本必须原样保留。无 CRC、无长度字段、无颜色空间语义。**strip64 未定义；无独立 rowzero 算子**（kind 10 的 LEFT 填充在行首即补零，见 §4）；容器 hflags 字节必须为 0；参考 API 的 `QOI_NEXT_ROW_RUN`(1) 仅作描述符提示、只对带 Alpha 的 420/422 接受，不改变码流任何字节。

## 1 容器、raw 布局、API 与错误（D）

| 偏移 | 0..3 | 4 | 5 | 6..9 | 10..13 |
|---|---|---|---|---|---|
| 字段 | `QNC4` | format flag | hflags=0 | W u32le | H u32le |

头固定 **14 B**；载荷自偏移 14 至流末，长度只能由语法推出。`cw=ceil(W/2)=(W+1)/2`；420 的 `ch=ceil(H/2)=(H+1)/2`，422 的 `ch=H`。

| format flag | profile（API enum） | raw 布局（平面连续，无行/平面填充） | raw 字节数 |
|---|---|---|---|
| `0x01` | I420 (2) | Y=`W×H`，U、V=`cw×ch` | `WH+2cwch` |
| `0x15` | YUVA420P (3) | 同上，末平面 A=`W×H`（全分辨率） | `2WH+2cwch` |
| `0x41` | I422 (4) | Y=`W×H`，U、V=`cw×H` | `WH+2cwH` |
| `0x55` | YUVA422P (5) | 同上，末平面 A=`W×H` | `2WH+2cwH` |

API enum：RGB=0, RGBA=1, I420=2, YUVA420P=3, I422=4, YUVA422P=5；本扩展只接受 2..5。错误码 enum：OK=0, ARG=1, MAGIC=2, LEGACY=3, FLAGS=4, UNSUPPORTED=5, GRAMMAR=6, LIMIT=7, DIMENSIONS=8, TRUNCATED=9, TRAILING=10, PADDING=11, CRC=12, BITS=13, PREFIX=14, RUN=15, CAPACITY=16；参考解码器从不返回 LEGACY/UNSUPPORTED/PADDING/CRC/BITS/PREFIX/RUN。**头校验顺序（先报先得）**：`stream`/`h` 空→ARG；`size<4`→TRUNCATED；**先验 magic**，`≠QNC4`→MAGIC（4≤size≤13 亦然）；magic 对后 `size<14`→TRUNCATED；`byte5≠0` 或 format flag∉{0x01,0x15,0x41,0x55}→FLAGS；`W==0∨H==0`→DIMENSIONS；`W>65535∨H>65535`→LIMIT；raw 字节数 > SIZE_MAX−32→LIMIT。`qoi_next_parse_header` 成功时返回 W、H、format、flags=0、header_size=14。

`qoi_next_encode`：参数空→ARG；W 或 H 为 0→DIMENSIONS；>65535→LIMIT；`format∉[2,5]`→FLAGS；`d->flags` 必须为 0，或（format 为 YUVA420P/YUVA422P 且 flags==QOI_NEXT_ROW_RUN(1)），否则 FLAGS；raw 溢出→LIMIT；分配失败→CAPACITY；输出 `QNC4`、byte4=`qy_flags[format]`（0x01/0x15/0x41/0x55）、byte5=0、LE32 W/H；`colorspace` 忽略；成功返回 OK 并给出 malloc 缓冲与长度。`qoi_next_decode`：三个参数空→ARG；先把 `*d` 清零、`*out_pixels=NULL`；头错误原样返回；`out_format` 必须为 `KEEP=0xFFFFFFFF` 或等于头 format，否则 ARG；raw 溢出→LIMIT；malloc 失败→CAPACITY；载荷结果 0=成功、2→TRAILING、其余→GRAMMAR；**任何失败后 `d` 保持全零且 `*out_pixels=NULL`**；成功填 W、H、format、colorspace=0、flags=0 并返回 raw 缓冲。**必须恰好消费全部载荷字节**：解码完所有宏组后仍有剩余→TRAILING；载荷内任何截断/非法语法→GRAMMAR（不是 TRUNCATED）；游程未在图像内走完（结束时还剩 run）→GRAMMAR。

## 2 共享 16 样本残差块（D）

每块 n 个样本（n=1..16；n=0 槽无载荷且字段整 5-bit 忽略，**不校验 pred/tag/up**），调用方给定块首 LEFT 基值 `blk_prev` 与可选 UP 指针。残差 `d[i]=(s[i]−pred[i]) mod 256`；LEFT：`pred[0]=blk_prev`，`pred[i]=s[i−1]`（前缀和）；UP：`pred[i]=up[i]`（up 必须存在，否则 n>0 时 GRAMMAR）。重建 `s[i]=(pred[i]+d[i]) mod 256`。n=16 走定长路径，n<16 为尾块路径；两路径对固定宽/ESCAPE/HALF 末字节未用高位都**宽松**（任意值），对位图越界位/稀疏位置**严格**。

| tag | 语义 | 载荷（D） |
|---:|---|---|
| 0 | ZERO | 无字节；全部 d=0（LEFT 全填 blk_prev；UP 复制 up）。 |
| 1..8 | FIXED，w=tag | 每样本 w bit 偏移二进制码 c（`d=(c−2^(w−1)) mod 256`），LSB-first 紧排，共 `ceil(n·w/8)` B（n=16 恰 2w B）；末字节高位忽略。 |
| 9 | SPARSE1 | 1 B：低 nibble=pos，高 nibble=4-bit 有符号补码 c（bit3 符号，值 −8..7，`d=c mod 256`）；要求 pos<n（n=16 自动）；其余 d=0。 |
| 10 | SPARSE-SMALL | 位图 `B=ceil(n/8)` B（LSB-first：样本 i 在字节 i>>3 的 bit i&7；**1=非零**）；必须位图非零且 bits n..8B−1 全 0（否则 GRAMMAR）；随后按索引升序对置位样本写 c 个 4-bit 有符号补码残差，每字节两个（低 nibble 在前）；c 奇数时末字节高 nibble 忽略。 |
| 11 | SPARSE8 | 与 tag10 相同位图及同样检查；随后按索引升序每个置位样本 1 个原始 8-bit 残差字节（无符号字节即 mod 256 差值）。 |
| 12 | SPARSE2 | 3 B：byte0 低 nibble=p0、高 nibble=p1，byte1=d[p0]，byte2=d[p1]；必须 `p1>p0` 且 `p1<n`；其余 d=0。 |
| 13 | ESCAPE2 | k=2，bias=2，esc=3；先 `ceil(n·k/8)` B 的 k-bit 码（样本 i 在位偏移 i·k，LSB-first；n=16 恰 4 B），再按索引升序每个 c=esc 的位置 1 个原始 8-bit 残差字节；c≠esc→`d=(c−bias) mod 256`，c=esc→下一异常字节；末字节高位忽略。 |
| 14 | ESCAPE4 | k=4，bias=8，esc=15；码段 `ceil(n·4/8)` B（n=16 恰 8 B），其余同 tag13。 |
| 15 | HALF_FIXED | 要求 n>8（n=16 或尾块 9..15；n≤8→GRAMMAR）。1 B：`w0=b&15`，`w1=b>>4`，必须 w0≤8 且 w1≤8。前 8 样本用 w0-bit 偏移二进制码（bias=2^(w0−1)），恰 w0 B；后 n−8 样本用 w1-bit 码，恰 `ceil((n−8)·w1/8)` B；w0=0 或 w1=0 表示该段全零残差；末字节高位忽略。仅 n=16 时 w1 恰 8 样本→w1 B。 |

**n 的路径差异与严格点。** n=16：tag9 的 pos nibble 0..15 恒合法；tag10/11 位图恰 2 B 且必须非零（无越界位域）；tag12 只要求 p1>p0；tag15 读 `1+w0+w1` B；FIXED 每块读 2w B。n=1..15：tag1..8 读 `ceil(nw/8)` B；tag9 要求 pos<n；tag10/11 位图 B 字节必须非零且 `bm>>n==0`；tag12 要求 p1<n；tag13/14 读 `ceil(nk/8)` B；tag15 要求 n>8 读 `1+w0+ceil((n−8)w1/8)` B；任何载荷不足→GRAMMAR。n=16 的 FIXED/ESCAPE/HALF 与 n<16 的同名 tag 语义一致，只有字节数按上表。tag 15 在本版为 **HALF_FIXED**（不是 ESCAPE3）；ESCAPE 只有 tag13/14。

## 3 几何与采样 Trait（D）

`cw=(W+1)/2`，`ngx=(W+31)/32`；`gy=0..ngy−1` 外层、`gx=0..ngx−1` 内层按光栅序。**420**：`sy=2`，`ch=ngy=(H+1)/2`，`y0=2·gy`，`rows=(y0+1<H)?2:1`。**422**：`sy=1`，`ch=ngy=H`，`y0=gy`，`rows=1`。每组：`x0=32·gx`，`pw=min(32,W−x0)`，`n0=min(pw,16)`，`n1=max(pw−16,0)`，`xc=16·gx`，`nc=min(16,cw−xc)`（nc 恒 ≥1）；`have_up=(gy>0)`。每组覆盖 Y 行 y0 的 `(x0,n0)` 与（n1>0）`(x0+16,n1)`；420 的 rows=2 时 Y 行 y0+1 同样两块；U、V 各一块于色度行 gy、列 xc 起 nc 样本；YUVA 的 A 在行 y0（rows=2 时 y0+1）与 Y 同宽。

| 项 | 4:2:0（0x01/0x15） | 4:2:2（0x41/0x55） |
|---|---|---|
| sy / ch / ngy | 2 / ceil(H/2) / ceil(H/2) | 1 / H / H |
| rows / y0 | `(2gy+1<H)?2:1` / `2·gy` | 恒 1 / `gy` |
| 普通组头（kind 0/3） | **4 B**：6 个 5-bit 字段位于位 2,7,12,17,22,27 = Y0,Y1,Y2,Y3,U,V | **3 B**：4 个 5-bit 字段位于位 2,7,12,17 = Y0,Y1,U,V；**bits22..23 必须 0，否则 GRAMMAR** |
| 满组块数（含 Alpha） | 6（Y0..Y3,U,V）+ 4 A = 10 | 4（Y0,Y1,U,V）+ 2 A = 8 |
| kind 3（11） | 仅 YUVA；I420→GRAMMAR | 同左 |
| Alpha 子头码 | am=0(1B UP)/1(2B CONST)/2(3B 四块)/3(2B 掩码+1..2 块) | am=0(1B UP)/1(2B CONST)/2(2B 两块字段)/3(1B 单槽) |
| raw 平面 | Y=WH, U/V=cw·ch, [A=WH] | Y=WH, U/V=cw·H, [A=WH] |

**字段 f=5 bit：`pred=f&1`，`tag=f>>1`（0..15）。** 所有 LEFT 基值只依赖 gx：**行首（gx=0）恒为 0**，不含“y0>0 继承上一行末像素”。上游基值（UP）除特别说明都是“紧邻的上一行”指针，`have_up=gy>0` 时存在。

**正常组（kind 0 或 3）块顺序与基值**：按 Y0,Y1,(Y2,Y3),U,V 顺序解码。n=0 槽跳过（字段忽略）。n>0 时 pred=1 → UP，需要 up 指针非空否则 GRAMMAR；pred=0 → LEFT。字段从组头取出。

| 块 | n | LEFT 基值（prev） | UP 指针（pred=1 时） |
|---|---|---|---|
| Y0（行 y0，x0） | n0 | gx>0 ? Y[y0·W+x0−1] : 0 | gy>0 ? Y[(y0−1)·W+x0] : 无 |
| Y1（行 y0，x0+16） | n1 | n1>0 ? Y[y0·W+x0+15] : 0 | gy>0 且 n1>0 ? Y[(y0−1)·W+x0+16] : 无 |
| Y2（行 y0+1，x0；仅420 rows=2） | rows=2 ? n0 : 0 | rows=2 且 gx>0 ? Y[(y0+1)·W+x0−1] : 0 | rows=2 且 gy>0 ? Y[y0·W+x0] : 无 |
| Y3（行 y0+1，x0+16；仅420 rows=2） | rows=2 ? n1 : 0 | rows=2 且 n1>0 ? Y[(y0+1)·W+x0+15] : 0 | rows=2 且 gy>0 且 n1>0 ? Y[y0·W+x0+16] : 无 |
| U（行 gy，xc） | nc | gx>0 ? U[gy·cw+xc−1] : 0 | gy>0 ? U[(gy−1)·cw+xc] : 无 |
| V（行 gy，xc） | nc | gx>0 ? V[gy·cw+xc−1] : 0 | gy>0 ? V[(gy−1)·cw+xc] : 无 |

注意 Y2/Y3 的 UP 是**本组已解码的行 y0**，但仍要求 gy>0（首组行 `have_up=0` 时 pred=1 一律 GRAMMAR）。kind 0 的 YUVA：解完 YUV 后，A 行 y0 全填 `pa0=(gx>0 ? A[y0·W+x0−1] : 0)`（pw 字节），rows=2 时行 y0+1 全填 `pa1=(gx>0 ? A[(y0+1)·W+x0−1] : 0)`（pw 字节）。kind 0 的 I420 到此结束。kind 3 的 YUVA 在此后接 A 子头（§4）。

## 4 组 token、游程与 Alpha 子头（D）

组首字节 `tok`，`kind=tok&3`。

- **kind 0（00）正常组**：见 §3；I420 与 YUVA 均可。**kind 3（11）**：普通组 + A 子头，仅 YUVA；I420→GRAMMAR。两者组头分别为 4 B（420）/3 B（422）；不足字节→GRAMMAR。
- **kind 1（01）跨行零游程**：`dir=(tok>>2)&1`（0=LEFT，1=UP），`count5=tok>>3`；count5=0→GRAMMAR；count5=31 时读 1 扩展字节 ext，`cnt=31+ext`（31..286），否则 `cnt=count5`（1..30）；缺少扩展字节→GRAMMAR。游程含当前组，覆盖 `cnt` 个连续宏组（可跨行）；`run=cnt−1` 在后续组逐个消耗。dir=UP 要求填充的每个组 `gy>0`（当前 gy=0→GRAMMAR）；计数超出图像末（循环结束仍 run>0）→GRAMMAR。**LEFT 填充**：每个宏组内 Y 行 y0 全填其行首 LEFT 值 `gx>0 ? Y[y0·W+x0−1] : 0`（pw 字节），rows=2 时行 y0+1 全填 `gx>0 ? Y[(y0+1)·W+x0−1] : 0`；U/V 各填 `gx>0 ? U/V[gy·cw+xc−1] : 0`（nc 字节）；YUVA 的 A 行 y0 填 `gx>0 ? A[y0·W+x0−1] : 0`，行 y0+1 填 `gx>0 ? A[(y0+1)·W+x0−1] : 0`。行首值按当时已填充数据现算，因此沿光栅传播。**UP 填充**（gy>0）：Y 行 y0 ← 上一行 y0−1 同 x0 的 pw 字节；rows=2 时行 y0+1 ← 新行 y0（两者都等于上一行 y0−1）；U/V ← 上一色度行 `(gy−1)` 同 xc 的 nc 字节；YUVA A 行 y0 ← 上一行 y0−1，行 y0+1 ← 新行 y0。填充是语义复制，不校验数据是否真等左/上。
- **kind 2（10）短组**：`tok = 2 | (yup<<4) | (achg<<3)`；bits 2 与 5..7 必须 0（`tok&0xE4!=0`→GRAMMAR）；`achg=1` 仅 YUVA（I420→GRAMMAR）；`yup=1` 要求 gy>0（否则 GRAMMAR）。无 yconst 载荷（本版 bit2 恒 0，旧 6 字节 yconst 形式不在本扩展）。`yup=1`：Y/U/V 按上述 UP 语义填（不含 A）；`yup=0`：Y/U/V 按 LEFT 语义填（每行行首值，**行首即补 0 = rowzero**）。YUVA 的 A：`achg=1` 时随后读 A 子头；`achg=0` 时 A 行 y0 全填 `pa0=(gx>0 ? A[y0·W+x0−1] : 0)`，rows=2 时行 y0+1 全填 `pa1=(gx>0 ? A[(y0+1)·W+x0−1] : 0)`（**即使 yup=1，A 也按 LEFT 行首值填，不复制上行**）。

**A 子头**（仅在 YUVA 的 kind 3，或 kind 2 且 achg=1 时出现；块按 §2 的 YUV tag 语义解码，tag13/14/15 即 ESCAPE2/ESCAPE4/HALF_FIXED，**没有 CONST**）。首字节 a0，`am=a0&3`；不足字节→GRAMMAR。`pa0=(gx>0 ? A[y0·W+x0−1] : 0)`，`pa1=(rows=2 且 gx>0 ? A[(y0+1)·W+x0−1] : 0)`。

**4:2:0 Alpha 子头（四码）**

- `am=0`：要求 `a0==0` 且 `have_up`（gy>0），否则 GRAMMAR；A 行 y0 ← 上一行 y0−1 的 pw 字节，rows=2 时行 y0+1 ← 新行 y0；无更多字节。
- `am=1`：要求 `a0==1` 后读 1 字节 v，否则 GRAMMAR；A 行 y0（rows=2 时含 y0+1）全填 v（各 pw 字节）。
- `am=2`：再读 2 字节，`ah=a0|b1<<8|b2<<16`；**bits22..23 必须 0**，否则 GRAMMAR。四槽 5-bit 字段位于 bits 2,7,12,17 = 槽 0..3；按槽序解码：槽0=A 行 y0 前 n0（LEFT=pa0，UP=gy>0 ? A[y0−1][x0]）；槽1=行 y0 后 n1（LEFT=n1>0 ? A[y0][x0+15] : 0，UP=gy>0 且 n1>0 ? A[y0−1][x0+16]）；槽2=行 y0+1 前 n0（仅 rows=2；LEFT=rows=2 且 gx>0 ? pa1 : 0，UP=rows=2 且 gy>0 ? A[y0][x0]）；槽3=行 y0+1 后 n1（仅 rows=2；LEFT=rows=2 且 n1>0 ? A[y0+1][x0+15] : 0，UP=rows=2 且 gy>0 且 n1>0 ? A[y0][x0+16]）。n=0 槽无载荷且字段忽略。
- `am=3`：`mask=(a0>>2)&15`，`k=popcount(mask)`；要求 `mask!=0`、`k≤2` 且 read b1 存在，否则 GRAMMAR；`ah=a0|b1<<8`；**k=1 时要求 `ah>>11==0`**（bits11..15 为 0），否则 GRAMMAR。`j=0`；对槽 0..3：mask 置位则取 `field=(ah>>(6+5·j))&31` 并 `j++`，否则 field=0。槽几何同 am=2；field=0 即 tag0/pred0，按 LEFT 把该槽填成其 LEFT 起始值（槽0=pa0；槽1 在槽0之后=n1>0?A[y0][x0+15]:0；槽2=(rows=2 且 gx>0)?pa1:0；槽3 在槽2之后=rows=2 且 n1>0?A[y0+1][x0+15]:0；n=0 槽不写无载荷）。n=0 槽即使 mask 置位也消耗其 5-bit 字段并 j++（字段忽略）。

**4:2:2 Alpha 子头（三码；rows 恒 1）**

- `am=0`：要求 `a0==0` 且 gy>0，否则 GRAMMAR；A 行 y0（行号=gy）← 上一行 y0−1 的 pw 字节。
- `am=1`：要求 `a0==1` 后读 v；A 行 y0 全填 v（pw 字节）。
- `am=2`：再读 1 字节，`ah=a0|b1<<8`；**bits12..15 必须 0**；且若 `n1==0` 则字段 1（bits7..11）必须为 0，否则 GRAMMAR。槽0=行 y0 前 n0：LEFT=pa0，UP=gy>0 ? A[y0−1][x0]；槽1=行 y0 后 n1：LEFT=n1>0 ? A[y0][x0+15] : 0，UP=gy>0 且 n1>0 ? A[y0−1][x0+16]。字段 `(ah>>2)&31`、`(ah>>7)&31`；n=0 槽无载荷且字段忽略（但 n1=0 的非零右字段仍按上行拒绝）。
- `am=3`：仅 1 B（不再读字节）：`slot=(a0>>2)&1`，`field=a0>>3`（bits3..7，5 bit）；若 `slot==1` 且 `n1==0` → GRAMMAR。槽0 用字段 `slot?0:field`，槽1 用字段 `slot?field:0`；基值同 am=2。未选槽 field=0 → tag0/pred0，按 LEFT 填其起始值（slot0=pa0；slot1 在 slot0 后=n1>0?A[y0][x0+15]:0）。

## 5 校验汇总与宽松点（D）

**严格失败→GRAMMAR**（容器码与 TRAILING 除外）：§1 的头/载荷/尾随规则；块载荷不足、n>0 且 pred=1 无 UP 指针、SPARSE1 pos≥n、SPARSE2 p1≤p0 或 p1≥n、SPARSE-SMALL/8 位图全 0 或 bits≥n 非零、HALF_FIXED n≤8 或 w0/w1>8、tag 缺失；组头不足；422 普通头 bits22..23 非零；kind1 count5=0/缺扩展字节/UP 于 gy=0/计数越过图像末；kind2 保留位 bits2,5..7 非零/achg 于 I420/yup 于 gy=0；kind3 于 I420；A 子头 am0 非零或 gy=0、am1 非 1 或缺 v、420 am2 缺字节或 bits22..23 非零、420 am3 mask=0 或 k>2 或缺 b1 或 k=1 且 bits11..15 非零、422 am2 缺字节或 bits12..15 非零或 n1=0 且字段1非零、422 am3 slot=1 且 n1=0；`A` 块越界与截断。**宽松/必须接受**：固定宽、ESCAPE、HALF_FIXED 末字节未用高位任意；SPARSE-SMALL 奇数残差末高 nibble 任意；SPARSE-SMALL/8 位图（n<16）越界位必须为 0（属严格）；HALF_FIXED w0=0/w1=0；n=0 槽的 pred/tag/字段任意（含无上行时 pred=1）；422 am2 在 n1=0 时只要求字段1=0（其余 bits 已由 bits12..15 约束）；kind1 count=1；kind2 无 yconst；任何合法 tag/预测选择与非最短表示（不按代价/最小性拒绝）；游程/短组/UP 语义复制不校验被填数据是否真等于左/上；`am=0` 的 COPY 与 `kind1/2` 的 UP 均按几何复制不验证；YUVA kind0 的 A 填充不验证；colorspace 忽略、hflags=0；descriptor `flags=1` 对 YUVA 接受但不写码流。

## 6 参考编码选择（E，仅参考编码器）

块：每个 n 样本块对 LEFT（基值=块首 LEFT）与 UP（仅当 up 存在）分别求残差；先查全等 LEFT→tag0/pred0，再查全等 UP→tag0/pred1（n=16 快路径同样），否则各自计算最小位宽 w（符号折叠后）与非零计数 c，按代价选 tag（并列保留先出现者）：ZERO、FIXED(w)、SPARSE1（w≤4 且 c=1）、SPARSE-SMALL（w≤4）、SPARSE2（c=2 且 3<best）、SPARSE8、ESCAPE2/4（仅 w≥5 且 c≥4 等门限）、HALF_FIXED（n>8 且条件满足，w0/w1 各段最小位宽）；再按计划选择 UP 仅在估计代价严格更小时使用。组级：整组 YUV 全等 LEFT（且 A 全等左）→kind1 LEFT 游程；整组全等 UP（且无 Alpha 变化或 A 全等上）→kind1 UP 游程；否则未被游程吸收时，若 YUV 全等左/全等上/全等常数→kind2 短组（按需 yup/achg；本版无 yconst；A 全等左→achg=0，否则 A 子头），否则 kind0 或（YUVA 且 A 行不恒等 LEFT）kind3 + A 子头；A 子头按 am0（上行为同）/am1（全等常数）/am3（420 仅 1..2 槽偏离左，422 仅 1 槽偏离左）/am2（其余）选择。游程每 token 最多 286 组（420/422 共用），可跨行。编码器在所有保留/未用位写 0（422 头 bits22..23、am2 保留位、am3 未用位、n=0 字段、HALF 未用高位、位图越界位、SPARSE-SMALL 奇数高 nibble），但解码器按 §5 对约定宽松位不得拒绝。编码器不写 strip64/rowzero 标志。

## 7 锚点向量（C99 + Python 双解码对账）

每行均以参考 C99 解码器（`qoi_yuv.h`）与独立 Python 解码器（`qnc4_decode.py`）逐字节对账一致；完整清单与哈希见 `crosscheck_results.json`。流列为完整十六进制（含 14 B 头）；raw 为 Y|U|V[|A] 平面串接。

| 名称 | 流 hex | 解码 raw（hex 或说明） |
|---|---|---|
| I420 1×1 kind0 全 tag0 | `514e43340100010000000100000000000000` | `000000` |
| I420 16×1 Y0 tag2(FIXED w=2)，U,V tag0 | `514e4334010010000000010000001000000000000000` | `fefcfaf8f6f4f2f0eeeceae8e6e4e2e000000000000000000000000000000000` |
| I422 25×1 Y1 n=9 tag1(FIXED w=1) | `514e4334410019000000010000000001000000` | `00000000000000000000000000000000fffefdfcfbfaf9f8f70000000000000000000000000000000000000000000000000000` |
| YUVA420P 1×1 kind3 A 子头 am=1 v=7 | `514e433415000100000001000000030000000107` | `00000007` |
| I420 64×1 kind1 LEFT 游程 cnt=2 | `514e43340100400000000100000011` | 128 B 全 00 |
| I420 32×1 kind2 LEFT 短组（行首补 0） | `514e43340100200000000100000002` | 64 B 全 00 |
| I420 16×1 Y0 tag15(HALF_FIXED w0=w1=1) | `514e43340100100000000100000078000000110000` | `fffefdfcfbfaf9f8f7f6f5f4f3f2f1f000000000000000000000000000000000` |
| YUVA422P 1×1 kind3 A 子头 am=2 两字段 0 | `514e4334550001000000010000000300000200` | `00000000` |

说明：第 3 行 Y1 的 9 个样本同一 `d=−1`，LEFT 前缀和得到 `ff fe … f7`（起始左值 0）；这验证了尾块路径与 FIXED 偏移二进制。第 7 行 Y0 为 n=16 的 HALF_FIXED，`w0=w1=1` 给出 `d=−1` 前缀和 `ff fe … f0`。所有向量经 `crosscheck_qnc4.py` 的手工向量用例运行 C99/Python 双解码对账；`crosscheck_results.json` 的 `handcraft_valid` 列出用例名。
