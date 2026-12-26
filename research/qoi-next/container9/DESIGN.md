# QNC1 统一容器与流式解码设计（第九轮草案，未冻结）

本文件是第九轮 `container9` 工作流（task-46）提出的统一容器 **QNC1 v1** 规范草案，配套可运行原型见 [qnc_container.hpp](qnc_container.hpp)、[qnc_legacy.hpp](qnc_legacy.hpp)、[qnc_stream.hpp](qnc_stream.hpp)，实测见 [REPORT.md](REPORT.md)。它不修改任何既有实验码流：QNRG、QNY8、QNY9、QNA9 仍按其各自 FORMAT 有效；统一解码器拒绝旧 magic，迁移必须走显式适配器。

## 1. 旧容器差异审计

| 项目 | QNRG v1（RGB24） | QNY8 v1（I420） | QNY9 v2（I420） | QNA9 v1（RGBA32 / YUVA420P） |
|---|---|---|---|---|
| magic | `QNRG` 51 4E 52 47 | `QNY8` 51 4E 59 38 | `QNY9` 51 4E 59 39 | `QNA9` 51 4E 41 39 |
| 版本/布局 | v1；layout 0=RGB24 | v1；layout 0=I420 | v2；layout 0=I420 | v1；layout 0=RGBA32, 1=YUVA420P |
| flags 位置/含义 | byte6=0x01（8 像素四模式） | byte6=0（固定） | byte6 bit0 短尾 GH、bit1 标签 14 截断 Rice、bit2 整行 COPY | byte6=0x01 固定 ALPHA |
| 头保留字段 | byte7=header_bytes=20 | byte7=reserved=0 | byte7=reserved=0 | byte7=header_bytes=20 |
| byte16..19 | header_crc32（覆盖头 0..15） | raw_size u32（w·h+2·cw·ch） | raw_size u32 | header_crc32（覆盖头 0..15） |
| 尾 12 B | u64 payload_bits + u32 payload_crc32 | u32 payload_bits + u32 total_bytes + u32 crc32 | 同 QNY8 | u64 payload_bits + u32 payload_crc32 |
| CRC 覆盖 | 仅 payload 整字节（含补零位） | `[0,total-4)`：头+载荷+尾前 8 B | 同 QNY8 | 仅 payload 整字节 |
| CRC 算法 | CRC-32/ISO-HDLC | 同左 | 同左 | 同左 |
| 载荷位序 | LSB-first，帧末补零 | LSB-first，帧末补零 | LSB-first，帧末补零 | LSB-first，帧末补零 |
| 长度关系 | 32+ceil(bits/8) | 32+ceil(bits/8) | 同 QNY8 | 32+ceil(bits/8) |
| alpha | 无 | 无 | 无 | 有；RGBA 每像素第 4 字节；YUVA 的 A 为 V 后全分辨率平面 |
| 短尾 | 行尾 <8 像素原始 24 bit/px | 行尾 <16 样本原始 8 bit/样本 | 开启 bit0 后 <16 样本按 n 样本 GH 块 | RGBA 行尾 1 bit same + QOI RGBA 码字（最终 FORMAT）；YUVA 行尾原始 8 bit/样本 |
| 历史/整行 | COPY_UP 49152 B 固定历史，w·3>49152 禁用 | 左+上残差；无整行 COPY | bit2 开启后每平面 y>0 每行 1 bit COPY_ROW | RGBA COPY_UP 32 B；YUVA 每平面每行 1 bit COPY_ROW |
| 编码器工作内存 | 固定 53,776 B（含 49,152 B 历史） | 堆 3 次：65,536+2w B（64 KiB 输出+两行） | 同 QNY8 | RGBA 固定/动态未在本轮测；YUVA 同为两行+64 KiB |
| 解码输出 | 调用方整幅 3wh 缓冲 | ByteSink 逐行（当前 API） | 同 QNY8 | 调用方整幅 3wh/4wh 缓冲 |
| 错误命名 | `ERR_*` 大写下划线 | 小写 `bad_magic`/`crc_mismatch` 等 | 继承 QNY8 + `noncanonical_tag14` | 继承 QNRG + `ERR_NESTED` |

由此产生的统一需求：同一套 magic/version/layout；固定 20 B 头与 12 B 尾；同一 CRC 算法与覆盖；显式 alpha 存在位与扫描顺序；保留位和非法组合一律拒绝；旧流显式拒绝/迁移。

## 2. QNC1 20 B 头与 12 B 尾（v1）

多字节整数字段均为小端；位流仍为 LSB-first（与各 profile 一致）。

### 2.1 头（20 B）

| 偏移 | 长度 | 字段 | 取值/语义 |
|---:|---:|---|---|
| 0 | 4 | magic | `QNC1`（51 4E 43 31） |
| 4 | 1 | version | 容器版本，固定 1 |
| 5 | 1 | layout | 0=RGB24 基础（packed R,G,B）；1=I420 基础（planar Y,U,V）。2..127 保留，128..255 无效；v1 解码器一律以 `ERR_LAYOUT` 拒绝未知值 |
| 6..7 | 2 | flags u16 LE | bit0=ALPHA；bits1..3=SYNTAX（0..7）；bits4..6=YUV9 特性镜像；bits7..15=保留必须 0 |
| 8..11 | 4 | width u32 LE | 1..65536（QNC1 v1 硬上限） |
| 12..15 | 4 | height u32 LE | 1..65536 |
| 16..19 | 4 | header_crc32 u32 LE | CRC-32/ISO-HDLC 覆盖头字节 0..15 |

`layout` 只表达基础颜色布局；alpha 是否存在由 flags bit0 独立表达。逻辑组合：

| flags bit0 | layout 0 | layout 1 |
|---|---|---|
| 0 | RGB24 | I420 |
| 1 | RGBA32（packed R,G,B,A） | YUVA420P（Y,U,V,A 四平面） |

### 2.2 flags 取值（v1）

```
bit0      ALPHA（0x0001）
bits1..3  SYNTAX（0x000E，右移 1 取 0..7）
bits4..6  YUV9 特性（仅 SYNTAX=2）：bit4=SHORT_TAIL_GH，bit5=TAG14_TRUNCATED_RICE，bit6=ROW_COPY
bits7..15 保留，必须为 0
```

| SYNTAX | 名称 | layout | ALPHA | 特性位 | v1 接受 |
|---:|---|---|---:|---|---|
| 0 | RGB8 v1（QNRG group-of-8） | RGB24 | 0 | 0 | 是（RGB24） |
| 1 | YUV8 v1（QNY8 GH16） | I420 | 0 | 0 | 是（I420） |
| 2 | YUV9 v2（QNY9 GH16 扩展） | I420 | 0 | 0..7 任意组合 | 是（I420） |
| 3 | RGBA9 v1（QNA9 RGBA32） | RGB24 | 1 | 0 | 是（RGBA32） |
| 4 | YUVA9 v1（QNA9 YUVA420P） | I420 | 1 | 0 | 是（YUVA420P） |
| 5..7 | 保留 | — | — | — | 否，`ERR_FLAGS` |

其他任意 layout/syntax/alpha/特性组合（如 bits4..6 配 syntax 0，alpha=1 配 syntax 0/1/2，alpha=0 配 syntax 3/4，未知 syntax）一律 `ERR_FLAGS`。解码器不得忽略未知 flags bit 或“尝试着解”。

### 2.3 alpha 存在标志与扫描顺序

- **ALPHA=0**：按 base layout 扫描；不得出现 A。
- **RGBA32**（layout 0 + ALPHA=1 + syntax 3）：输入/输出为 R,G,B,A 每像素 4 字节交错，按行主序、每 8 像素组扫描；A 是每像素第 4 个样本（QNA9 的 GW8_4/QOI_RGBA/COPY_UP 32 B/行尾 32 bit/px 定义）。
- **YUVA420P**（layout 1 + ALPHA=1 + syntax 4）：输入/输出为 Y(w·h) → U(cw·ch) → V(cw·ch) → A(w·h)，A 是全分辨率（不子采样）平面，追加在 V 之后，行主序每行 w 字节；各平面独立编码，A 有自己的行首 left 和上一行历史（QNA9 的 4 平面 GH16 + 每行 COPY_ROW 定义）；U/V 为 ceil(w/2)×ceil(h/2)。
- alpha 为 straight（非预乘），不丢 A、不合成背景、不改写透明像素颜色。
- 规范中 alpha 位必须被解码器校验；不支持的 alpha syntax 必须报错，绝不能忽略 A 当作 RGB/I420 解码。本仓库流式原型 [qnc_stream.hpp](qnc_stream.hpp) 只实现 syntax 0/1/2 的流式 parser，因此对合法 alpha 容器在 flags 字节处以 `ERR_UNSUPPORTED` 显式拒绝（[qnc_alpha9_probe.cpp](qnc_alpha9_probe.cpp) 验证）。

### 2.4 尾（12 B，位于流末）

| 相对尾部偏移 | 长度 | 字段 | 语义 |
|---:|---:|---|---|
| 0 | 8 | payload_bits u64 LE | 有效载荷位数（不含帧末补零）；与头/Layout 一起由语法定界解码核对 |
| 8 | 4 | crc32 u32 LE | 全流 CRC-32/ISO-HDLC，覆盖 `[0, total_bytes-4)` |

`total_bytes = 20 + ceil(payload_bits/8) + 12`，其后不得有字节。payload 末尾最后一个整字节中高于 `payload_bits%8` 的补零位必须为 0；这些补零位仍属于 payload 整字节，参与 CRC。

### 2.5 同一 CRC 口径

- 算法（全格式统一）：CRC-32/ISO-HDLC，反射多项式 `0xEDB88320`，初值 `0xFFFFFFFF`，最终异或 `0xFFFFFFFF`（与 zlib.crc32 相同）。
- **头 CRC**：`crc32(header[0..15])` 存于偏移 16。用途是“先校验头”：解码器在收到 20 B 后即可拒绝损坏的 head，而不必等 payload 和尾。
- **尾 CRC**：`crc32(stream[0 .. total-5])` 存于尾偏移 8。覆盖 20 B 头（含头 CRC 字段）、payload 所有整字节（含补零位）以及尾前 8 B 的 payload_bits。尾最后 4 B 不参与自身校验。
- 因此在 QNC1 中，一个合法流同时满足头 CRC 和全流 CRC；二者算法相同、覆盖不同，互为校验与快速失败。旧 QNRG/QNA9 的 payload-only CRC 与旧 QNY8/QNY9 的 `[0,total-4)` CRC 都被统一为这一口径（迁移时重算，payload 位流不变）。

### 2.6 长度、几何与上限（v1）

- width、height：`1..65536`；0 报 `ERR_DIMENSIONS`，超限报 `ERR_LIMIT`。旧 QNRG/QNA9 曾允许到 2^24；超出 65536 的旧流不属于 QNC1 v1 迁移包络，显式拒绝。
- 原始字节数由 layout/flags/width/height 推导，不存于头（旧 QNY8/QNY9 的 raw_size 字段取消）：
  - RGB24/RGBA32：`w·h·(3 或 4)`；
  - I420/YUVA420P：`w·h + 2·ceil(w/2)·ceil(h/2)`，有 alpha 时再加 `w·h`。
- 规范硬上限 `raw_bytes ≤ 0xFFFFFFFF`（32 bit 可表示）；解码器可设置更小资源上限（原型默认 256 MiB）。容量不足返回 `ERR_CAPACITY`（流式解码在 20 B 头校验通过后立即返回所需字节数与判定）。
- 所有尺寸计算用 u64 检查溢出；元素乘法、`w·h` 和 `ceil` 运算在 65536 上限内不会溢出 32 bit，但实现仍以 u64 推导。

### 2.7 校验顺序与统一错误码

全量 `parse_header` 顺序：magic（先判旧 magic → `ERR_LEGACY`，否则 `ERR_MAGIC`）→ version → layout → flags（含 layout/syntax/alpha/特性组合）→ header CRC → width/height 非零 → 维度上限 → raw 上限。流式解码在收到 4/6/8/20 B 时执行相同的前缀检查，因此字段错误可尽早（4/5/6/8/20 B）失败。header CRC 之后才信任宽高。

统一 Status：

| 统一码 | 含义 | 旧码来源示例 |
|---|---|---|
| `ERR_MAGIC` | 非 QNC1 且非已知旧 magic | QNRG `ERR_MAGIC`；QNY8/9 `bad_magic` |
| `ERR_LEGACY` | 已知旧实验 magic（QNRG/QNY8/QNY9/QNA9/QNXT） | 新增，显式拒绝 |
| `ERR_VERSION` / `ERR_LAYOUT` / `ERR_FLAGS` | 版本/布局/标志（含保留位、alpha 组合、特性位） | QNRG `ERR_VERSION/LAYOUT/FLAGS`；QNY `bad_version/unsupported_layout/unsupported_flags/bad_reserved`；QNRG `ERR_HEADER_BYTES` 归入 `ERR_FLAGS` |
| `ERR_DIMENSIONS` / `ERR_LIMIT` | 宽高 0 / 越界或 raw 超限 | `bad_dimensions`/`dimension_limit`/`capacity_exceeded`/`raw_size_mismatch`（adapter） |
| `ERR_HEADER_CRC` / `ERR_CRC` | 头 CRC / 全流 CRC | QNRG `ERR_HEADER_CRC`、`ERR_PAYLOAD_CRC`；QNY `crc_mismatch` |
| `ERR_TRUNCATED` / `ERR_TRAILING` | 流不完整 / 多余字节 | QNRG `ERR_TRUNCATED/TRAILING`；QNY `truncated_stream/length_mismatch/truncated_payload`（截断侧） |
| `ERR_PADDING` | 末尾补零位非 0 | 各自 `ERR_PADDING`/`nonzero_padding` |
| `ERR_BITS` / `ERR_RUN` / `ERR_PREFIX` / `ERR_QOI_CODE` | 位流不足/RUN 越行/COPY 越界/QOI 码字非法 | 各自同名；`ERR_QOI_CODE` 也容纳 alpha QOI 非法 |
| `ERR_GRAMMAR` | profile 语法错误（YUV 的 up_on_first_row、illegal_nested_tag、run_crosses_row、overlong_unary、u_out_of_range、noncanonical_tag14、bit_length_mismatch；QNA9 ERR_NESTED） | QNY8/QNY9 小写错误；QNA9 `ERR_NESTED` |
| `ERR_OVERFLOW` | u64/长度算术溢出 | 旧 `ERR_OVERFLOW/size_overflow/payload_too_large/stream_too_large` |
| `ERR_UNSUPPORTED` | 容器合法但本原型没有对应 profile 的流式 parser（当前仅 alpha syntax 3/4） | 新增 |
| `ERR_ARG` / `ERR_CAPACITY` / `ERR_IO` | 参数/输出容量/回调失败 | 同名 |

旧错误码到统一码的差异本身不改变旧流有效性；迁移工具只要求旧流能通过旧格式的头尾/CRC/补零与 canonical 长度检查。**旧错误优先级不统一**：QNY8/9 先验全流 CRC 再验 magic；QNRG 先 magic/头 CRC；QNC1 规定先做字段前缀检查，故同一多故障输入的报错可能与旧实现不同，但任何畸形输入都必须非 OK 且不提交。

## 3. 旧流拒绝与迁移

统一流式解码器在收到前 4 B 时若为 `QNRG`、`QNY8`、`QNY9`、`QNA9`、`QNXT` 即 `ERR_LEGACY`，绝不做“猜档位解码”。旧解码器看到 `QNC1` magic 也会按其 magic 规则拒绝（本原型不修改旧代码）。

显式迁移（[qnc_legacy.hpp](qnc_legacy.hpp)）：

| 旧流 | QNC1 layout | syntax | ALPHA | 特性位 | 旧字段处理 |
|---|---:|---:|---:|---|---|
| QNRG v1 flags=0x01 | 0 RGB24 | 0 | 0 | 0 | payload 不变；payload_bits u64 不变；重算头/尾 CRC |
| QNY8 v1 flags=0 | 1 I420 | 1 | 0 | 0 | payload_bits u32→u64；取消 raw_size/total_bytes 字段，按新公式重算长度；重算 CRC |
| QNY9 v2 flags=f | 1 I420 | 2 | 0 | bit0→bit4，bit1→bit5，bit2→bit6 | payload_bits u32→u64；取消 raw_size/total_bytes；重算 CRC |
| QNA9 v1 layout0 | 0 RGB24 | 3 | 1 | 0 | payload 不变；payload_bits u64 不变；重算头/尾 CRC |
| QNA9 v1 layout1 | 1 I420 | 4 | 1 | 0 | 同上；A 平面按 Y,U,V,A 全分辨率扫描 |

迁移适配器验证旧流的 canonical 总长、CRC、补零与头字段；不复制旧解码器的文法定界兜底。QNRG/QNA9 尾部为 u64+payload-only CRC，QNY8/QNY9 尾部为 u32+total_bytes+全流 CRC。任何旧流抄 payload 字节（偏移 20 起、ceil(bits/8) 字节）不变，因此迁移后字节数、payload_bits 与原始码率完全一致（仅 32 B 固定开销内部构成改变）。未迁移的旧流保留原样；QNXT（第六轮 32 B 头 + 冲突 flags）不提供迁移。旧流尾随字节/非 canonical 尾（如 QNRG 依赖文法回退找尾的畸形输入）不在适配器支持范围，返回非 OK。

## 4. 流式解码状态机与交付语义

原型实现见 [qnc_stream.hpp](qnc_stream.hpp) 的 `qnc::StreamDecoder`（C++17 原型，非最小 C99 参考）。

### 4.1 API 与状态

```cpp
StreamDecoder dec(out, out_cap, limits);
while (chunk) {
    Status s = dec.feed(chunk.data, chunk.size); // NEED_MORE（已接受）或错误
    if (s != NEED_MORE) break;
}
Status fin = dec.finish(); // 声明 EOF；仅此处可能返回 OK 并置 committed
```

状态：`HEADER`(0..20 B) → `PAYLOAD` → `TAIL`(12 B) → `COMPLETE`，任何失败进入 `FAILED`（错误粘滞）。`feed` 在 `COMPLETE` 后收到非 0 字节 → `ERR_TRAILING`；`finish` 在未 `COMPLETE` 时 → `ERR_TRUNCATED`；`finish` 仅在 `COMPLETE` 时返回 OK 并置 `committed=true`。

### 4.2 分片、增量 CRC 与提前失败

- **头**：按 4/5/6/8/20 B 前缀逐项验证（magic/legacy、version、layout、flags、header CRC、维度/上限/容量）；头 20 B 校验通过后立即初始化 CRC 状态、payload parser 与 caller buffer 容量检查，不读 payload。
- **payload**：边收边解；每个新接收的 payload 字节在装入有界 bit buffer 时**立即**更新 CRC；已解出的 row/group 写入调用方整幅 raw 缓冲（tentative）。按语法单元（RGB 完整组/短尾像素；YUV 块/RUN/尾块/行标志）尝试解析：位不足时回滚该单元草稿状态，按本次缺少的位数补载字节后重试；成功后才提交 parser 状态与消费位数。因此内存与整帧大小无关，仅保留有界 bit buffer（`kMaxUnitBytes=2048`；最大合法 YUV 块/尾远小于此）与 RGB 历史 49,152 B（或 YUV 直接利用调用方缓冲的上一行）。
- **payload 结束**：语法自定界——几何块全部解完即到达 payload 末尾；剩余位只允许是最后一个载荷字节的高位补零（<8 bit，必须为 0）；据此得到 `payload_bits` 并切换到 `TAIL`（不依赖预先读尾）。这是能“边收边验”的关键：尾里的 payload_bits 成为对已消费位数的核对，而不是解析前提。
- **尾**：收到尾前 8 B 的 payload_bits 时立即更新 CRC 并核对 `==已消费位数`，不等最后 4 B（不符 → `ERR_BITS`）；再收最后 4 B CRC 时核对全流 CRC（不符 → `ERR_CRC`）。因此尾 payload_bits 字段损坏在尾第 8 B 即失败（示例流上偏移 N−4），尾 CRC 损坏只能在最后字节发现（偏移 N）。
- **结束**：`COMPLETE` 后仍有字节 → `ERR_TRAILING`；EOF 未到 `COMPLETE` → `ERR_TRUNCATED`。只有 `finish()==OK` 且 `committed==true` 才表示整帧可交付。

### 4.3 最终 CRC 失败前输出语义

**默认语义（本原型）：未提交 / 不可交付。** 解码器把 tentative 字节写入调用方提供的整幅 raw 缓冲，但在 `finish()` 返回 OK 之前 `committed` 恒为 false；任何 CRC/语法/截断/尾随失败都要求调用方丢弃该缓冲（或由调用方自己维护回滚）。由于尾是全流最后一个验证点，在不缓存整帧的外部 `ByteSink` 上“边产出边不可撤回”与“CRC 失败可回滚”不可兼得：

1. **整幅调用方缓冲（采用）**：RGB/RGBA 解码本来就需要调用方整幅 raw；YUV 流式原型也用调用方整幅 raw 维持“失败前不可交付”。内存 = 输出 w·h·3/4（RGB/RGBA）或 I420/YUVA raw 大小；不是核心工作区。
2. **逐行 sink 且要求原子性**：必须缓存整帧再在最终 OK 后释放，内存同整幅输出；否则不能保证不交付损坏数据。
3. **允许调用方消费 provisional 输出**：可作为显式 opt-in，但必须接受尾 CRC 失败时已消费数据无法撤回；默认 API 不提供。

QNC1 v1 不包含分块校验/检查点，因此**不支持在尾 CRC 前提交任意 chunk**。如果产品要求“每行/每块到齐即可交付”，需要新的版本/扩展（例如分段 CRC 表 + 索引，解码器预先读到表）；这属于 QNC2 级改动，不在本轮范围。流式原型的 `committed`、`failure_offset` 与每单元回滚把失败语义固化并被自测覆盖。

### 4.4 与旧全量解码的差异

旧 QNRG `decode` 快路径先定位尾/整帧 payload CRC 再解码；旧 QNY8/QNY9 `decodeI420` 先验全流 CRC 再逐行写 ByteSink。QNC1 流式解码器在有效流上产出相同的 raw；在损坏流上可能在尾 CRC 前以 `ERR_GRAMMAR/ERR_RUN/QOI/ERR_PADDING/ERR_TRUNCATED` 提前失败，而全量旧解码可能先报 `ERR_CRC` 或经回退报 `ERR_TRAILING`。二者共同保证是：任何非 OK 均不提交、不交付。实现的错误码优先级在 2.7 声明，不能依赖具体错误码来做安全决策。

## 5. profile 语法（payload 仍沿用各实验定义）

| syntax | payload 定义 | 关键边界 |
|---:|---|---|
| 0 RGB8 v1 | [rgb8/FORMAT.md](../rgb8/FORMAT.md) | 8 像素组；前缀 0=GW8、10=RUN、110=MASK+QOI、111=COPY_UP；COPY_UP 仅 y>0、w·3≤49152、历史固定 49152 B；行尾 r<8 原始 24 bit/px |
| 1 YUV8 v1 | [yuv8/FORMAT.md](../yuv8/FORMAT.md) | 16 样本 GH16（定宽或 Rice k=0..6）；tag15+0 行内零残差 RUN；tag15+1 = 5 bit UP + 标准 GH16（H_U+5<H_L）；首行不 UP；行尾 <16 原始 8 bit/样本 |
| 2 YUV9 v2 | yuv9/FORMAT.md（yuv8-codec 产出） | 同 GH16 + 三个可独立开关：短尾 GH（n=1..15 用 n 样本 GH 块）、标签 14 截断 Rice（0..3 写 u 个 0 + 1；≥4 写四个 0 + 8 bit u，u<4 拒绝）、每平面 y>0 每行 1 bit COPY_ROW；tag14/短尾/COPY 都以 flags 位显式信令 |
| 3 RGBA9 v1 | [alpha9/FORMAT.md](../alpha9/FORMAT.md) | QNA9 RGBA32：8 像素四通道组（GW8_4、RUN、MASK+QOI RGBA、COPY_UP 32 B）；行尾 1 bit same + QOI RGBA 码字 |
| 4 YUVA9 v1 | [alpha9/FORMAT.md](../alpha9/FORMAT.md) | QNA9 YUVA420P：Y,U,V,A 四平面独立 GH16，每平面 y>0 每行 1 bit COPY_ROW，A 全分辨率在 V 后 |

QNC1 不改动这些 payload 语法；只统一其外层容器、CRC、alpha 标志与错误处理。YUV9 flags 0..7 全部映射为 syntax2 + 特性位；QNA9 的两个布局映射为 syntax3/4 + ALPHA=1。

## 6. 扩展、保留位与版本规则

- **未知 version**（≠1）→ `ERR_VERSION`；不得尝试按 v1 解释。
- **未知 layout**（v1 仅 0/1）→ `ERR_LAYOUT`。
- **未知 flags 位**（bits7..15 非 0）→ `ERR_FLAGS`。
- **未知 syntax**（5..7）或 syntax 与 layout/alpha/特性不匹配 → `ERR_FLAGS`。新 profile 只能占用预留 syntax ID；每个 ID 的语法、bits4..6 语义一经发布不可改变，改变含义必须提升容器 version。
- **未知特性位组合**：仅 syntax2 允许 bits4..6 任意 0..7；其他 syntax 只要 bits4..6 非零即 `ERR_FLAGS`。
- **扩展规则**：允许在同一版本中把保留的 syntax ID 分配给新 profile；旧解码器对未知 ID 必须拒绝，不能当 baseline 解。需要改变已有字段偏移/宽度/CRC 覆盖/alpha 顺序时必须升 version，并保留旧 version 解码路径。
- 本草案已把 alpha9 的 syntax3/4 写入接受表；但流式 parser 只支持 0/1/2，遇到合法 alpha 容器返回 `ERR_UNSUPPORTED`（不是静默忽略 A）。alpha9 的独立实验 magic `QNA9` 继续有效，可通过适配器迁移。

## 7. 工作区契约建议（详见 REPORT 第 4 节）

原计划“核心不分配堆、历史窗口与宽度无关”需按测量结果精确化。建议正式表述为：

> 编解码核心不进行隐藏的堆分配。除固定大小状态（RGB8 `sizeof(Encoder)=53,776 B`，含 49,152 B 历史与 4,096 B 输出暂存）外，YUV 编码器/解码器所需的两条行缓冲由调用方作为显式 workspace 提供，大小分别为 `65,536 + 2w` 与 `2w` 字节（w≤65,536，故最大 196,608 / 131,072 B）；RGB/RGBA 解码输出由调用方提供整幅缓冲（`3wh`/`4wh`）；YUV 流式解码的未提交输出亦由调用方整幅缓冲承载。所有内部状态字节数可静态计算并记录，无按高度增长的工作区。

不推荐把固定上限数组作为主接口（例如 cap 8192 的 65,536+2·8192=81,920 B 会强制窄帧多付最多 ~25%，cap 65,536 则 196,608 B 对所有帧常驻）；超宽回退（禁用 UP）只作为嵌入式固定内存档位的可选降级，需在 profile/版本中明确信令并重新测码率，不能静默改变压缩率。RGB8 已存在的 COPY_UP 49152 B 预算回退保持不变。详细数字、三选项比较见 REPORT 第 4 节与 `results/workspace_measurements.csv`。
