# QOI Next 第八轮 RGB8 四模式码流格式（实验 v1，QNRG）

本文件是 research/qoi-next/rgb8/ 标量参考实现的位精确格式说明，不是 QOI Next 产品定稿。实现见 [qn_rgb8.hpp](qn_rgb8.hpp)，单元/模糊测试见 [rgb8_test.cpp](rgb8_test.cpp)，实测见 [REPORT.md](REPORT.md) 与 [results/](results/)。

方案对应 review-rate7 的 maskUp：GW8、长 RUN、变化掩码 + QOI 像素码字（含 INDEX/DIFF/LUMA/RGB）、上一行整组 COPY_UP，逐完整 8 像素组按实际位长选最短。完整字节数恒为：

    32 + ceil(payload_bits / 8) 字节 = 20 B 头 + payload 字节 + 12 B 尾

固定开销 32 B 拆为 20 B 头与 12 B 尾；payload_bits 与 PAYLOAD CRC32 在尾，编码器无需回填。

## 1. 字节序、位序与总体布局

- 所有多字节整数字段为小端（u32 LE / u64 LE）。
- 载荷是一段跨所有行、所有组的连续位流，从文件偏移 20 开始；帧末仅补零一次。
- 字节内位序为 LSB-first：载荷位号 j（0 起，按写入顺序）位于 payload[j >> 3] 的第 (j & 7) 位。
- 一个 n bit 字段值 v 的低位到高位依次传输：第 i 个传输位是 (v >> i) & 1，0 <= i < n。字段之间不做字节或行对齐。
- 前缀字符串按传输先后书写（最左位最先传输）：
    - 0 = GW8（先传 1 bit 0）
    - 10 = 长 RUN（先传 1 再传 0；等价于写 2-bit 值 1）
    - 110 = MASK+QOI（先传 1、1、0；等价于写 3-bit 值 3）
    - 111 = COPY_UP（先传 1、1、1；等价于写 3-bit 值 7）
- 帧末若 payload_bits % 8 != 0，最后字节的高位补零到下一字节边界，这些补零位不属于 payload_bits，但属于 CRC 覆盖的 payload 字节。非零补零位报 ERR_PADDING。

## 2. 20 B 头

| 偏移 | 字节 | 字段 | 值/含义 |
|---:|---:|---|---|
| 0 | 4 | magic | 固定 51 4E 52 47，ASCII QNRG |
| 4 | 1 | version | 固定 1 |
| 5 | 1 | layout | 固定 0 = RGB24；其他值 ERR_LAYOUT |
| 6 | 1 | flags | 固定 0x01 = 8 像素四模式 profile；其他值 ERR_FLAGS |
| 7 | 1 | header_bytes | 固定 20；其他值 ERR_HEADER_BYTES |
| 8 | 4 | width | u32 LE，1..16777216 (2^24) |
| 12 | 4 | height | u32 LE，1..16777216 (2^24) |
| 16 | 4 | header_crc32 | 标准 CRC-32/ISO-HDLC，覆盖偏移 0..15 的 16 B 头字段 |

## 3. 12 B 尾

尾紧接在 payload_bytes = ceil(payload_bits / 8) 个载荷字节之后，位于文件末尾；其后不得有任何字节。

| 相对偏移 | 字节 | 字段 | 值/含义 |
|---:|---:|---|---|
| 0 | 8 | payload_bits | u64 LE；有效载荷位数，不含帧末补零 |
| 8 | 4 | payload_crc32 | 标准 CRC-32/ISO-HDLC，覆盖 payload 全部字节（偏移 20 起，共 ceil(payload_bits/8) B，含最后字节的补零位） |

CRC-32 使用标准 CRC-32/ISO-HDLC（与 zlib.crc32 / Python zlib.crc32 相同）：反射多项式 0xEDB88320，init 0xFFFFFFFF，最终异或 0xFFFFFFFF。

解码器校验：magic、头 CRC、version、header_bytes、layout、flags、宽高范围；长度必须精确等于 20 + ceil(payload_bits/8) + 12（小于为截断、大于为尾随）；payload CRC；补零位全零；载荷解码消费位数必须等于 payload_bits。

## 4. 扫描顺序与像素/GW8 变换

- 输入/输出 raw 是行主序 RGB24：raw[(y*width + x)*3 + c]，c=0..2 依次 R,G,B；宽高均为正。一行字节数 row_bytes = width*3。
- 对每一行 y=0..height-1，依次处理 x=0,8,16,... 的完整 8 像素组，共 floor(width/8) 组；然后处理行尾 r=width%8 个原始像素。短尾像素直接写 24 bit/px，无前缀无掩码。
- 每行的 GW8 LEFT 变换域状态 leftR,leftG,leftB 在行首重置为 0；它记录本行“前一个已还原像素”的变换域值 (R-G) mod 256、G、(B-G) mod 256。每个完整像素无论该组采用哪种模式（GW8/RUN/MASK/COPY_UP）还是短尾，还原后都更新这组 left 值；因此后续选择 GW8 的组用紧邻前一像素作为 LEFT 预测。
- QOI 前像素 prev 为 24-bit 值 (R<<16)|(G<<8)|B，初始为黑色 0x000000，跨行保持、跨所有模式和短尾保持。
- QOI 颜色槽 color[64] 初始为空（用 -1 哨兵表示未初始化）。对每个“变化像素”（像素值 != 当前 prev），无论它由哪种模式还原，都执行 slot = (3*R + 5*G + 7*B + 11*255) & 63；color[slot] = 像素值；prev = 像素值。像素值 == prev 的“不变像素”不更新任何槽、prev 保持。该状态更新规则同时适用于 GW8、COPY_UP、RUN、MASK 与短尾还原，保证编码端/解码端与 rgb.ps1 的逐像素状态一致；QOI 下标使用原始 RGB，不是 GW8 变换域值。

## 5. 四个完整组模式

完整组恰好 8 个 RGB 像素。前缀之后所有字段按第 1 节 LSB-first 传输。

### 5.1 GW8（前缀 0）

1. 编码器对组内 k=0..7：
   - vR = (R - G) mod 256，vG = G，vB = (B - G) mod 256；
   - dR = int8((vR - leftR) mod 256)，dG = int8((vG - leftG) mod 256)，dB = int8((vB - leftB) mod 256)；int8 表示按 256 取模解释为 -128..127；
   - ZigZag：u = 2*d（d>=0），或 -2*d - 1（d<0），结果 0..255；d=0 -> 0，-1 -> 1，1 -> 2，-128 -> 255，127 -> 254；
   - 更新 leftR=vR,leftG=vG,leftB=vB。
   记 a、b、c 为三通道 8 个 u 的按位 OR。
2. 位宽函数 W(m)：m=0 -> 0；m=1..3 -> 2；m=4..7 -> 3；m=8..15 -> 4；m=16..31 -> 5；m=32..63 -> 6；m=64..127 -> 7；m=128..255 -> 8。wR=W(a), wG=W(b), wB=W(c)。
3. 写：前缀 0（1 bit）；依次写 3-bit 位宽码 cr,cg,cb（位宽码 0 表示 0 bit 宽；1..7 表示宽度 2..8，即 w = code==0 ? 0 : code+1）；然后对 k=0..7，依次写 uR[k] 的低 wR bit、uG[k] 的低 wG bit、uB[k] 的低 wB bit（三分量按像素交织，每像素 R、G、B 顺序）。w=0 时不写任何位且 8 个 u 都为 0。总位数 = 1 + 9 + 8*(wR+wG+wB)。
4. 解码器读同样布局；对 k=0..7：vR = (leftR + signExtend(uR)) mod 256，vG、vB 同理；R = (vR + vG) mod 256，G = vG，B = (vB + vG) mod 256；更新 left 为 vR,vG,vB；按第 4 节更新 QOI 状态（若像素 != prev）。

### 5.2 长 RUN（前缀 10）

- 前缀位 1,0；随后 8-bit n_minus_1（LSB-first），n = n_minus_1 + 1 取 1..256。
- 表示连续 n 个完整组（8n 个像素）全部等于当前 prev 像素。解码器直接输出 n*8 个 prev 的 RGB，不更新颜色槽，prev 不变。
- 仅允许完整组；不能越过行尾：n 必须不大于当前行尚未处理的完整组数，否则 ERR_RUN。行末强制断开 RUN（下一行即使仍全同也重新开始一个 RUN）。
- 编码器规则：所有 changes==0（组内 8 像素都等于 prev）的完整组强制采用 RUN，不与 GW8/MASK/COPY_UP 比较。连续 RUN 组在行内每 256 组切成一个段（第 0、256、512... 组开新 RUN），在下一个非 RUN 组前、短尾前或行末结束。因此该段位长恒为 10 bit，与 rgb.ps1 的 reps%256==0 计 10 bit 一致。RUN 可出现在首行/行首（初始 prev 为黑色）。
- 一个 RUN 码字覆盖的组计 n 个 flat/run 组；编码器延迟到段结束才写出 10 bit 头+计数，这只是有限 pending 状态（1..256），不回填已输出字节。

### 5.3 MASK + QOI 像素码字（前缀 110）

- 前缀位 1,1,0；随后 8-bit mask（LSB-first），bit k = (mask>>k)&1 对应组内第 k 个像素（k=0 是最左像素）。
- 解码顺序 k=0..7：
    - mask bit=0：直接复制当前 prev 像素，不更新任何颜色槽。
    - mask bit=1：紧接着读取一个 QOI 像素码字（见下），得到像素值；按第 4 节更新 color[slot] 与 prev。合法编码器只在该像素 != 组内编码前的“上一个像素”时置 1。
- QOI 像素码字按原版 QOI 的字节定义，但每个 QOI 字节作为 8-bit 字段按 LSB-first 连续写入位流（不要求与载荷字节边界对齐）；QOI 字节内部仍按原版 MSB 布局解释标签：
    - 先读 8 bit 得到 first byte b0；标签 = b0 >> 6。
    - 00 INDEX：1 字节，slot = b0 & 63；像素 = color[slot]；要求该槽已初始化，否则 ERR_QOI_CODE。编码器只在 color[slot] == 当前像素时发 INDEX，即使该像素也可用 DIFF 表示。
    - 01 DIFF：1 字节，dr=((b0>>4)&3)-2，dg=((b0>>2)&3)-2，db=(b0&3)-2；像素 = prev 各通道 + 对应差值（mod 256）。编码条件：dr,dg,db 都在 -2..1。
    - 10 LUMA：2 字节，b0=0x80 | (dg+32)（dg = (b0&63)-32，范围 -32..31）；b1=((dr-dg+8)<<4)|(db-dg+8)，其中 int8(dr-dg) 与 int8(db-dg) 都在 -8..7；像素 = prev + (dr,dg,db)（每通道 mod 256）。编码条件：dg ∈ [-32,31] 且 wrap8(dr-dg)、wrap8(db-dg) ∈ [-8,7]。
    - 11 RGB：4 字节：b0 必须为 0xFE，随后 3 个 8-bit 字段依次 R,G,B。0xFF（RGBA）以及 0xC0..0xFD 等保留/非法首字节报 ERR_QOI_CODE。
- 编码器选择码字顺序（与 rgb.ps1 的 pxbits 口径一致）：对组内每个变化像素先算 slot；若 color[slot]==v 用 INDEX(1 B)；否则若 DIFF 条件成立用 DIFF(1 B)；否则若 LUMA 条件成立用 LUMA(2 B)；否则用 RGB(4 B)。无论该组最终是否选 MASK，都要按此顺序更新颜色槽与 prev（但 qoi_* 统计只计最终选中 MASK 的码字）。pxbits = 变化像素码字字节数之和 * 8。
- MASK 组总位数 = 3 + 8 + pxbits = 11 + pxbits。

### 5.4 COPY_UP（前缀 111）

- 前缀位 1,1,1，无其他载荷。仅允许完整组，且必须同时满足：
    - y > 0（上一行存在）；
    - width*3 <= 49152（一行不超过历史缓冲预算）；
    - 当前组 24 个原始字节与该组正上方同 x 的上一行 24 字节逐字节相同。
- 解码器把上一行同位置 8 像素的 24 字节直接复制到输出，再对这 8 个像素按 k=0..7 顺序、以当前 prev 为起点执行第 4 节“像素 != prev 才更新槽/prev”的状态更新；同时把行 left 状态更新为本组最后一个还原像素的变换域值。
- 编码器只保留上一行最多 49152 B 的环形/整行历史缓冲（本实现为 49152 B 固定数组，只在 row_bytes<=49152 时在每行结束后复制当前行）。超过预算时完全禁用 COPY_UP，包括首行在内的非法前缀由解码器报 ERR_PREFIX。
- 全组等于 prev 的 changes==0 组不使用 COPY_UP，强制按 5.2 的 RUN 逻辑处理（这样与 rgb.ps1 maskUp 的 upOnly 公式逐 bit 一致）。

## 6. 逐组模式选择与编码状态

对每个完整组先逐像素计算：
- changes：像素 != prev 的数量；
- change mask；GW8 的 a,b,c 与宽度；各变化像素的候选 QOI 码字及 pxbits；
- 同步更新每像素的 GW8 left、QOI prev/color（无论最终模式）。

选择规则（确定性）：
1. changes == 0：强制 RUN（按 5.2 的连续段管理）。
2. changes > 0：
   - 若 equal_up（y>0、row_bytes<=49152、当前 24 B == 上一行同位置 24 B）：写 COPY_UP（3 bit）。
   - 否则 cost_gw = 1 + 9 + 8*(wR+wG+wB) bit；cost_mask = 3 + 8 + pxbits bit。
   - 若 cost_gw <= cost_mask：写 GW8（同长偏好 GW8）。
   - 否则写 MASK+QOI。
3. 行尾短尾 r=width%8 个像素：每个直接写 R 8 bit、G 8 bit、B 8 bit（LSB-first，等价于原始 RGB 字节），共 24*r bit；对每个像素若 != prev 则更新槽/prev。写短尾前先结束 pending RUN；短尾后行结束，left 下一切为 0。r=0 时无短尾。

输入像素直接是原始 RGB24，不改变任何 RGB 样本；解码输出必须与输入逐字节相等。打包位流跨行、跨组连续；最后补零仅在 finish() 一次。

## 7. 单遍、固定内存、无回填的编码/解码实现

参考实现 qn_rgb8.hpp 的 Encoder：
- begin(Sink, width, height)：校验维度并输出 20 B 头（头部 CRC 仅由头部字段计算，立即可写），初始化 64 槽、prev、pending RUN、payload CRC 状态。
- push_row(row, width*3)：每次只接受一行 raw；组内只读取本行指针；QOI/LEFT 状态跨组推进。当 row_bytes<=49152 时在本行全部处理完后把本行复制进 history[49152]；调用者可在 push_row 返回后立即覆盖/释放该行（测试 rgb8_test 的 streaming row overwrite 用 0xAA 毒化后验证流完全相同）。
- finish()：结束最后一个 RUN，若位累加器有剩余写最后补零字节，随后写 12 B 尾（payload_bits 与增量累计的 payload CRC32）。无任何域需要较早字节回填。
- 编码器对象固定大小：x86-64 g++ 下 sizeof(Encoder)=53776 B（其中 history 49152 B、输出暂存 4096 B、QOI 64*int32 + prev + left + 计数/CRC/状态；其余约几百字节）。没有 STL/堆分配；输出通过 Sink 回调流式写，不要求整幅输入或整幅输出缓冲。
- CLI 的 encode 命令从文件逐行 fread 后 push_row，不加载整张 raw。解码 API 需要调用者提供输出 raw 缓冲（容量不足返回 ERR_CAPACITY 和所需字节数，允许先 raw=nullptr 查询），内部固定 49152 B history 按行还原。

## 8. 解码校验与错误码

参考实现 Status（qn_rgb8.hpp）：OK, ERR_ARG, ERR_RAW_SIZE, ERR_CAPACITY, ERR_MAGIC, ERR_HEADER_CRC, ERR_VERSION, ERR_HEADER_BYTES, ERR_LAYOUT, ERR_FLAGS, ERR_DIMENSIONS, ERR_TRUNCATED, ERR_TRAILING, ERR_PAYLOAD_CRC, ERR_PADDING, ERR_BITS, ERR_OVERFLOW, ERR_PREFIX, ERR_RUN, ERR_QOI_CODE, ERR_IO。

- 参数/容量：null 流 ERR_ARG；raw==nullptr 或 raw_cap < 3*width*height 时返回 ERR_CAPACITY，并通过 raw_len 给出所需大小；raw 尺寸/输出不匹配编码端报 ERR_RAW_SIZE/ERR_CAPACITY。
- 头：长度不足 4 -> ERR_TRUNCATED；magic 错 -> ERR_MAGIC；不足 20 -> ERR_TRUNCATED；头 CRC 错 -> ERR_HEADER_CRC；version/header_bytes/layout/flags/维度（0 或 >2^24）分别报对应 ERR_*。头 CRC 不通过时不再信任其他字段。
- 长度/尾随/截断：正常快路径从文件末尾读 12 B 尾，若 20+ceil(bits/8)+12 == stream_len 则先验 payload CRC 与补零、容量，再按 payload_bits 限定位流解码，消费位数不足/超出报 ERR_BITS；CRC 错 ERR_PAYLOAD_CRC，补零非零 ERR_PADDING。若长度关系不满足（可能截断或尾随），回退为按文法定界解码（以文件可用 bit 为上限）找到真实 payload 末尾：真实尾之后还有字节 -> ERR_TRAILING；尾部不完整/位流不足 -> ERR_TRUNCATED；再核对尾中 payload_bits、补零与 payload CRC。任何畸形输入都返回非 OK，不越界写 raw。
- 文法语义：RUN count 超过当前行剩余完整组数 -> ERR_RUN；COPY_UP 在 y==0 或 width*3>49152 -> ERR_PREFIX；QOI 首字节为 RGBA 0xFF/保留 11 标签、或 INDEX 命中未初始化槽 -> ERR_QOI_CODE；位读取超过声明 limit -> ERR_BITS（回退路径映射为 ERR_TRUNCATED）；尾部声明 u64 溢出 -> ERR_OVERFLOW；Sink 写失败 -> ERR_IO。
- 解码器同时累计与编码端相同的模式统计；测试与 105+59 条语料均验证编码/解码统计完全一致。

## 9. 手工可复算样例（十六进制）

### 样例 A：3x1 全短尾（width%8=3）

raw：64 32 0A 65 32 0C 66 33 0C（像素 (100,50,10)、(101,50,12)、(102,51,12)）。

- 无完整组；3 个短尾像素各 24 bit：payload_bits=72，payload_bytes=9，total=41 B。
- payload 即 raw 9 字节：64 32 0A 65 32 0C 66 33 0C。
- 头前 16 B：51 4E 52 47 01 00 01 14 03 00 00 00 01 00 00 00；header_crc32=0x18E1BDC1（字节 C1 BD E1 18）。
- 尾：payload_bits=72 (48 00 00 00 00 00 00 00)；payload_crc32=0xFC979B76（字节 76 9B 97 FC）。
- 完整 41 B：

    514e5247 01000114 03000000 01000000 c1bde118
    64320a65 320c6633 0c
    48000000 00000000 769b97fc

（按字节连写：514e5247 01000114 03000000 01000000 c1bde118 64320a65 320c6633 0c 48000000 00000000 769b97fc。）

### 样例 B：8x1 全黑（一个 10-bit RUN）

raw：24 个 00 字节。初始 prev=黑色 0x000000，所以唯一完整组 changes==0，强制 RUN 1 组。

- 位流：in transmission order 1,0（前缀 10），再接 n-1=0 的 8 bit 00；payload_bits=10，payload_bytes=2；最后字节高 6 位补零。payload 字节 = 01 00。
- total=20+2+12=34 B。
- 头前 16 B：51 4E 52 47 01 00 01 14 08 00 00 00 01 00 00 00；header_crc32=0x458BA197（97 A1 8B 45）。
- 尾：0A 00 00 00 00 00 00 00 | BE 23 C2 58（payload_crc32=0xBE23C258）。
- 完整 34 B：

    514e5247 01000114 08000000 01000000 97a18b45 0100 0a00000000000000 be23c258

样例由 rgb8_cli encode/info/decode 与 rgb8_test 的 manual 测试共同验证。

## 10. 与 review-rate7 估算口径的逐项对应

- 32 B 固定开销 = 20 B 头 + 12 B 尾；总字节 = 32 + ceil(payload_bits/8)。
- GW8 组位数：1（前缀）+ 9（三个 3-bit 位宽码）+ 8*(wR+wG+wB) = val+1，其中 val=9+8*sum，等于 rgb.ps1 gw 的 val 加新 1-bit 前缀。
- 长 RUN：每 1–256 组 10 bit = 2+8；行末断开、连续段每 256 组新 header、全同前像素组强制 RUN，与 reps%256==0 计 10 bit 相同。
- MASK：3+8+pxbits = 11+pxbits；pxbits 使用 rgb.ps1 的 INDEX 优先、DIFF/LUMA/RGB 字节数及逐变化像素槽状态；短尾 r*24 bit 无前缀。
- COPY_UP：满足 y>0、width*3<=49152、整组 8 像素与正上方 24 B 相同才用，位数 3；否则用 min(GW8, MASK)。
- 逐组 min 与同长偏好：GW8 与 MASK 同为最短时选 GW8；符合 min 值，不影响位数；COPY_UP 3 bit 严格最短且仅在更改组考虑。状态更新在模式选择前按所有像素进行，确保跨 GW8/COPY_UP/RUN/短尾后下次 MASK 的 INDEX 命中与 rgb.ps1 一致。

实测（详见 REPORT.md 与 results/summary.json）：主集 105/105 条实际字节 = rgb.csv maskUp，105/105 对 QOI 严格小，总 actual 556,877,414 B / ref 654,652,821 B（省 14.935460%）；round8 新留出集 59/59 条实际字节 = rgb_maskUp，59/59 对 QOI 严格小，总 actual 373,124,116 B / ref 445,288,855 B（省 16.206276%）。实际 payload bits 与独立转写 rgb.ps1 的估算器在 105+59 条上全部逐位相等。

## 11. 文件与复现命令

- 实现：[qn_rgb8.hpp](qn_rgb8.hpp)；测试：[rgb8_test.cpp](rgb8_test.cpp)；CLI：[rgb8_cli.cpp](rgb8_cli.cpp)；语料量测：[rgb8_measure.cpp](rgb8_measure.cpp)；独立估算：[rgb8_ref.cpp](rgb8_ref.cpp)；导出：[rgb8_dump.cpp](rgb8_dump.cpp)；汇总：[summarize.py](summarize.py)、[summarize_round8.py](summarize_round8.py)。
- 构建（WSL bash，g++ 16，-O2 -std=c++17）：bash research/qoi-next/rgb8/build.sh
- 全量主集复跑：bash research/qoi-next/rgb8/run_all.sh（含 O2 与 ASan/UBSan 单测、independent ref、105 measure、对比汇总）。
- 手工 CLI：bin/qoi-next-research/build-rgb8/rgb8_cli encode <width> <height> <raw> <stream.rgb8>；decode <stream.rgb8> <out.raw>；roundtrip <width> <height> <raw> <stream.rgb8>；info <stream.rgb8>。
- 主集实际码流（105 条）在 ignored bin/qoi-next-research/build-rgb8/streams_rgb24/，含 manifest.csv 与 sha256sums.txt；round8 官方逐流 CSV 在 research/qoi-next/rgb8/results/rgb8_round8_holdout_streams.csv（带 stream_sha256）。
