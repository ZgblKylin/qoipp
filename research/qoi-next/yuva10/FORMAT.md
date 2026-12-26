# QNA9 v2 / YUVA10 实验码流格式说明

本文是 `research/qoi-next/yuva10/` 的 **QNA9 version 2（YUVA10）** 无损码流的 bit-exact 规范；对应实现 [qn_yuva10.hpp](qn_yuva10.hpp)、[qn_yuva10_common.hpp](qn_yuva10_common.hpp)、缓冲封装 [yuva10_buffers.hpp](yuva10_buffers.hpp)、CLI [yuva10_tool.cpp](yuva10_tool.cpp)。这是实验码流，不是 QOI/QOY 兼容文件，也不是最终 QOI Next 容器格式。

**与旧 QNA9 v1 的关系：** v1（`alpha9/`，magic `QNA9`、version=1、layout 0/1、flags=1）的载荷语义完全不变，本文不改写 v1 定义。v2 复用同一个 4 字节 magic `QNA9`，但 version=2、layout 固定 1、flags 固定 0x07，载荷语法换成 YUV9 已验证的 flags7 语义。旧 v1 解码器必须拒绝 v2（`ERR_VERSION`），新 v2 解码器必须拒绝 v1（`ERR_VERSION`）；不存在"按头内版本/标志自动切换旧语法"的路径，也不存在把 v1 流静默按 v2 解释的路径。

## 1. 容器（20 B 头 + 12 B 尾，固定开销 32 B）

所有多字节整数为小端无符号。载荷为 LSB-first 位流：字段值按 bit0→bitN−1 写入，字节内低位先填，写满 8 bit 输出一个字节。总长度必须恰为 `32 + ceil(payload_bits / 8)`，不允许尾随字节。

### 1.1 20 B 头

| 偏移 | 字节 | 字段 | v2 取值 |
|---:|---:|---|---|
| 0..3 | 4 | magic | ASCII `QNA9` = `51 4E 41 39` |
| 4 | 1 | version | 必须恰为 **2**（v1 的 1 必须返回 `ERR_VERSION`） |
| 5 | 1 | layout | 必须恰为 **1** = YUVA420P（0=RGBA32 属于 v1，v2 中返回 `ERR_LAYOUT`；其它值同） |
| 6 | 1 | flags | 必须恰为 **0x07**：bit0=`SHORT_TAIL_GH`，bit1=`TAG14_TRUNCATED_RICE`，bit2=`ROW_COPY`；三位全开且其它位为 0；任何其它值返回 `ERR_FLAGS`（v2 没有 flags=0x01/0x05 等其它 profile） |
| 7 | 1 | header_bytes | 必须恰为 **20**（否则 `ERR_HEADER_BYTES`） |
| 8..11 | 4 | width u32 LE | W ≥ 1，W ≤ 1<<24 |
| 12..15 | 4 | height u32 LE | H ≥ 1，H ≤ 1<<24 |
| 16..19 | 4 | header_crc32 u32 LE | CRC-32/ISO-HDLC over bytes 0..15（zlib.crc32 值） |

`flags=0x07` 只声明本 v2 的固定语法集合；载荷中并没有逐位开关分支，解码器必须按下面三开关全开的语法读取。

### 1.2 载荷与 12 B 尾

- 载荷从偏移 20 开始，长度为 `payload_bytes = ceil(payload_bits / 8)` 字节；最后载荷字节中高于 `payload_bits % 8` 的未使用位必须为 0。
- 尾固定 12 B：`payload_bits u64 LE`（实际位流位数，不含补零）+ `payload_crc32 u32 LE`（CRC-32/ISO-HDLC over 全部载荷字节，含最后字节的零补齐位）。
- 编码器严格单遍追加：先写 20 B 头（不回填），再 append 载荷，finish 时写 12 B 尾。每个平面按 y 递增读取唯一一次原始行（Y 各行 → U 各行 → V 各行 → A 各行），不预扫描整帧、不回读输入、不重定位输出。内存为两条 `W` 字节行缓冲 + 64 KiB 输出缓冲 + 常量状态（A 平面复用同一对行缓冲；U/V 宽度 ≤ W）。
- 头 CRC 仅在头 16 B 上，尾 CRC 仅在载荷整字节上；尾本身不受 CRC 保护（沿用 v1）。

### 1.3 原始布局与遍历

| layout | 名称 | 原始字节布局（无行填充） |
|---:|---|---|
| 1 | YUVA420P | Y(W×H) | U(cw×ch) | V(cw×ch) | A(W×H)，cw=ceil(W/2)，ch=ceil(H/2)，四平面首尾相接 |

- A 是 **全分辨率** 独立平面，位于 V 之后，逐行 W 字节；不是 4:2:0 子采样，不参与 Y/U/V 预测，Y/U/V 也不参与 A 预测。
- 原始数据大小 = `W*H + 2*cw*ch + W*H`。codec 不做颜色转换，不检查 alpha 与 RGB/YUV 的一致性；straight alpha 的语义由数据集保证。
- 四个平面按 **Y, U, V, A** 顺序编码。每平面独立维护上一行缓冲、LEFT 首样本 0；上一平面的状态不带入下一平面。四平面共用同一套平面语法与同一个平面编解码函数，只有 `pw, ph` 不同（Y/A 为 W×H，U/V 为 cw×ch）。
- 本 v2 只定义 YUVA420P layout=1 一个 profile，没有 YUV-only layout；Y 与 U/V 使用同一平面语法是 YUV/YUVA 统一的基础。

## 2. 载荷语法（每平面相同，等价 YUV9 flags=7）

对当前平面 `pw×ph`，行 `y=0..ph-1`，行内 `x=0,16,32,…`。记 `n = min(16, pw - x)`，`s[i]=cur[x+i]` 为当前行样本，`a[i]=above[x+i]` 为同一平面上一行同位置样本。

### 2.1 整行 COPY（ROW_COPY）

- `y == 0`：不写行标志位，直接进入下面的块编码。
- `y > 0`：先写 1 bit：当前整行与上一行逐字节相同 → 写 `1`，该行不再写任何其它位，解码器直接复制上一行；不相同 → 写 `0`，随后按 2.2 编码该行。
- 编码器读入当前行后与已缓存上一行比较，比较和写位都在同一行缓冲中完成，不重读输入。复制行不改变任何块/预测状态（每行 LEFT 首样本仍重置为 0）。

### 2.2 行内零残差 RUN 与短尾

对每个完整 16 样本块（n=16）计算左残差 `uL`（2.4）：

- 若 16 个 `uL` 全为 0（所有样本等于前一样本；`x==0` 时前一样本为 0），该完整块记入当前行连续计数 `nRun`，不立即写位，也不比较 UP。
- 遇到非零完整块、短尾（`n<16`）或行末时结束 RUN，并按下述规则输出（称 flush）：
  - 每满 256 个零块写 13 bit RUN：4 bit 标签 `1111`、1 bit 扩展位 `0`、8 bit `count-1=255`，表示 256 块；剩余数继续按此处理。
  - 余数 `r`：`4 ≤ r < 256` 写一个 13 bit RUN：`1111`、`0`、8 bit `r-1`；`1 ≤ r ≤ 3` 写 `r` 个独立 4 bit 标签 `0000`（定宽 0 的零块）。
  - `nRun==0` 不写位。RUN 不跨行，不能包含短尾。
- RUN 的 13 bit 记号中 `count-1` 是 8 bit 值，故单记号 1..256 块。

**短尾（SHORT_TAIL_GH=1）：** 行末剩余 `n = pw - x`（1..15）不是原始字节，而是长度 n 的 GH 块（2.3 把 16 换成 n）。进入短尾前先 flush 尚未输出的零 RUN。短尾即使左残差全 0 也照常写标签与载荷（不并入 RUN、不写原始样本），因此 `n` 个左残差全零的短尾至少占 4 bit（标签 `0000`，定宽 0）。`y==0` 时短尾只能 LEFT；`y>0` 时与完整块一样可在 LEFT/UP 间选择（同一套 `H_n` 与 +5 严格判据）。

**原始尾部不存在：** v2 的四平面一律启用 SHORT_TAIL_GH；不存在旧 v1 的"短尾 rem 个原始 8 bit 样本"路径，flags 的其他组合也不被接受。

### 2.3 GH 块（长度 n，1..16）

`u[0..n-1]` 是 ZigZag 后的残差（LEFT 或 UP；n=16 为完整块，1..15 为短尾）。令 `m = OR_i u[i]`，

`W(m)` = 0（m==0）；2（m<4）；3（m<8）；4（m<16）；5（m<32）；6（m<64）；7（m<128）；8（m≥128）。

注意定宽码没有 1 bit 宽度码；宽度集合为 `{0,2,3,4,5,6,7,8}`，对应 4 bit 标签 0..7：

| 4 bit 标签 | 模式 | 载荷位数（不含标签） | 写入 |
|---:|---|---|---|
| 0..7 | 定宽 w = {0,2,3,4,5,6,7,8} | n·w | w=0 无数据位；否则按样本顺序写 n 个 w-bit 值，LSB-first |
| 8..13 | Rice k=0..5 | n·(1+k) + Σ(u[i]>>k) | 每样本写 q=u[i]>>k 个 0 bit、再 1 bit、再 k-bit 低余数 `u[i] & ((1<<k)-1)`（k=0 无余数）；LSB-first |
| 14 | 截断 Rice（tag14，替代旧 k=6） | Σ_i (u[i]<4 ? u[i]+1 : 12) | 每样本：若 u<4，写 u 个 0 再写 1 bit（u+1 bit）；若 u≥4，写 **4 个 0** 再写 **8 bit 的 u**（LSB-first，共 12 bit） |
| 15 | 外层扩展 | — | 仅作 RUN/UP 前缀，不能作为 GH body 标签 |

- **选择规则（编码器）：** 在所有候选（定宽、k=0..5、tag14）中取载荷位数最小者；并列时先后次序为 定宽 → 较小 k → tag14（只有严格更小才替换）。任何取得最小值的候选都产生相同码长；解码完全由 4 bit 标签驱动，不依赖选择规则。`k=6` 的普通 Rice 在 v2 中 **不存在**（标签 14 已是截断 Rice）。
- **标签 14 解码：** 每样本先读至多 4 bit：若前 4 bit 内出现 1，则 `u` = 该 1 之前的 0 的个数（0..3）；若前 4 bit 全为 0，则再读 8 bit 得 `u`，并要求 `u ≥ 4`，否则返回 `ERR_TAG14_CANONICAL`。因此编码必然把 u=0 写成 1 bit 的 `1`，u∈{1,2,3} 写成对应个 0 加 1。
- **Rice 解码：** 每样本读一元码 q（连续 0 后跟 1），q>255 返回 `ERR_BITS`（overlong unary）；再读低 k bit（k=0 无），`u=(q<<k)|low`，`u>255` 返回 `ERR_BITS`。
- 定宽 w：读 n 个 w-bit 值；w=0 时无后续位（标签 `0000` 表示该块全部残差为 0）。

### 2.4 残差、LEFT、UP 与选择

有符号差值按 8 bit 环绕后取 ZigZag：`d = (int8_t)(s - pred)`，`u = d>=0 ? 2d : -2d-1`（u∈[0,255]）；反变换 `d = (u>>1) ^ -(u&1)`，重建加法按 256 取模。

- **LEFT：** `uL[i] = zigzag(s[i] - prev)`，块首 `prev = (x==0 ? 0 : cur[x-1])`，块内逐样本 `prev = s[i]`。
- **UP：** `uU[i] = zigzag(s[i] - a[i])`，`a[i]` 为同一平面上一行同位置样本；仅 `y>0` 可用。UP 不使用/不更新 LEFT 的 prev，但块内重建只依赖 above 与残差。
- **完整块非全零 LEFT：** 计算 `H_L = H_16(uL)`；若 `y>0` 计算 `H_U = H_16(uU)`。仅当 `H_U + 5 < H_L`（严格）时选 UP，否则选 LEFT（相等选 LEFT）。
  - LEFT：直接写标准 GH 块（4 bit 标签 + 载荷）。
  - UP：写 5 bit 前缀 `1111` + `1`，再写一个嵌套标准 GH 块（4 bit body 标签只允许 0..14；出现 15 返回 `ERR_NESTED`），载荷为 `uU`，长度 16。总代价 `5 + H_16(uU)`。UP 内 body 为标签 15 非法；UP 首行（y=0）非法（`ERR_PREFIX`）。
- **短尾（n<16）：** 用同一比较和同一 `n`：`H_n(uL)`、`H_n(uU)`（y>0 时），`H_U+5 < H_L` 严格才选 UP；UP 前缀同样是 5 bit，随后嵌套 GH 块长度为 n。短尾的 LEFT 全零不触发 RUN。
- 完整块且全零 LEFT：直接进入 2.2 RUN，不比较 UP。
- 解码器每个完整块循环：若有未完成 RUN 则直接输出当前左值 16 次（x==0 时为 0；沿用本行此前重建结果）并继续；否则读 4 bit 标签：`0..14` → LEFT 重建（标签 0 视为全零残差独立块）；`15` → 读 1 bit ext：ext=0 读 8 bit `count-1`，count=c+1（1..256），要求 count ≤ 本行从 x 起的剩余完整块数（否则 `ERR_RUN`），输出当前左值常量 16×count；ext=1 时若 y==0 → `ERR_PREFIX`，否则读 4 bit body 标签（15 → `ERR_NESTED`）按 UP 重建。RUN 不得超过行内剩余完整块，也不得覆盖短尾。

### 2.5 每平面/整帧补齐

- 所有平面的位流连续拼接到同一 LSB-first 载荷，不按平面或按行对齐字节。
- 整帧全部平面写完后才补齐到整字节：最后一个载荷字节的高位零填充。`payload_bits` 记的是补齐前的实际位数（= 四平面 payloadBits 之和）。
- 解码完 Y,U,V,A 全部几何块/行后，`bitsRead` 必须等於 `payload_bits`，否则 `ERR_BITS`；未用高位必须为 0，否则 `ERR_PADDING`。不允许多余位/多余字节。

### 2.6 上界与统计

`encode_bound_yuva10(W,H) = 32 + 2*raw_bytes + 1024` 字节（raw_bytes = 2WH + 2*cw*ch）；最坏完整块 4+16*8=132 bit＋UP 5 bit、短尾 GH ≤ 4+16*8（n≤15 时 ≤ 4+15*8）、行标志 1 bit/行，均远小于 2 倍 raw。实际流按最小编码，不保证对任意输入都不大于 v1 或 QOY4。

`YuvaStats`：`plane[4].payloadBits`（该平面实际载荷位数，含行标志、RUN、标签、短尾）、`rowFlags`、`rowCopiedRows`、`fullBlocks`、`tailBlocks`、`tailSamples`、`leftBlocks`、`upBlocks`、`zeroRunBlocks`、`leftFixed[8]`、`leftRice[6]`、`leftTag14`、`upFixed[8]`、`upRice[6]`、`upTag14`、`tailFixed[8]`、`tailRice[6]`、`tailTag14`、`runShortTags`、`runLongTokens`、`runTokens256`、`runSegments`（最大连续零块段数）、`maxRunBlocks`；总 `payloadBits = Σ plane.payloadBits`（= 尾 payload_bits）、`payloadBytes`、`padBits`、`totalBytes`。编码/解码填同一组计数，测试逐字段比对一致。

## 3. 错误码与校验顺序

`qna9v2::Status`：`OK=0, ERR_ARG=1, ERR_RAW_SIZE=2, ERR_CAPACITY=3, ERR_MAGIC=4, ERR_HEADER_CRC=5, ERR_VERSION=6, ERR_HEADER_BYTES=7, ERR_LAYOUT=8, ERR_FLAGS=9, ERR_DIMENSIONS=10, ERR_TRUNCATED=11, ERR_TRAILING=12, ERR_PAYLOAD_CRC=13, ERR_PADDING=14, ERR_BITS=15, ERR_OVERFLOW=16, ERR_PREFIX=17, ERR_RUN=18, ERR_QOI_CODE=19, ERR_IO=20, ERR_NESTED=21, ERR_TAG14_CANONICAL=22`（19 QOI 码在本格式不使用，仅为与 v1 编号表对齐保留；22 为本轮新增：标签 14 转义后的 u<4 非规范）。

解码校验顺序（实现固定）：
1. `stream==nullptr` → `ERR_ARG`；长度 <4 → `ERR_TRUNCATED`；magic≠QNA9 → `ERR_MAGIC`；长度 <20 → `ERR_TRUNCATED`。
2. `header_crc32` 不符 → `ERR_HEADER_CRC`；version≠2 → `ERR_VERSION`；header_bytes≠20 → `ERR_HEADER_BYTES`；layout≠1 → `ERR_LAYOUT`；flags≠0x07 → `ERR_FLAGS`；宽高为 0/超 `kMaxDimension=1<<24` → `ERR_DIMENSIONS`；raw 字节数溢出 → `ERR_DIMENSIONS`。
3. 长度 <32 → `ERR_TRUNCATED`；读尾 `payload_bits`/`payload_crc32`；`payload_bits > UINT64_MAX-7` → `ERR_OVERFLOW`；`20+ceil(payload_bits/8)+12` 与流长不符 → 流长更长 `ERR_TRAILING`、更短 `ERR_TRUNCATED`。
4. `payload_crc32` 不符 → `ERR_PAYLOAD_CRC`；最后一个载荷字节的高位非零 → `ERR_PADDING`。
5. `raw==nullptr` 或容量不足 → `ERR_CAPACITY`（容量查询先返回所需 raw_len）。
6. 载荷解码：位流提前结束 → `ERR_BITS`；首行 UP → `ERR_PREFIX`；UP 内标签 15 → `ERR_NESTED`；RUN count 超行内剩余完整块或行末仍欠 RUN 块 → `ERR_RUN`；一元码 q>255 或 u>255 → `ERR_BITS`；标签 14 转义 u<4 → `ERR_TAG14_CANONICAL`；解码后 `bitsRead≠payload_bits` → `ERR_BITS`。
7. 输入流为 null/长度不足/尾随等任何严格前缀都必须返回非 OK；截断在头 20 B 阶段的流不可能通过 `ERR_TRUNCATED` 分类为其它成功。

**版本互拒（必须双向测试）：**
- 旧 v1 解码器（`alpha9/` 的 `decodeYuva9`）对 v2 流：version=2 → `ERR_VERSION`；对 v1 RGBA 流同理。旧解码器不认识 v2 layout/flags 组合，但 version 检查先于它们，不会进入任何旧语法解析。
- 新 v2 解码器对 v1 YUVA 流（magic QNA9, version=1, layout=1, flags=0x01）：`ERR_VERSION`；对 v1 RGBA 流（version=1, layout=0）同样先 `ERR_VERSION`；即使把 v1 流的 version 改成 2 并重算头 CRC（layout=1,flags=0x01），也必须 `ERR_FLAGS` 拒绝，不会按 v2 flags7 语法解码 v1 载荷。
- 其它旧 magic（`QNRG`/`QNRY`/`QNY8`/`QNY9` 等）→ `ERR_MAGIC`；v2 magic 而 version=1/3 → `ERR_VERSION`；layout=0/2 → `ERR_LAYOUT`；flags ∈ {0,1,3,5,0x06,0x0F,...} → `ERR_FLAGS`。

## 4. 与 YUV9 flags7、旧 QNA9 v1 的逐位对应

- **与 YUV9 flags7 相同：** 每平面首行外 1 bit 整行 COPY；n=1..16 的 GH 块（完整块与短尾均 GH，短尾不使用原始样本）；标签 0..7 定宽 `{0,2,3,4,5,6,7,8}`；Rice k=0..5 标签 8..13；标签 14 截断 Rice（u<4 一元 u+1 位；u≥4 四个 0 后 8 bit u）；zero-RUN 与 4 个零块余数规则；块级 LEFT/UP，UP 判据 `H_U+5<H_L` 严格；嵌套 15 非法、首行 UP 非法；整帧末一次补齐。本 v2 的 Y/U/V 载荷与 YUV9 flags=7 的 Y/U/V 载荷逐位相同（在相同的平面样本上）。
- **与 YUV9 的容器差异：** YUV9 用 `QNY9`/version2/flags=7/32 bit raw_size/全流 CRC；QNA9 v2 用 `QNA9`/version2/layout1/flags=7/header_crc32/尾 payload_bits+payload_crc32，并多一个 A 平面。不要把两者混用：v2 解码器拒绝 `QNY9`（`ERR_MAGIC`），YUV9 解码器同样拒绝 `QNA9`。
- **与旧 QNA9 v1 的载荷差异：** v1 的每平面短尾是原始 8 bit；Rice 用 k=0..6 标签 8..14（标签 14 普通 k=6）；没有 SHORT_TAIL_GH/TAG14 概念；四平面同语法但为旧 flags4 语义。v2 四平面统一为 flags7 语义（短尾 GH、标签 14 截断 Rice、整行 COPY）。v1 的 RGBA32 layout 0 不在 v2 范围（返回 `ERR_VERSION` 或 `ERR_LAYOUT`），RGBA 由独立任务研究。
- **与容器 QNC2（container10，另行设计）的关系：** QNA9 v2 是自包含固定 32 B 开销的实验码流；QNC2 若封装同一载荷，应保留本文件 §2 的逐位语义、四平面顺序与 A 全分辨率，并用独立 magic/version 与本容器互拒。本文不定义 QNC2。

## 5. CLI、文件与复跑

- CLI：`bin/qoi-next-research/build-yuva10/yuva10_tool encode|decode|verify --width W --height H --raw R --stream S --out F [--stats]`（只有 YUVA420P v2；`--layout` 可省略，若给必须为 `yuva420p`）。
- 源码与报告在 `research/qoi-next/yuva10/`；编译物、实际码流、上游流在 ignored 的 `bin/qoi-next-research/build-yuva10/`；原始语料只读引用 `research/qoi-next/alpha9/items_alpha9.tsv` 所列 raw（`build-alpha9/round3_alpha_rebuild`、`build-alpha9/round8_alpha`、`data/round9/alpha`）。不修改 alpha9 与已提交文档。
- 实际码流命名：`streams/<set>/<id>.qna9v2-yuva`；上游 QOY4/QOY3：`streams/upstream/<id>.qoy4`、`.qoy3`。逐项 SHA-256/字节/判定见 [results/comparison.csv](results/comparison.csv) 与 [REPORT.md](REPORT.md)。
- 构建：`bash research/qoi-next/yuva10/build.sh`（WSL g++）；全量复跑：`bash research/qoi-next/yuva10/run_all.sh`。

## 6. 变更记录

- v2（yuva10，本轮）：派生自 QNA9 v1，version=2、layout=1、flags=0x07；四平面统一 YUV9 flags7 语义（短尾 GH 含 n=1..16、标签 14 截断 Rice 替代 k=6 并保留 k=0..5、整行 COPY）；新增 `ERR_TAG14_CANONICAL`；旧 v1 与 v2 双向拒绝。固定 20 B 头 + 12 B 尾不变。
