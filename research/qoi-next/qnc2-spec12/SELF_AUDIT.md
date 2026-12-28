# SELF_AUDIT — QNC2 两页规范收口（spec12；spec13 审阅修订）

日期：2026-12-27 初稿（spec12），2026-12-28 第十三轮（spec13）吸收 `review-rate12` 规范修正并重建 PDF。仅写 `research/qoi-next/qnc2-spec12/`；未改旧文档/源码，未 `git add/commit/stage`，未写 ignored build 目录。

## 1. 交付物、实际页数与字数

| 文件 | 作用 | 实测 / SHA-256 |
|---|---|---|
| [QNC2-spec.md](QNC2-spec.md) | 规范性正文（Markdown 源，唯一 normative 源；spec13 已吸收 review-rate12 修正） | 24,962 B；`fc2eb26801a86f54061649e08143aeb600311f454d830c11fce626190aecbf54` |
| [QNC2-spec.pdf](QNC2-spec.pdf) | 正文 A4 打印稿（Chrome headless，由 print HTML 生成） | **2 页**（pypdf `/Pages /Count`；PyMuPDF 逐页文本 7,047/7,041 字符）；758,662 B；`5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec` |
| [QNC2-spec.print.html](QNC2-spec.print.html) | 浏览器打印友好稿（`@page A4`；屏幕预览） | 34,757 B；`be2a5fa77926bf0f698d8676c138c61e4c5a1886fadcc159d1355c253ff546b0` |
| [BUILD_INFO.json](BUILD_INFO.json) | 字数/页数/哈希机器可读记录 | 503 B；`1d37cda174df98d192b35beae23638d968f8b001890a81110be2253fa9639fa8` |
| [WORKED_EXAMPLES.md](WORKED_EXAMPLES.md) | 附录：逐 bit 手算、例 A–E 完整流/结构、位序图、短尾 gap8 向量（不计两页正文；spec13 修正表头竖线与头长记号 L） | 6,378 B；`73a275e1623801cb4cda9bee5f32595fe97ac9101f560335a23c9639fdbea297` |
| [SELF_AUDIT.md](SELF_AUDIT.md) | 本文件（不计两页正文） | 约 30 KB；随审阅更新，不作为输入哈希 |
| [check_examples.py](check_examples.py) / [examples.json](examples.json) | 按规范独立写的最小解码器、例与负向自检 | 20,230 B / 2,636 B（工作树 CRLF，重跑脚本生成；HEAD blob 为 LF 2,545 B）；`d71430cd0f45b4612c8b1a9e13a69453a684c81bd72a88fa916d8324fa25d5ea` / `0ec1f976834ee9491e2eeb8accd9000364644162813bb316dc7b96e6c49c8741`（LF blob `e2731c58…93eaf4`） |
| [crosscheck_ref.py](crosscheck_ref.py) / [crosscheck_results.json](crosscheck_results.json) | 392 条正式 C99 实际编码流 + 5 条行捷径定向流与独立解码器的交叉核对 | `a46592cf70137b7ea2ed3866ca2a489ca6a06d4db6207f946865ec146c2c34d0`（6,313 B） / `5ff5a93634c5deeeced7014eb665e27cf79a3b754ad6aad0d9fb9cede0190f45`（1,877 B） |
| [build_print.py](build_print.py) | Markdown→HTML→PDF 可复跑脚本（需 markdown-it-py、Chrome；spec13 新增表格代码跨度/四公式检查） | 5,879 B；`43388c477fa35e41937f5ec2a666a4b72cbf98cbeda1c68e2ade87aa82c9211e` |

- **实际页数：2 页（A4）**。测量：`QNC2-spec.pdf` 的 PDF `/Pages` 树 `/Count` = 2；用 bundled Python 的 pypdf 复核 `len(PdfReader(...).pages)==2`，每页 MediaBox `594.95996 × 841.91998 pt`（=209.89×297.01 mm）；PyMuPDF 1.28.2 逐页渲染 150 dpi 为 1240×1754 px。
- **实际字数（正文可见文本，HTML 去标签并去空白）**：非空白字符 **12,407**；其中 CJK 字符 **3,500**、ASCII 词元 **2,083**；按常见 Word 口径的词当量（CJK 每字 1 + ASCII 词元）**5,583**。不算 Markdown 标记、HTML/CSS，也不含附录/审计。见 [BUILD_INFO.json](BUILD_INFO.json)。
- **排版取舍（如实）**：为把完整正文压进两页，正文 7.2pt、行高 1.10、页边距 6mm（上下）/7mm（左右）、表格 6.55pt。这是紧凑的技术资料排版；若改用日常 9–10pt 字号，正文会超过两页。完整性未删：规范全部规则都在两页正文；展开示例、附录与审计单列。
- **PDF/HTML 可复现**：`py research/qoi-next/qnc2-spec12/build_print.py --pdf`（本机 Chrome 159 / Skia PDF m159）；HTML 与审阅版逐字节同哈希；PDF 的 CreationDate/ModDate 每次不同（本次 PDF SHA 见上），但两页渲染像素与审阅版逐字节相同（见 §8）。

## 2. 权威来源与哈希（实际读取）

| 来源 | SHA-256 | 角色 |
|---|---|---|
| [review-rate11/qoi_next.h](../../../bin/qoi-next-research/review-rate11/qoi_next.h) | `d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0` | **当前正式 C99 简化头**（798 计行/852 物理行，见 REVIEW/line count）；解码字节语义以它为准 |
| [c99ref12/qoi_next.h](../c99ref12/qoi_next.h) | `d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0` | 与上式同哈希；c99ref12 确认中 |
| [c99ref11/qoi_next.h](../c99ref11/qoi_next.h) | `88eca7a0ac320258e31383dc08b931f3893864e5f28b4c51c17881b6b00342b8` | 前一正式 C99（873 计行）；用于逐函数对照 |
| [review-rate11/REVIEW.md](../../../bin/qoi-next-research/review-rate11/REVIEW.md) | `8c28236d5a39699a8f9d53b1849c80933209d7ae5d541736f2a2c41c23ee4a2a` | 简化说明、预算、显式列两页规范尚需单独验证 |
| [container10/FORMAT.md](../container10/FORMAT.md) | `9000185488efc4e2bb4dbb72160ca2971a52d5f31055bc0f8043b0e4b61b41c5` | QNC2 外封、ULEB、CRC、校验顺序、ROW RUN 包络 |
| [rgba11/FORMAT.md](../rgba11/FORMAT.md) | `4981cce479f18652d62b0cd40a15a5e307ba78513be50c7a94afa167bfff36b8` | RGBA11 候选；其中 `0x24`（b8）成为正式唯一 RGBA |
| [yuva11/FORMAT.md](../yuva11/FORMAT.md) | `0a789ba679181135983e19b06934d375b129444d921bcfebb3bd4dba916ada72` | YUVA 0x15（ROW RUN+gap8）；错误分类确认 |
| [c99ref11/FORMAT.md](../c99ref11/FORMAT.md) | `3ff36c954adcffca9c1d51d1bbc4479f12e1b2e41b5319321dce2bf874274eb0` | 正式核心散文，用于交叉核对；发现漏项见 §5 |
| [rgb8/FORMAT.md](../rgb8/FORMAT.md) | `51b71430fcc1365c4d933d2538a0569ed843c22c9c19ba96bdc3faba126dcb8d` | RGB8 原始位级定义（含 RGB 槽哈希 11·255） |
| [yuv9/FORMAT.md](../yuv9/FORMAT.md) | `d154da048209c03f206618ffc07ac04e087e537e6875a6d87d4beb1a0a266aae` | I420 flags7 的原始定义（短尾 GH、tag14、行 COPY、zero-RUN、UP） |
| [rgba10/FORMAT.md](../rgba10/FORMAT.md) | `65c6ba59946c7635a7427b1b4cbfaf849c79353052c3101f041c1a972ae6a480` | RGBA10 基础（REF17、hint、GW8_4、短尾、COPY_UP） |
| [yuva10/FORMAT.md](../yuva10/FORMAT.md) | `b9719644867b57ba0b94ef5b9392a23620464ffe1b41d38309dcd5dcb8cee041` | YUVA10 四平面几何/旧语法基线 |

实际参考二进制（WSL，仅用于取实际流/尺寸）：`bin/qoi-next-research/review-rate11/build/qnref` SHA-256 `e916c9e9fed0df8169e8157fd4c82fd9144574ddc8dda669636b7d1a44497505`；`rgba11_tool_ref` `04a46a5e529f2e21e906c544c4702fdd24a9cc4421dd1eb786a04e6c81fbb586`。

**裁定优先级：** 字节语法/错误边界以当前正式 C99（`review-rate11` 头，798 计行；`review-rate12` 以 `c99ref12` 同哈希承接为当前四布局参考基线）+ 已确认的 `rgba11`/`yuva11`/`container10` 语义为准；散文与代码冲突时以代码与实际流为准，并在 §5 明列。本文件的“已验证”只指 §3/§8 明列的自验，不冒充独立审阅/复核的结论。

## 3. 实际做过的核验（与未做项）

1. **源交叉阅读（静态，非形式化证明）**：逐条读 `container10`、`rgba11`、`yuva11`、`c99ref11/FORMAT`、`c99ref11/qoi_next.h`、`review-rate11/{REVIEW.md,qoi_next.h}`，并补读 `rgb8/yuv9/rgba10/yuva10 FORMAT` 的基础定义；对 `qn_code/qn_gpix/qn_rgb_put/get/qn_gh_get/qn_gap_get/qn_row_get/qn_yuv_get/qn_yuv_put/parse/decode` 逐项对照。
2. **c99ref12 审阅回执**：2026-12-27 消息确认 `c99ref12/qoi_next.h` 与 `review-rate11/qoi_next.h` 同哈希 D8D2…84F0；其静态复核四项简化（RGB 共用输出循环、GW 线性逆/前缀累加、单写位器、gap8 共用遍历/I420 不估 gap）**未发现相对 c99ref11 的语义差异**；随后通读 `QNC2-spec.md` 全稿，回执**未发现字节语义/解码歧义错误**，并建议 §1 补充 API 校验顺序 3 点（`d/out_pixels` 空指针、`out_format` 校验、`payload_bytes>2^61−1` 上限）——**均已采纳**写入 §1 步骤 1/4/7；其测试仍在进行。这是同伴审阅，不是本文件独立复跑其全量测试。
3. **独立解码器自验（本文件作者所写，不复用 C 源码）**：`check_examples.py` 用标准库实现 ULEB/CRC/BitReader/四种 profile 解码。对例 A–E 与两个附加向量（共 7 个）：实际完整流 hex 与正式 `qnref` 输出逐一相等；独立解码得到 raw、位长与预期相等。见 `examples.json`。
4. **负向/边界自验**（同上脚本，均返回预期错误）：PADDING、CRC、TRAILING、FLAGS（0x04/0x05/0x0D/0x1C/0x2C）、LEGACY、MAGIC、TRUNCATED；I420 首行 tag15+ext1+inner=15 → `ERR_GRAMMAR` 而 inner=0 → `ERR_PREFIX`；YUVA 首行 gap8 pred=1 → `ERR_PREFIX`；合法非最短全零 gap8（`gamma(17)`，p=53）可解；gap8 `u==0` → `ERR_GRAMMAR`；gap8 零段越过块尾 → `ERR_RUN`；tag14 转义 `u<4` → `ERR_GRAMMAR`；INDEX2 未写非 0 槽 → `ERR_GRAMMAR`；RGB INDEX 命中未初始化槽 → `ERR_GRAMMAR`。
5. **392 条实际编码流 + 5 条行捷径定向流交叉**：`crosscheck_ref.py`（WSL）用 `qnref` 编码 4 profile × 14 个小尺寸 × 7 种图案（全零/填充/行重复/渐变/少色/随机/小随机）＝392 条，另加 5 条定向构造（RGB `COPY_UP`、RGBA `COPY_UP`、I420 `COPY_ROW`、YUVA `REPEAT_RUN`、YUVA `CONST_RUN` y0 n=2），原始字节与独立 Python 解码器逐字节比较：**392/392 + 5/5 通过，0 错误**（每 profile 98）。结果在 `crosscheck_results.json`（含 targeted 明细/字节/位长）。这是“我的解码器”对照正式编码器，不是独立 verify12 的审计；它不包含大图/全 119 语料，不能替代 verify12。
6. **两页打印**：见 §1。PDF 文字抽取确认位序图、§6 边界与冻结声明均在页内；`.print.html` 为同源浏览器打印稿。

7. **verify12 只读独立复核**（2026-12-27 消息）：以冻结 873 与 798 两个独立 C 驱动解码 `WORKED_EXAMPLES.md` 的 A–E 及 W=15/H=1 短尾 gap8 向量，**全部 ret=0、raw 全等**；用旧/新规范编码器从对应 raw 重编码均**逐字节等于**所列 hex。其逐项确认 §2 gamma、§3.1 槽哈希/更新优先级、§3.3 码字表、§4 首行 inner15 先 GRAMMAR 再 inner0..14 PREFIX、§5 行包络/gap8/gamma/短尾、§1 校验顺序总体与旧 873/798 代码一致，**未发现解码不确定性或矛盾**。其三处措辞精确化建议（NULL 参数直接 ARG 且不写 d/`*out_pixels`、三指针非空后才清零；RUN token 是 10 bit 覆盖 1..256 组而非每组 10 bit；hint 更新覆盖 RGBA 编码器所有 v≠prev 普通/显式路径）及把 GW8 域值改名 `tv[j]` 的建议**均已采纳**进正文。

**未做（如实）：** 未编译/运行新的 C 实现；未跑全部 119/144/306/357 语料；未独立复跑 c99ref12/verify12 的测试；未验证 `ERR_CAPACITY` 内存失败注入、超宽 65536 实际编码、流式/固定内存 API（非本规范范围）；未做性能/SIMD/CUDA 测试或结论。

## 4. 逐规则审计表（规范位置 ↔ 权威证据 / 自验）

| 规则/条款 | 规范位置 | 权威依据与核验 |
|---|---|---|
| magic `QNC2`；旧 magic `QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT`→LEGACY；其它→MAGIC；`len<4`→TRUNCATED | §1 校验 1 | review C99 L769-774；自验 MAGIC/LEGACY；旧列表含 QNRY（container10 §5.1 少写 QNRY，见 §5） |
| 正式 flags 仅 `0x00/0x01/0x24/0x15`；其余（含 0x04/0x05/0x0D/0x1C/0x2C）→`ERR_FLAGS`；只按完整 flags 查表 | §1 表、flags 段 | review C99 L723-730,776-777；自验 FLAGS；`0x24` 正式收口取 b8，`0x1C/0x2C` 只列实验（§5） |
| flags 位义：LAYOUT bits0..1、ALPHA bit2、SYNTAX bits3..5、bits6..7 保留 | §1 | container10 §2；c99ref11/FORMAT §1；按精确值表判定 |
| raw 布局/字节数：RGB `3WH`；RGBA `4WH`；I420 `WH+2cwch`；YUVA `2WH+2cwch`；A 全分辨率在 V 后；行主序无填充 | §1 表、§3/§4/§5 | review C99 L731-738；rgba10/yuva10 FORMAT；自验原始几何 |
| `W`,`H` 最短 ULEB128，1..3 B，1..65536；末零 ERROR；0 维 DIMENSIONS；超限 LIMIT；raw>0xFFFFFFFF LIMIT | §1 ULEB 段、校验 3-4 | review C99 L747-763；container10 §4；自验（例头 W/H=1,3,8,15,16 等） |
| 头长 `L=5+len(LEB W)+len(LEB H)` = 7..11；无版本字节/长度/位长/头 CRC | §1 图、ULEB/CRC 段 | container10 §1；review C99 L764-785；例 A–E L=7（图高仍记 H） |
| 载荷 LSB-first；字段/像素/块/行/平面不齐；仅整帧末补零；未用高位非零 PADDING | §1 位序表+图、校验 6 | review C99 L98-127（写位）,835-845（读位/补零）；例 E p=69→末字节高 3 位零；自验 PADDING |
| 尾仅 4 B u32LE CRC-32/ISO-HDLC，覆盖 `[0,L+P)`（含补零字节）；无 payload_bits/total_length | §1 CRC 段、校验 6 | review C99 L68-75,810-811,846；例 A–E 尾值独立复算 |
| 解码顺序：magic→flags→ULEB/raw→`out_format`(KEEP/native else ARG)→长度→载荷→P/尾随→补零→CRC→commit；任一 NULL 参数→ARG 且**不写** d/`*out_pixels`；三指针非空后立即清零，后续任何失败保持清零；`len==L+4` 参考返回 LIMIT；`payload_bytes>2^61−1`→LIMIT；成功填 d 与 colorspace=0；多错取先检查 | §1 校验 1,4,7 | review C99 L818-849；c99ref12/verify12 审阅建议已采纳；独立 Python 解码器同序（未实现 C API 部分）；container10 差异见 §5 |
| ZigZag/unzz mod256；`W(m)` 表；GH 定宽 tag 0..7→w{0,2,3,4,5,6,7,8}；3-bit 宽度码 q→0/q+1 | §2 第1段、§3.2 GW8 | review C99 L130-135；rgb8/yuv9 FORMAT；392 流自验 |
| GH tag 0..14：定宽、Rice k=t-8（0..5，q>255 或 u>255→BITS）、tag14 截断（u<4→GRAMMAR）；重建 LEFT/UP；不要求最短 | §2 GH 表/段 | review C99 L454-484；自验 Rice/tag14 负向；392 流 |
| Elias gamma(n)（n≥1）：k 个 0 + n 的 k+1 bit MSB-first；k>16→RUN；EOF→TRUNCATED；位流仍 LSB-first 入字节 | §2 gamma 段 | review C99 L488-513；例 E；392 流 |
| RGB：raw/打包 v、EMPTY=0xFFFFFFFF、prev=0、left 清零、无 hint/tab2；每行短尾不更新 left | §3.1 | review C99 L137-153；rgb8 FORMAT §4；自验例 A |
| RGB `slot(v)=(3R+5G+7B+53)&63`（即 11·255）；RGBA `slot=(3R+5G+7B+11A)&63`；RGBA `rgbkey=(3R+5G+7B)&63`；`bucket=(v*2654435761u)>>24` | §3.1 | review C99 L141-146；rgb8 FORMAT line56；**c99ref11 FORMAT §2 漏 11·255，见 §5 D1** |
| 普通更新：仅 v≠prev，写 color（RGBA 另 tab2）与 prev；显式码字更新：无条件 color[slot(v)],prev=v，RGBA tab2 仅 v≠oldprev；RUN/mask0/same1 不改 | §3.1 | review C99 L154-162,267-272；rgba11 FORMAT §5；自验例 B/D |
| 组前缀：按位 `0`=GW8、`10`=RUN、`110`=MASK、`111`=COPY_UP；仅完整 8 像素组 | §3.2 | review C99 L346-407；392 流；位序图 |
| GW8：RGB 3/RGBA4 个 3-bit 宽度码；像素交织残差；`tv=(left+unzz(u))&255`；R/G/B 域重建；普通更新；头位数 10/13 | §3.2 GW8 | review C99 L130-135,362-366,384-402；rgba10 FORMAT §6.1（勘误 pixel-interleaved）；392 流 |
| RUN：8-bit cm1+1=1..256；`n≤floor(W/8)-x/8` 否则 RUN；输出 n×8 prev；不改 prev/颜色表、组末照常更新 left、不跨行/短尾 | §3.2 RUN | review C99 L367-370；rgba10 FORMAT §6.2；392 流 |
| MASK：8-bit mask bit k=最左第 k 像素；bit1 读 QOI 码字并显式更新，bit0 输出 prev（不改 prev/颜色表） | §3.2 MASK | review C99 L371-372,395-401；rgba10 FORMAT §6.3；392 流 |
| COPY_UP：仅 y>0 且 RGB 3W≤49152（W≤16384）/RGBA 4W≤49152（W≤12288），否则 PREFIX；复制上行 8 像素后逐个普通更新；组末 left 重算 | §3.2 COPY_UP | review C99 L373-375,435-441；rgb8/rgba10 FORMAT；静态核对（392 小流不保证覆盖每种模式） |
| 短尾：r=W%8；RGB 每像素 R,G,B 三个 8-bit 字段+普通更新；RGBA 每像素 1bit same（1=prev 不改；0=码字+显式更新）；不用前缀/mask/RUN；不更新 left | §3.2 短尾 | review C99 L376-382,452-470；rgba10 FORMAT §6.5；自验例 B/D（W=1/3） |
| QOI 码字表：INDEX 8、DIFF 8、LUMA 16（A 不变）、REF17 17（RGBA only）、INDEX2 12（RGBA 0x24 only）、FE RGB literal 32、FF RGBA literal 40；RGB 非法 C0..FD/FF，RGBA 非法 F0..FD | §3.3 | review C99 L214-272；rgba11 FORMAT §4；自验例 B/D/literal、INDEX2 负向；392 流 |
| INDEX 的 RGB EMPTY 检查；RGBA color 初值0合法；REF17 slot 可指向未写零槽（RGB=0），新 A 来自流；INDEX2 `idx==bucket(tab2[idx])`，未写非 0 槽拒绝，槽0/v=0 合法；写回幂等 | §3.3 表/段 | review C99 L241-264；rgba11 FORMAT §4.1；自验例 D、INDEX2 未写槽 GRAMMAR |
| RGBA 码字优先级（编码器）：INDEX8 最先；A 变时旧 hint→REF17/否则 RGBA literal；A 不变时 DIFF/LUMA/RGB；第二表命中仅 `old_bits>12` 才以 12-bit INDEX2 替换；先查后写 | §3.3/§3.4 | review C99 L164-212；rgba11 FORMAT §6；静态核对；例 D 经 qnref/rgba11_tool_ref 实际流 |
| RGBA hint 仅编码器，初值 0；所有 v≠prev 的普通/显式提交路径（GW8、COPY_UP、MASK 变化像素、短尾）都写 `hint[rgbkey]=slot(v)`；decoder 从不读/写 hint | §3.1/§3.4 尾 | review C99 L154-162,202-206；rgba10/11 FORMAT §5；verify12 审阅确认 |
| 组模式选择（E）：changes==0→挂起 RUN（每个 RUN token 10 bit=2-bit 前缀10+8-bit cm1，覆盖1..256完整组；pending 不写其它位）；否则 flush；equal_up→COPY_UP；否则 cg≤cm→GW8（平手 GW8），否则 MASK；cg=13/10+8Σw，cm=11+pxbits；w=W(OR residuals)；行末 flush RUN 再短尾；finish pad+CRC | §3.4 | review C99 L279-344；verify12 审阅确认；rgba10 FORMAT §7；静态核对 |
| I420：Y,U,V 顺序、独立重置、无 alpha、无 ROW RUN/gap8；每平面 n=min(16,pw−x)，短尾也 GH 无 raw 短尾 | §4 首段 | review C99 L678-718（np=3,rowrun=0）；yuv9 FORMAT；392 流 |
| I420 行：y=0 无行位直接块；y>0 1 bit（1=COPY_ROW 复制上行 pw 字节不读块；0=CODED_ROW） | §4 行规则 | review C99 L688-692；yuv9/yuva10 FORMAT；静态核对/392 流 |
| I420 块：tag0..14 LEFT GH；tag15 ext0 zero-RUN（仅 n=16，c≤(pw−x)/16，否则 RUN；填 c×16 个左值，越短尾/行拒绝）；ext1→读 inner；inner15→GRAMMAR；inner0..14+y0→PREFIX；y>0 UP GH | §4 块 1-2 | review C99 L604-639；自验首行 inner 顺序（独立解码器）；392 流 |
| I420 UP 前缀/代价：tag15+ext1+inner GH =5+H_n；编码仅 `H_U+5<H_L` 严格；y0 只 LEFT；首行直接 tag0..14 LEFT 合法；完整全零 LEFT 块 RUN 优先 | §4 E | review C99 L562-585；yuv9 FORMAT §2.4；静态核对 |
| I420 zero-RUN flush（E）：每 256 块 token `1111 0`+255，余 r≥4 一个 token(r−1)，r1..3 独立 0000；完整全零 LEFT 才累计，不跨行/短尾 | §4 E | review C99 L553-561,586-603；yuv9 FORMAT §2.2/§2.5；静态核对 |
| GH 最小候选（E）：定宽 W(OR u)、Rice k0..5、tag14；平手先定宽→小 k→tag14；H_n=4+min；短尾用同一 n | §4 E、§5 E | review C99 L411-432；yuv9/yuva11 FORMAT；静态核对 |
| YUVA：Y,U,V,A 顺序；Y/A=W×H，U/V=cw×ch；A straight 全分辨率最后；每平面独立重置；整帧末只补零一次 | §1 表、§5 首段 | review C99 L647-718（np=4,rowrun=1）；yuva11 FORMAT §1.2；392 流 |
| YUVA 行包络：`0`=CODED_ROW；`10`=REPEAT_RUN（仅 y>0，否则先 PREFIX；gamma(n)，1≤n≤ph−y 否则 RUN）；`11`=CONST_RUN（任意 y；8-bit v 后 gamma(n)，n 范围同理）；run 不跨平面；above 为先前已解码行（含 run 内容） | §5 表/段 | review C99 L678-717；yuva11 FORMAT §2；例 E（CONST）+392 流；短行/重复行自验 |
| YUVA CODED_ROW：tag0..14 LEFT GH；tag15 ext0 zero-RUN 同 I420；ext1 inner0..14 legacy UP（y0→PREFIX）；inner15→gap8（非嵌套错误），再读 pred（y0 仍必须存在，为 0；为1→PREFIX） | §5 块 | review C99 L604-639；yuva11 FORMAT §3.1/§4.2；例 E、首行负向、392 流 |
| gap8 头 10 bit：`1111 1 1111 pred`；LEFT pv=x==0?0:cur[x−1]，块内上一重建样本；UP above[x+i]；g=gamma−1；g=0 合法；g>n−i→RUN；g 个零残差按预测器输出；读 8-bit u：u==0→GRAMMAR；d=unzz(u)，cur=(pred+d)&255；i==n 结束；非零结尾无终止符；零结尾只写 gamma | §5 gap8 体 | review C99 L530-552；yuva11 FORMAT §3.2；例 E；自验 u0/越界/非最短；392 流 |
| gap8 合法非最短（如全零 LEFT 用 gamma(n+1)）可解；不强制最小码长；tag14/Rice 边界同 §2；tag15 不可作 GH body（在 I420 inner15 先 GRAMMAR；在 YUVA inner15 是 gap8） | §2/§4/§5 | review C99 L454-484,625-633；自验全零 gap8（p=53）；负向 |
| YUVA 编码器（E）：CONST 优先于 REPEAT；相邻同类合并（CONST 同 v）；否则 CODED；先处理完整全零 LEFT RUN；其余块含所有短尾比较 `H_old=min(H_L,H_U)`；gap8 仅严格更短，pred 取 G_L≤G_U 时 LEFT；旧 UP 仅 H_U<H_L；y0 pred=0 只比 LEFT；平面末 flush | §5 E | review C99 L562-603,641-676；yuva11 FORMAT §3.4；**短尾 gap8 可胜：反例见 §5 D3**；其余静态核对 |
| 帧末补齐/尾随/CRC 路径覆盖四 profile；任何语法/结构错误必须先报错；非最短合法流必须接受 | §1 校验、§6 边界摘要 | review C99 L835-849；rgba11/yuva11 FORMAT；自验负向+合法非最短 |
| 位序图与最小手算示例 A–E；附加 RGBA literal、短尾 gap8 向量；全部 qnref 对账 | §1 图、§6；附录 | 自验 `examples.json`/`crosscheck_results.json`；手算 E/D 见附录 |
| 非正式/未实现：0x04/0x05/0x0D/0x1C/0x2C；4:4:4/4:2:2/NV12/packed/hybrid 未定义；Alpha 最终未冻结；无性能结论 | §1、§6 | 用户第十二轮边界；c99ref11/FORMAT §7；rgba11/yuva11 FORMAT 状态段 |

## 5. 源文档差异、歧义及处理（关键审计结果）

以下均未改来源文件；规范按代码/实际流裁定并在此登记。

### D1. `c99ref11/FORMAT.md` §2 的 RGB 槽哈希漏了 `11·255`
- 散文（line 21）写 `rgbkey=(3R+5G+7B)&63，k=rgbkey`。实际当前 C99 `qn_slot(v,ch)`（review C99 L144-146）对 RGB 传 `a=255`，调用 `qn_hash(r,g,b,255)` → `(3R+5G+7B+11·255)&63 = (3R+5G+7B+53)&63`；`rgb8/FORMAT.md` line 56 也明确含 `11*255`。
- 处理：规范 §3.1 写正确公式，并注明 RGB 无 hint；c99ref12 于 2026-12-27 消息确认“哈希规则与代码一致…c99ref11/FORMAT §2 确实漏了 11·255=53，应在勘误中列为 RGB 槽位规则”，并已在其 `c99ref12/FORMAT.md` 更正为 `+11·255=+53`（RGBA hint 仍无 A 项）。该错误会影响 RGB INDEX/DIFF 等所有 color[slot(v)] 写入及 INDEX 命中，第三方若照旧散文实现会错。

### D2. `rgba11/FORMAT.md` §8 v3 的 raw 十六进制笔误（0x65 vs 0x41）
- 散文写 W=3,H=1 raw `(00 00 00 01),(00 00 00 65),(00 00 00 01)`，并给 18 B 流 `514e433224030180055816c43d01a7773d86`、`payload_bits=49`、`qoi_ref17=2,qoi_index2=1`。
- 实际用正式 `qnref encode rgba 3 1` 与 `rgba11_tool_ref encode --profile b8` 对第二像素 `A=0x41`（十进制 65）都得到上述 18 B/49 bit 流和 `qoi_index2=1,qoi_index=0,qoi_ref17=2`；同一工具对散文所写 `A=0x65`（十进制 101）得到 **17 B** `514e4332240301800558566601db2c0b22`，`payload_bits=45,qoi_ref17=2,qoi_index=1,qoi_index2=0`（旧 INDEX 命中 `color[11]`）。
- 原因：`qoi_slot(0,0,0,0x41)=11` 覆盖 `color[11]` 的 v1，才使第三像素改走 12-bit INDEX2；A=0x65 时 `qoi_slot=11·101&63=23`，`color[11]` 仍为 v1，旧 INDEX 8 bit 命中。故 hex/统计与 `A=0x41` 完全自洽；0x65 只是 raw 笔误/呈现错误。规范例 D 用 **A=0x41**；独立解码逐字节回环。
- 附：rgba11/FORMAT §8 的 v1（0x24：`514e4332240101000090dc590e`，p=9）与 v2（`514e4332240101fe0304060800a25a58bf`，p=41）经 qnref 实际编码也与规范/自验一致。

### D3. `yuva11/FORMAT.md` §3.2（line 129）括注“gap8 候选对短尾不可能更短”不成立
- 反例（形式为规范编码器实际输出，非仅估算）：`layoutflags=0x15`, W=15,H=1，raw = Y `[0×14,128]` + U 8×00 + V 8×00 + A 15×00（46 B）。Y 短尾 LEFT 残差 uL=`[0×14,255]`（最后一个样本 128 相对 prev=0：d=(int8_t)128=−128→u=255）。
- 旧最佳 GH：tag14 代价 `4 + 14·1 + 12 = 30` bit（定宽 w=8 为 `4+120=124`，Rice 更差）；gap8 代价 `10 + gamma(15)(=7) + 8 = 25` bit，严格更短，故规范编码器选 gap8。
- 实际 `qnref encode yuva 15 1` 输出 **19 B** `514e4332150f01fec3ff0f70800304407fdd7c`，`p=59`；载荷首块：Y CODED_ROW `0` + `1111`(tag15)+`1`(ext=1)+`1111`(inner=15)+`0`(pred=LEFT) + gamma(15)+`ff`；独立解码 raw 逐字节通过。`check_examples.py` 的 `YUVA420P_15x1_shorttail_gap8` 向量与 `examples.json` 保存该流。
- 处理：规范 §5 E 明确**所有短尾（n=1..15）都与 gap8 比较**；没有沿用该括注。旧 FORMAT 的“短尾左全零通常 GH tag0”仍真（全零 n=15: GH tag0=4 bit < gap8），但一般短尾 gap8 可比 GH 短。

### D4. 历史容器文档与当前正式 C99 的边界差异（均以当前 C99 为准并明确写出）
| 项 | 旧文档/来源 | 当前正式 C99 / 规范采用 |
|---|---|---|
| 正式 profile 集合 | container10 §2 把 0x04/0x05/0x0D 列作 QNC2 合法表；rgba11 把 0x1C/0x24/0x2C 称候选；yuva11 §1.1 提到旧 prototype 对 0x00/0x01/0x04 返回 UNSUPPORTED | 当前正式核心只接受 **0x00/0x01/0x24/0x15**；0x04/0x05/0x0D/0x1C/0x2C 在本规范显式非正式，正式 C99 返回 ERR_FLAGS；0x1C/0x2C 的 b6/b10 不写入正式语法 |
| 对非正式 flags 错误码 | container10 §5.1 步骤2 允许合法但未实现 profile 返回 ERR_UNSUPPORTED | 完整正式 C99 对四值外一律 `ERR_FLAGS`；`ERR_UNSUPPORTED` 保留给只实现部分正式 profile 的实现（规范 §1 明示） |
| 旧 magic 列表 | container10 §5.1 列表为 QNC1/QNRG/QNY8/QNY9/QNA9/QNXT（无 QNRY） | review C99 L722 有 7 个：QNC1,QNRG,QNRY,QNY8,QNY9,QNA9,QNXT；规范采用 7 个，自验 LEGACY |
| 零载荷字节（len==L+4） | container10 §5.1 按步骤4解析→不足 TRUNCATED 的表述 | review C99 L830-831 在解析前 `payload_bytes==0` 返回 `ERR_LIMIT`；规范 §1 步骤4 按此写（无合法帧为 0 bit），并在此登记分类差异；两者都非 OK |
| 旧 profile 的 YUVA/行 COPY 语义等 | container10 §3 用 YUVA10 baseline；yuva11 说明 0x0D/0x05 旧路径对新 YUVA 原型仍可解 | 这些非正式 profile 不进入本文正式解码范围；正式只 0x01 flags7 与 0x15 ROW RUN+gap8；旧流不静默猜解 |
| 行数预算 | c99ref11/FORMAT §7 为 873 计行；review-rate11/REVIEW 实测简化为 798 计行，c99ref12 采用 D8D2 头 | 行数/内存预算只是工程约束，不属于字节格式；本规范不写行数作为格式要求 |

### D5. 其它核对但未发现矛盾的点
- `rgba11/FORMAT.md` §4/§5/§6 的 REF17、INDEX2、hint 更新、GW8 plain update、COPY_UP 预算（W≤12288）与 review C99 L164-272、L294-326 一致（除 D2 示例笔误外）。
- `yuva10/FORMAT.md` 的 `flags7` 旧语法与 `yuv9/FORMAT.md` 的标签/短尾/Rice/zero-RUN/UP 规则，与当前 C99 的 I420 0x01 一致；YUVA 0x15 只增加行包络与 gap8，旧 GH 定义不放宽。
- `rgba11/FORMAT.md` 的 b6/b10 不同 INDEX2 位宽只属于非正式实验；正式 0x24 的 INDEX2 固定 12 bit；规范未泛化 b。
- 未发现 `container10` 的 ULEB/CRC/长度/补零/最终提交语义与当前 C99 有字节级冲突；D4 的差别只在错误码优先级/历史 profile 集合/文档状态。

## 6. 未决、歧义与限制

1. **验证状态**：本稿为 spec12 自查，并在 spec13 吸收 `review-rate12` 的规范/构建修正（表格竖线、L/H 消歧、RUN 组末 left、完整最小流示例、HTML 公式检查；无字节语义变化，§3.4/§4/§5 逐字未动）与附录 L 记号/表头修正；`c99ref12` 已确认同哈希、静态四项简化未发现语义差异，并已通读草稿回执未发现字节语义/解码歧义错误，其 §1 API 顺序三点建议已采纳；`verify12` 已只读独立复核：873/798 两个 C 驱动解码 A–E 与短尾 gap8 向量、全部 raw 全等，旧/新编码器重编码逐字节等于所列 hex，未发现解码不确定性或矛盾，其三处措辞建议已采纳。两位审阅者的结论均针对本目录草稿；最终 PDF/哈希与 spec13 成品复核见 §1、§8 与 [REVIEW_COMPARISON.md](REVIEW_COMPARISON.md)。
2. **错误码只在单故障下完全确定**：规范采用正式 C99 顺序；多故障流（例如语法坏+CRC 也坏）按先检查项分类，可能与其他实现不同但仍非 OK。`len==L+4` 的 LIMIT 属于参考实现细节（所有合法帧至少 1 bit）；只要求拒绝也可接受（强实现的错误码可按参考）。
3. **部分实现**：只实现四 profile 子集时可返回 `ERR_UNSUPPORTED`（规范 §1 已注明），完整正式核心不返回它；不得将 `ERR_UNSUPPORTED` 当成功。
4. **API 层不在两页范围**：整图接口的参数/内存策略/容量、C++14 流式、固定历史/workspace、增量 CRC 与提交语义属于工程层（C++14）与后续文档；本规范只规定流字节语法与容器校验；不将它写成本轮 C99 已实现的能力。
5. **未冻结/未实现**：最终 Alpha 载荷未产品冻结；4:4:4/4:2:2/NV12/packed/hybrid 未定义/未实现；SIMD/CUDA/性能未做；不声称与 QOI/QOY 的码率/速度结论。
6. **验收范围**：本文独立解码器只覆盖小尺寸/示例/负向与 392 条 qnref 小流；未跑全量 119/144/306/357 指标或真实大图；不能替代 verify12 的全量审计。
7. **排版**：为满足“两页级”，正文是紧凑小字号；若按普通可读字号打印会超过 2 页，但没有任何解码规则只存在于附录——规范性规则全在 QNC2-spec.md 正文；附录只是示例展开与位序速查。

## 7. 复跑命令

```pwsh
# 例/负向自检（生成 examples.json）
py research/qoi-next/qnc2-spec12/check_examples.py
# 重新生成 HTML/PDF 并写 BUILD_INFO.json（需要 markdown-it-py 与 Chrome）
py research/qoi-next/qnc2-spec12/build_print.py --pdf
# 392 条正式 C99 实际编码流交叉（WSL；使用既有 ignored build 中的 qnref，只读）
wsl.exe -e python3 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc2-spec12/crosscheck_ref.py
# 成品 PDF 文字抽取（核对四条公式；Git 自带 xpdf pdftotext）
pdftotext -enc UTF-8 -layout research/qoi-next/qnc2-spec12/QNC2-spec.pdf check.txt
# PDF 页数（bundled Python 有 pypdf；页码/字数在 BUILD_INFO.json）
& 'E:\Git\dsh-gui-home\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe' -c "from pypdf import PdfReader; print(len(PdfReader(r'research/qoi-next/qnc2-spec12/QNC2-spec.pdf').pages))"
```

## 8. spec13：review-rate12 规范修正吸收与成品复核（2026-12-28）

**输入与对照。** 用户审阅/实验目录 `bin/qoi-next-research/review-rate12/`（ignored）。`spec.patch` 对当前 tracked 的 `git apply --check` 通过，仅触及 `QNC2-spec.md` 与 `build_print.py`；应用后两文件字节与审阅目录同名文件完全一致（`QNC2-spec.md` `fc2eb268…bf54`、`build_print.py` `43388c47…211e`），即审阅目录相对 tracked 的差异恰为该 patch。审阅目录 PDF 实测 SHA-256 `08d1fc9bf05f50a2f4b261061ac39e0e62e717d1699c8012d2c8c2f2547916a9`，与 `REVIEW.md` 声明一致；审阅目录 HTML `be2a5fa7…46b0`、MD `fc2eb268…bf54`。逐项对照见 [REVIEW_COMPARISON.md](REVIEW_COMPARISON.md)。

**原稿问题（HEAD 20f0cec 的 PDF `e6168931…a16a` 实测）**：`pdftotext -layout` 抽取中 Rice 行止于 `u=(q<<k)`、REF17 行止于 `slot=(b0&31)`、INDEX2 行止于 `idx=(b0&15)`；`|low`、`|(hi<<5)`、`|(hi<<4)`、`idx==bucket(v)` 以及 `u>255`、`tab2[idx]` 的校验说明均不在旧 PDF 中。源 Markdown 原本完整，是未转义 `|` 在表格中分列导致代码跨度被截断。patch 用 `\|` 转义修复，并在构建器加入检查：任一 `<tr>` 残留反引号即报错；渲染纯文本必须含 `u=(q<<k)|low`、`slot=(b0&31)|(hi<<5)`、`idx=(b0&15)|(hi<<4)`、`idx==bucket(v)`。以 HEAD 版 Markdown 作为负向用例调用 `visible_stats` 实际抛出 `Broken table code span`；修订后通过。

**patch 改动分类。** 仅澄清既有 C99 行为、不改字节规则：三处转义；头长记 `L`、图高仍 `H`（偏移图、头长公式、CRC 段、校验步骤 4–6、§6）；RUN 组末照常更新 `left`；MASK bit=0 不改 `prev`/颜色表；LEFT 预测 `pred=prev`；§6 新增 RGB24 8×1 全黑完整流 `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E`（zlib 复算 CRC、解码得 24×00、`p=10/T=13`，与既有 `examples.json` 的 `RGB24_8x1_black_RUN` 及 `check_examples.py` 输出一致）。纯措辞：`W` 后“紧接 H”、头内不另存字段、gamma 示例去掉“=第一个示例的收尾”注记。未改 §3.4（798 编码优先级）、§4、§5；脚本比对 `### 3.4` 至 `## 4.`、`## 4.` 至 `## 6.` 与 HEAD 逐字相同。附录同步把头部长度记号 H→L（`L=7`、`L+P+4=20`、表头 `L（B）`），并转义表头代码跨度内的 `magic|flags|W|H|payload|CRC` 竖线，修复该附录表格被拆成 9 列的问题；示例 hex/CRC 未动。

**成品（重建后）**：MD 24,962 B `fc2eb268…bf54`；HTML 34,757 B `be2a5fa7…46b0`（两者与审阅版逐字节相同）；PDF 758,662 B `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec`，2 页（pypdf `len(pages)==2`、`/Pages /Count`=2、PyMuPDF pages=2），每页 594.95996×841.91998 pt（209.89×297.01 mm，A4）；Metadata：Title UTF-16BE“QNC2 v1 规范：四个正式 profile”，Creator `HeadlessChrome/159.0.0.0`，Producer `Skia/PDF m159`，CreationDate/ModDate `D:20261227202118+00'00'`。与审阅版仅时间戳不同：两页 150 dpi 渲染 PNG 的 SHA-256 分别 `a42583c1…592e`、`9a4807f2…6323`，与审阅版逐字节相同；`pdftotext -layout` 全文 15,610 字符与审阅版完全相同，PyMuPDF 逐页文本 7,047/7,041 字符也相同。`pdftoppm` 本机未安装（Git 仅带 xpdf 的 `pdftotext`），改用 PyMuPDF 1.28.2 逐页渲染；这是工具差异，不影响成品内容。

**PDF 文字/版面核对（成品）**：页 1 §2 Rice 行含 `u=(q<<k)|low`、`u>255→ERR_BITS`、`q>255→ERR_BITS`；页 2 §3.3 REF17 行含“读 1-bit hi，再读 8-bit 新 A”、`slot=(b0&31)|(hi<<5)`、`v=(color[slot].RGB, A)`、R/G/B 取自 slot 且 A 用新值；INDEX2 行含“读 4-bit hi”、`idx=(b0&15)|(hi<<4)`、`v=tab2[idx]`、`idx==bucket(v)` 否则 ERR_GRAMMAR、未写非 0 槽被拒；§6 完整流在页 2。人工逐页查看 150 dpi 渲染图，表格列完整、无截断/溢出，仍两页。scope 内 Markdown（QNC2-spec、WORKED_EXAMPLES、SELF_AUDIT、REPORT）经 markdown-it 渲染复核：无残留反引号行、各表列数一致、三处公式与 `L = 5 + len(LEB W)` 在 HTML 文本中完整。

**自验重跑**：`check_examples.py` 全部通过（7 向量 + 负向/边界），`examples.json` 内容未变（Windows 重跑把工作树换行写为 CRLF，`git diff` 为空）；`crosscheck_ref.py`（WSL，review-rate11 `qnref`）392/392 + 5/5 通过，`crosscheck_results.json` 与 HEAD 字节一致。

**verify13 独立复核（2026-12-28 回执，通过）**：独立复核确认成品 PDF sha `5833859e…6bec`、2 页、每页 594.96×841.92 pt；PyPDF 抽取确认 Rice `u=(q<<k)|low`/`u>255`/`ERR_BITS`、REF17 `slot` 与 `(color[slot].RGB, A)`、INDEX2 hi/idx/bucket/`bucket(0)=0≠idx`、头长 L、RUN 组末 left、49152 均在；QNC2-spec.md 的 198 个行内 code span 全部可在 PDF 文本找到；用 LibreOffice 独立渲染两页无缺字/截断（与本次 MuPDF 渲染互为交叉）；`BUILD_INFO.json` 三哈希一致。另以其独立工具用原版 798 解码 `examples.json` 7/7；自写规范 RGB/RGBA 解码器通过 5 个样例（payload_bits 一致）与 15 条实际 RGBA 流；CRC/补零/flags 负向拒绝。**未发现需修改点**。未运行新的 C 编译/全量语料/性能测试。

**残余风险**：(1) PDF 字节不可逐位复现（Chrome 写入 CreationDate/ModDate；本次与审阅版 SHA 不同，但渲染像素与抽取文本相同）；(2) `pdftotext -layout` 对长表格单元格有换行/空格重排，公式子串需去空白后匹配，排版等价性以渲染图核对；(3) `Title` 为 UTF-16BE 十六进制串，个别旧工具（含 PyMuPDF 1.28.2 元数据接口）显示乱码，不影响页面文本；(4) 规范标题仍为“第十二轮收口草案”（沿审阅版未改，改标题会改变 MD/HTML SHA，是否改由 lead/用户决定）；(5) 未新增布局/flags/解码操作码；Alpha 仍候选。

最终状态：**spec12 文档产物与自审已完成；c99ref12 与 verify12 的审阅意见均已采纳（无剩余语义/解码分歧）；spec13 已吸收 review-rate12 的规范/构建修正并重建两页 PDF，成品复核见 §8；未修改旧文档/代码；未 stage/commit。**
