# stream12 — C++14 固定历史流式工程层接口与 workspace 合同

状态：第十二轮独立研究原型（task-68，tree-12baf26830d48f66），**未集成正式库/构建**。C99 参考层保持整图四布局与 800 行预算不变（本目录不改 C99）。本文中的“必须/保证”只描述本原型的接口语义；实测证据见 [REPORT.md](REPORT.md) 与 results/。

## 1. 范围与位级绑定

本层只做工程层：固定历史、有界暂存、显式 workspace、流式 IO、增量 CRC、最终提交。**不新增任何码字/语法**，不实现 packed/hybrid gap8，不做 SIMD/CUDA，不写性能结论。RGBA32/RGB24 的流式不在范围内；原计划的 4:4:4/4:2:2 未实现，本原型仅平面 YUV/YUVA。

| 本层 Profile 枚举（值=QNC2 layoutflags） | 平面 | 行包络 | 块语法 |
|---|---|---|---|
| `Profile_I420_0x01 = 0x01` | Y,W×H；U,V,cw×ch（3 平面） | flags7 基线：y>0 每行 1 bit COPY_ROW；y=0 无该位 | 旧 LEFT GH/Rice/tag14/zero-RUN/UP |
| `Profile_Yuva_0x05 = 0x05`（对照） | Y,U,V,A（4 平面，A=W×H） | 同上 COPY_ROW | 同上 |
| `Profile_Yuva_0x0D = 0x0D`（对照） | 同上 | ROW RUN：`0`=CODED_ROW，`10`+gamma(n)=REPEAT_RUN（仅 y>0），`11`+8bit v+gamma(n)=CONST_RUN | flags7 旧候选 |
| `Profile_Yuva_0x15 = 0x15` | 同上 | 同上 ROW RUN | flags7 + 10 bit gap8 稀疏候选（严格更短才取；LEFT/UP；完整块/短尾） |

位级语义只读引用（未改动）：[container10/FORMAT.md](../container10/FORMAT.md) QNC2 外壳与 ROW RUN、[yuva11/FORMAT.md](../yuva11/FORMAT.md) 0x15 gap8、[yuv9/FORMAT.md](../yuv9/FORMAT.md) / [yuva10/FORMAT.md](../yuva10/FORMAT.md) flags7。本层实现按这些参考的编码选择规则输出，与原参考逐字节对拍。

QNC2：magic `QNC2`(4B) + layoutflags(1B) + 最短 ULEB128 w/h + LSB-first 载荷位流 + 末 4B CRC32/ISO-HDLC u32LE。CRC 覆盖 `stream[0 .. total-4)`，即头全部字节 + 载荷全部整字节（含最后字节补零），不含 4B CRC 尾。宽度/高度 1..65536，raw `<=0xFFFFFFFF`。载荷载荷在整帧末尾补齐一次；末载荷字节未用高位必须为 0。无 version/header_bytes/payload_bits/显式长度。流的总长由语法确定：`H + ceil(p/8) + 4`。

解码器支持 0x01/0x05/0x0D/0x15；对合法但未实现的 0x00(RGB24)/0x04(RGBA32) 返回 `ERR_UNSUPPORTED`；其它 layoutflags → `ERR_FLAGS`。已知旧 magic（QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT）→ `ERR_LEGACY`，其它非 QNC2 → `ERR_MAGIC`。

## 2. 公共 API（`stream12_codec.hpp`，namespace `stream12`）

仅依赖 C++14 标准头 `cstddef/cstdint/cstring/new`；核心不使用 vector/string/map/algorithm，不抛异常（状态码返回）。`new (ptr) T()` 仅出现在静态 `attach()`，为标准非分配 placement new。

### 2.1 状态与错误

`enum Status : int { OK=0, NEED_MORE=1, ERR_ARG=2, ERR_IO=3, ERR_CAPACITY=4, ERR_MAGIC=5, ERR_LEGACY=6, ERR_FLAGS=7, ERR_DIMENSIONS=8, ERR_LIMIT=9, ERR_TRUNCATED=10, ERR_TRAILING=11, ERR_PADDING=12, ERR_CRC=13, ERR_GRAMMAR=14, ERR_BITS=15, ERR_PREFIX=16, ERR_RUN=17, ERR_UNSUPPORTED=18, ERR_OVERFLOW=19 }`；`statusName(Status)` 返回名称。

`struct ByteSink { void* ctx; bool (*write)(void* ctx, const uint8_t* data, size_t len); };` 回调返回 false → `ERR_IO`。数据由调用方缓冲/目的端接管；sink 可在编码器/解码器调用期间被同步调用，不得重入 codec。

### 2.2 编码器 `RowEncoder`

```cpp
struct EncodeWorkspace {
    uint8_t* history; size_t historyCapacity;         // 必需 >= 65,536 B
    uint8_t* prefixStage; size_t prefixStageCapacity; // staged=true 必需 >= 4,608 B；staged=false 应为 nullptr/0
    uint8_t* outputStage; size_t outputStageCapacity; // 可选；cap==0 => 直接写 sink；cap>0 时指针必须非空
};
struct EncodePlan { size_t alignment,totalBytes,stateOffset,stateBytes,
    historyOffset,historyBytes,prefixStageOffset,prefixStageBytes,
    outputStageOffset,outputStageBytes; };
class RowEncoder {
    static Status plan(Profile, uint32_t w, uint32_t h, bool staged, size_t outputStageBytes, EncodePlan*);
    static RowEncoder* attach(void* block, size_t blockBytes, const EncodePlan&); // placement new，失败 nullptr
    Status begin(Profile, uint32_t w, uint32_t h, const ByteSink&, const EncodeWorkspace&, bool staged);
    Status push_row(const uint8_t* row, size_t len); // len 必须 == 当前平面宽 pw
    Status finish();
    const EncodeStats& stats() const; bool finished() const; bool failed() const; Status error() const;
};
```

- 调用顺序：`plan` → 调用方分配单块或分列 → `attach`（或用栈/静态 `RowEncoder` 对象）→ `begin` → 按行 `push_row` → `finish`。`begin` 校验全部容量后才发送首字节；失败不调用 sink。`push_row`/`finish` 出错后对象进入 failed，调用方丢弃已写出的部分码流。
- 行交付顺序固定：Y 的 y=0..H-1 → U 的 y=0..ch-1 → V 的 y=0..ch-1 →（4 平面时）A 的 y=0..H-1；每行 `len==pw`（Y/A=W，U/V=cw）。`row` 只在本次 `push_row` 调用期间借用，返回后调用方可立即复用/覆盖（测试含立即毒化行缓冲）。调用方**不得让 row 与 history 别名**。
- **外部单读**：每个位置的外部行样本只经 Access::sample 读一次并计数 `stats().externalReads == raw_bytes`；历史重读/写单独计数 `histCompareLoads/histReplayLoads/histAboveLoads/histStores`。staged=true 时 stage 命中不重读外部；staged=false 时相等前缀从 history 重读（external 仍一次）。
- **增量输出**：`begin` 发送 QNC2 头并初始化 CRC；`push_row` 随行产生载荷字节（每凑满一字节即经 outputStage 或直接 sink 发出，不缓存整帧）；`finish` 补末字节零位、发出尾部 CRC u32LE。CRC 状态始终覆盖已发出的头+载荷整字节（即 `[0, 已发送载荷末字节]`，最终等于 `[0..total-4)`）；尾不参与 CRC。`outputStage` 非空时最多缓冲其容量字节再批量写 sink；cap==0 时逐字节写 sink；两种路径输出字节相同。
- 固定历史：调用方提供 `historyCapacity >= 65536`；本层始终要求完整的 65536 B 窗口容量（即使 w 更小），按 Y/U/V/A 顺序复用，w<65536 只触及前 pw 字节。进入每平面 y=0 不依赖旧内容（该行写满所需 pw 字节）。
- 默认 `staged=true`（变体 B，有界前缀暂存）：对尚未出现差异的完整 16 样本块，暂存 9 bit 的“UP 零块”或累计 pending zero-RUN（每块 ≤9 bit；4096 块理论 ≤4,608 B）。w=65536 无短尾且末块全等时无需暂存末块，实测峰值 4,607 B=36,855 bit（见 REPORT）。stage 之外当前块样本组 `group_[16]`（≤16 B）与首个差异样本 held（0/1 B）计入 `stageDataPeak`；上界 4,608+16+1=4,625 B。`prefixStage` 容量固定 4,608 B。出现差异/行尾分类确定后按原参考块循环补齐，丢弃（常量/重复行）或 flush 前缀位（普通行），输出与参考逐字节相同。
- `staged=false`（变体 A，低内存对照）：不需要 prefixStage（plan 中 0 B；begin 不要求其非空）；相等前缀在确定普通行后从 history 重放（读取旧 historical/当前同一字节），外部样本仍只读一次；仍输出相同字节。测试中同时验证。
- 对象自身包含 CRC 状态、位写器、stage 状态/指针/容量、`group_[16]`、Stats、行/平面/run 状态；这些是单块 state。plan 把 state 放最前（对齐 `alignof(RowEncoder)`），随后 history、prefixStage（staged 时 4,608）、可选 outputStage；每段 8 字节对齐，totalBytes 对齐到对象 alignment。字段不重叠、去重（history 只有一块，Y/U/V/A 复用；state 中不内嵌 65,536 数据；stage 数据在外部 prefixStage，只有 48B 控制状态在对象内）。x86-64 GCC 16.2.1 `-std=c++14` 实测：`sizeof(RowEncoder)=456`，`alignof=8`；`sizeof(EncoderBitWriter)=88`、`sizeof(RowBitStage)=48`、`sizeof(EncodeStats)=192`（均含在 456 内）。plan（w=65536，h=64，Yuva0x15，outputStage=4096）：staged=false total=70,088 B（state 456 + history 65,536 + 0 + outputStage 4,096，对齐填充）；staged=true total=74,696 B（再+4,608）；不选 outputStage 时分别为 65,992 / 70,600 B。sizeof 与 plan 依赖 ABI/对齐，文档数字不是跨平台常量，调用方必须用 plan() 结果。
- `fit` 语义：调用方也可不采用单块，自己分别声明/分配 state 对象与 history/stage/outputStage 数组，构造 `EncodeWorkspace` 调 `begin`；begin 检容量不检指针是否在单块。
- `stats()`（见头文件 EncodeStats）记录 rows/codedRows/copiedRows/constRows/repeatRunRows/constRunTokens/repeatRunTokens/rowFlagBits、externalReads/hist*、stage*Peak/groupBytesPeak/heldSamplePeak/stageDataPeak/stageCapacity、payloadBits/payloadBytes/padBits/headerBytes/totalBytes。所有数字为实际计数；不是性能估计。
- 编码错误：无效 profile → `ERR_ARG`；w/h=0 → `ERR_DIMENSIONS`；w/h>65536 或 raw>0xFFFFFFFF → `ERR_LIMIT`；sink.write==null → `ERR_ARG`；任何必需缓冲不足/null、outputStage cap>0 但指针 null → `ERR_CAPACITY`（begin 失败前不写任何字节）；push_row 状态/长度错误 → `ERR_ARG`；未收齐全部行调用 finish → `ERR_ARG`；sink false → `ERR_IO`；stage 溢出（防御）→ `ERR_OVERFLOW`。错误后对象 failed，后续调用返回同一错误或 ERR_ARG；不保证已发部分流可恢复。

### 2.3 解码器 `StreamDecoder`

```cpp
enum DecodeOutputMode { DecodeWholeRaw=0, DecodeRowSink=1 };
struct DecodeWorkspace {
    uint8_t* output; size_t outputCapacity;       // WholeRaw: 整幅 raw buf (>=rawBytes)
                                                  // RowSink:  单行 scratch (>=W)
    uint8_t* history; size_t historyCapacity;     // RowSink 必需 >=65,536；WholeRaw 忽略/应为0
    ByteSink rowSink;                             // RowSink 必需：每完成一行同步回调 pw 字节
    uint8_t* inputScratch; size_t inputScratchCapacity; // 必需 >=1,024 B
    uint64_t maxRawBytes;                         // 0 => 0xFFFFFFFF；可设更小资源上限
};
struct DecodePlan { size_t alignment,totalBytes,stateOffset,stateBytes,
    inputScratchOffset,inputScratchBytes,rowOffset,rowBytes,historyOffset,historyBytes; };
class StreamDecoder {
    static Status plan(DecodeOutputMode, uint32_t maxWidth, DecodePlan*);
    static StreamDecoder* attach(void* block, size_t blockBytes, const DecodePlan&);
    Status begin(const DecodeWorkspace&, DecodeOutputMode);
    Status feed(const uint8_t* data, size_t len);
    Status finish();
    bool committed() const; bool finished() const; Status error() const;
    const DecodeInfo& info() const; size_t bufferedBytes() const;
};
```

`DecodePlan`：state（`sizeof(StreamDecoder)=408 B`，实测 x86-64 GCC 16.2.1）+ inputScratch 1,024 B；`DecodeRowSink` 另有 row scratch `maxWidth` B 与 history 65,536 B。maxWidth=65536 时 whole plan total=1,432 B，rowSink plan total=132,504 B（state 408 + scratch 1,024 + row 65,536 + history 65,536；对齐填充）。WholeRaw 模式的整幅 raw 输出由调用方另外提供，不计入 plan；RowSink 的 row scratch/history 可由 plan 单块 carve，也可以由调用方自己的数组提供。解码器自身在 WholeRaw 模式的 history 需求=0（上一行就在调用方整幅输出中）；RowSink 模式由调用方提供固定 65,536 B 的单行历史窗口（可跨平面复用）。

**两种输出模式**

1. **DecodeWholeRaw**：`ws.output` 指向调用方整幅 raw（无行填充，平面顺序同上），容量必须 ≥ `rawBytes`。当前行直接原位写到输出对应平面行；UP 读“旧上方行”同列字节（上一行在输出缓冲中，尚未被当前行覆盖）；LEFT 读“新当前行” x−1 字节（已解码的当前行）；RUN 用当前 prev；基线 COPY_ROW 复制上一行到当前行；ROW RUN REPEAT/CONST 按已解出的上方历史写入后续行；每个平面 y=0 不读上方。每行完成后输出即已写入但**仍为 tentative**。整幅输出在 finish 成功前不得当结果使用。
2. **DecodeRowSink**：`ws.output` 是单行 scratch（容量 ≥W），`ws.history` 是固定 65,536 B 单行历史；每个完成行按顺序调用 `rowSink.write(ctx, row, pw)`（p 为当前平面宽）。CODED_ROW 先解码到 row scratch（UP 读 history 旧行、LEFT 读 row scratch x−1），行完成后再回调并把该行拷入 history；COPY_ROW/REPEAT_RUN 直接回调 history 中保持的上一行（不改变 history）；CONST_RUN 填满 row scratch 后回调 n 行，再写 history；平面首行 y=0 完成后写 history。回调收到的所有行在 finish 成功前均为 tentative，调用方必须自行暂存或整体丢弃（本层不会撤回复已回调的字节）。sink 返回 false → `ERR_IO`，不 commit。

**分块输入状态机**：`HEADER → PAYLOAD → TAIL → COMPLETE`，任何错误 → 粘滞 `FAILED`。`feed(data,len)` 可接受任意 len（含 0）；成功仅返回 `NEED_MORE`（即使内部已 COMPLETE，在 finish 之前也返回 NEED_MORE）；错误返回非零并进入 FAILED。`finish()` 声明 EOF：仅当状态 COMPLETE 时置 `committed=true` 并返回 OK；HEADER/PAYLOAD/TAIL 下返回 `ERR_TRUNCATED`（或已检测到的语法/CRC 错）且 committed 永远为 false。`feed` 任何路径都不置 committed；`committed()` 只在 finish 成功时为 true。

- **任意 chunk 边界**：头逐字节解析并可早失败（magic/legacy/flags/ULEB/维度/上限/容量）。进入 PAYLOAD 后输入字节暂存在调用方 `inputScratch`；解析以 token 为单元（row token/一个块/RUN）。一个 token 需要但尚未到齐的位不会改变输出或持久状态（本地解码到块数组/cursor，成功才 commit；NEED_MORE 时保留原 bit 偏移/待解字节重试）。所以可在 gamma 中、gap8 body 中、短尾中、Gap8 10-bit 头中、平面边界、载荷/尾部/CRC 任一位处切断，后续继续 feed 正确恢复。token 上界推导：最大合法块 token 是旧 UP Rice k=0：4 bit 外层 tag15 + 1 ext + 4 inner + 16×(255 个 0+1 + 0 余数) = 4,105 bit；加上行前缀/COPY 位 1 bit 得 4,106 bit=513.25 B；再加最多 7 bit 字节内偏移 → 515 B。ROW RUN/CONST 令牌 ≤43 bit。inputScratch=1,024 B 留有 ~2× 余量；若缓冲满且 unable to progress → `ERR_OVERFLOW`（合法流不会发生）。
- **增量 CRC32**：`crcInit=0xFFFFFFFF`，反射多项式 0xEDB88320，最终异或 0xFFFFFFFF，尾 u32LE。头部每个接收字节即更新 CRC 状态；载荷字节仅在已完全消费（或帧尾补零字节在 TAIL 定稿）后计入，保证每字节恰计一次；4B CRC 尾不参与。总覆盖率精确为 `stream[0 .. total-4)`。
- **结束/校验顺序**：四平面全部样本恰解完得消耗位 p（`payloadBits_=p`），`payloadBytes=ceil(p/8)`，合法总长 `H+payloadBytes+4`。TAIL 先比较长度：缓冲/输入超出 → `ERR_TRAILING`；不足 → NEED_MORE（finish 时 → `ERR_TRUNCATED`）。长度恰当时检查 `p%8` 个高位补零，非零 → `ERR_PADDING`；再比较全流 CRC，不符 → `ERR_CRC`；都通过才内部 COMPLETE（仍未 commit，直到 finish）。`feed` 在 COMPLETE 后收到非零额外字节（同一 chunk 剩余或后续调用）→ `ERR_TRAILING`，committed 保持 false（若 finish 已成功提交过，之后非法 feed 返回 ERR_TRAILING，已提交标志不撤销，调用方不应再喂数据）。
- **错误粘滞/拒绝后续 feed**：任何 `feed`/`finish` 返回错误后进入 FAILED；后续 `feed`/`finish` 原样返回该错误；committed 始终 false。失败时输出缓冲可能包含部分甚至全部 tentative raw（例如 CRC 错时全部 payload 已解完），调用方必须依据 committed/finish 状态整体丢弃。每 token 成功才写输出；失败 token 不会写半块样本（本地块数组），但此前 token 的 tentative 行仍在调用方缓冲中。
- **错误分类**：表与 container10/yuva11 对齐：`ERR_MAGIC`, `ERR_LEGACY`, `ERR_FLAGS`, `ERR_UNSUPPORTED`, `ERR_DIMENSIONS`, `ERR_LIMIT`（>65536/raw>0xFFFFFFFF/maxRaw/第4字节 ULEB）, `ERR_TRUNCATED`, `ERR_TRAILING`, `ERR_PADDING`, `ERR_CRC`, `ERR_GRAMMAR`, `ERR_BITS`（Rice q>255 或 u>255）, `ERR_PREFIX`（首行 UP/首行 gap8 pred=1；REPEAT_RUN y=0）, `ERR_RUN`（RUN 越行/覆盖短尾、gamma k>16、gap 跨块、n>ph-y）, `ERR_CAPACITY`, `ERR_IO`, `ERR_ARG`。0x15 中 tag15+ext1 先读 inner(4)：inner==15 再读 pred(1) 后才检查 y==0 且 pred==1→ERR_PREFIX；inner<15 才检查 y==0→ERR_PREFIX。旧 0x05/0x0D 保持先读 ext 后判 y==0→ERR_PREFIX，再读 inner==15→ERR_GRAMMAR。解码器只拒结构非法，不强制最小码长（合法非最短 GH/gap8 可解）。`DecodeInfo` 记录 flags/宽高/planes/headerBytes/rawBytes/payloadBits/payloadBytes/totalBytes/rows/copiedRows/constRows/repeatRows/codedRows/constRunTokens/repeatRunTokens。
- **容量/上限顺序**：`begin` 先校验 inputScratch ≥1,024、输出/回调/history 指针（RowSink history=65,536）。头完整后计算 raw；raw>0xFFFFFFFF 或 >ws.maxRawBytes → `ERR_LIMIT`；WholeRaw `outputCapacity<raw` → `ERR_CAPACITY`；RowSink `outputCapacity<W` → `ERR_CAPACITY`（均在写任何 raw/调用 sock 之前，故失败时无输出与无回调）。
- **不越界**：解码器仅在已校验的调用方输出/行 scratch/history/inputScratch 范围内读写；块 n≤16、RUN count 仅覆盖当前行剩余完整块、gamma n≤剩余行数、行地址由已验证的 w/h/cw/ch 与 raw≤outputCapacity 推出。结果中的 guard 字节测试覆盖全部负向与 chunk 测试。

## 3. 单块/分列 workspace 与内存核算

**单块用法**（调用方自行分配 aligned block，或直接持有一个对齐数组）：
```cpp
stream12::EncodePlan p;
RowEncoder::plan(Profile_Yuva_0x15, w, h, true, 0, &p);
void* block = aligned_alloc_equivalent(p.alignment, p.totalBytes); // 调用方分配，非核心
RowEncoder* enc = RowEncoder::attach(block, p.totalBytes, p);      // placement new
EncodeWorkspace ws = { (uint8_t*)block + p.historyOffset, p.historyBytes,
                       (uint8_t*)block + p.prefixStageOffset, p.prefixStageBytes,
                       nullptr, 0 };
enc->begin(Profile_Yuva_0x15, w, h, sink, ws, true);
// 逐行 enc->push_row(...); enc->finish();
```
解码：
```cpp
DecodePlan d; StreamDecoder::plan(DecodeWholeRaw, 0, &d);
void* block = aligned_alloc_equivalent(d.alignment, d.totalBytes);
uint8_t* rawOut = ...; size_t rawCap = rawBytes; // 调用方整幅输出
DecodeWorkspace ws; ws.output = rawOut; ws.outputCapacity = rawCap;
ws.inputScratch = (uint8_t*)block + d.inputScratchOffset; ws.inputScratchCapacity = d.inputScratchBytes;
StreamDecoder* dec = StreamDecoder::attach(block, d.totalBytes, d);
dec->begin(ws, DecodeWholeRaw);
// while(...) dec->feed(chunk,len); if (dec->finish()==OK && dec->committed()) rawOut is valid;
```
**分列用法**：不使用 attach，调用方直接声明 `RowEncoder enc;` / `StreamDecoder dec;`（或自己将对象放静态/堆外存），按 plan 的容量分别提供 history/prefixStage/outputStage/inputScratch/row/history 数组并填 `EncodeWorkspace`/`DecodeWorkspace`；不要求所有字段在同一 block。调用方也可复用大块中不重叠的切片，但同一 history/stage 不与其他字段重叠。`RowEncoder::attach`/`StreamDecoder::attach` 校验块大小与 state 指针对齐，失败返回 nullptr。

**归属清单（实际容量，不把总内存写成 4.5 KiB）**

| 归属 | 字段 | 必需/可选 | 说明 |
|---|---|---|---|
| 调用方输入（编码） | 逐行 `row` | 必需（借用） | 不复制全文；`push_row` 返回后即可失效；外部单读；不占 codec workspace |
| 调用方输入（解码） | `inputScratch` | 必需 1,024 B | 存未完成 token 的连续输入字节（含 bit 偏移余量）；位于 plan 内 |
| 编码历史 | `history` | 必需 65,536 B | 固定窗口；Y/U/V/A 复用；不是逐行 67,584 B 暂存 |
| 编码前缀暂存 | `prefixStage` | staged=true 必需 4,608 B；false 0 | 只存等前缀推测位；控制状态在 state（48 B） |
| 编码对象 | `RowEncoder` state | 必需 sizeof=456 B | 含 CRC 状态、位写器 88 B、stage 状态 48 B、group[16]、held 局部 1 B（栈）、Stats 192 B 等；无内嵌历史 |
| 编码输出暂存 | `outputStage` | 可选（0 或任意 B） | 输出 bit 缓冲；与 state/CRC 前 tentative 独立；不选=0 B |
| 编码输出（sink 侧） | 调用方收集的码流 | 由调用方决定 | 不属于 codec；本层按字节/缓冲调用 sink |
| 解码整幅输出 | `output` (WholeRaw) | 必需 rawBytes | 既是结果缓冲也是 tentative；decoder 自有 history=0 |
| 解码行输出 | `output` (RowSink) | 必需 ≥W | 单行 scratch；不是整幅 |
| 解码历史 | `history` (RowSink) | 必需 65,536 B；WholeRaw 0 | 固定单行窗口，跨平面复用；RowSink 把它当上一行历史 |
| 解码对象 | `StreamDecoder` state | 必需 sizeof=408 B | 含 CRC 状态、头字节缓存 11 B、cursor/plane/bit 状态、DecodeInfo 120 B 等；无内嵌历史、无输入 1024 数据 |
| 解码输出回调 | `rowSink` | RowSink 必需 | 行交付均为 tentative；由调用方暂存/丢弃 |
| 可选输出暂存（解码） | 无额外字段 | — | WholeRaw 直接写调用方 raw；RowSink 调用方 row scratch+history；没有第三份隐藏 output staging |

**实际 plan 数字**（x86-64 WSL GCC 16.2.1，`-std=c++14 -O2`；见 results/workspace.csv）：RowEncoder state=456/align 8；StreamDecoder state=408/align 8；EncodePlan（Yuva0x15,w=65536,h=64,outputStage=4096）：staged=false 70,088 B、staged=true 74,696 B；不含 outputStage：65,992 / 70,600 B；DecodePlan wholeRaw=1,432 B、rowSink(maxW=65536)=132,504 B。**这些是实测量，不是跨平台保证**；文档的容量下限（65,536/4,608/1,024/65,536）才是接口要求。实际编码峰值 stage（实测见 REPORT）：w=65536 对抗 4,607 B（36,855 bit），加 group/held 的 `stageDataPeak` ≤4,608+16+1；对象状态另计。没有把“总内存”写成 4.6 KiB。

**零隐藏堆**：核心头无 malloc/calloc/realloc/free/new/delete（除 attach 的 placement new 非分配）、无 STL 容器、无变长栈数组；仅小块局部数组（编码块 ul/uu 各 16 B，解码 blk 16 B）。测试在 codec 调用区间（attach+begin+push_row+finish / attach+begin+feed×N+finish）覆写全局 `operator new/new[]` 计数并断言 0 次/0 B；结果见 REPORT。调用方 workspace 的分配不在核心内。`posix_memalign`/vector 等只在测试 harness/CLI 用于造测试缓冲，置于计数区间外。

## 4. 语义对照表（tentative / commit）

| 时刻 | decoder 输出 | committed() | 备注 |
|---|---|---|---|
| 头未完整 / PAYLOAD 解析中 | 已成功 token 的整段样本写入调用方 raw/row、已完成行回调可能已发生 | false | 任何已写/已回调内容均为 tentative |
| 全部样本解完、TAIL 未齐/未通过 | 整幅 raw 可能已全写好（甚至回调了所有行） | false | CRC/padding/trailing 失败后仍不得使用 |
| TAIL 校验通过（内部 COMPLETE） | 同上 | false | feed 返回 NEED_MORE；必须再调 finish |
| finish() 返回 OK | 全量有效 | **true** | 唯一提交点 |
| 任何错误/截断/尾随/CRC/padding/容量不足 | 部分或全部 tentative 数据留在调用方缓冲 | false | 错误粘滞；调用方丢弃缓冲/重新 begin |

编码器无 tentative/commit 两阶段（它是生成方）：`finish` 返回 OK 且尾部已写入 sink 才表示码流完整；sink 失败/容量不足/阶段溢出返回错误，调用方丢弃该次流。CRC 状态随输出推进，tail 直到 finish 才写出。

## 5. 范围外与限制（明确未完成）

- **仅平面 I420/YUVA420P**：不支持 RGBA32/RGB24 流式（合法 flags 0x00/0x04 → ERR_UNSUPPORTED）；没有 RGBA 的 ROW RUN/gap8/packed/hybrid；不实现原计划的 4:4:4/4:2:2。
- **C99 参考层只读不改**：其整图四布局、800 行预算、旧 45/new74/round11 25 设计集等均不在本层修改；本层不把 C++ 行数计入 C99 预算。
- **不新增通用压缩机制**：packed/hybrid 只是估算列，无流格式；本层只复用已定 flags7 / ROW RUN / gap8 语法。
- **无性能结论**：没有吞吐/周期/RSS/CPU 基准结论；本原型刻意采用简单位读写/逐位 CRC，不是性能优化实现。
- **无 SIMD/CUDA**；无多线程；不集成正式库/头文件；无 AArch64/QEMU 本轮实测。
- **数据集**：实际 YUVA 0x15 119 = 旧 45 + 第十轮新 74（设计/回归集，不是新留出）；I420 320 = 306 review-rate8 + 14 video（旧设计/回归集）。本轮新 25 raw（第十一轮 newdata）未计入“实际 119”；任何新素材不得拿旧/软件图形冒充。
- **编码器重入/线程**：单个 RowEncoder/StreamDecoder 对象非线程安全、不可并发调用；不同对象可各自使用独立 workspace。
- `RowEncoder::begin` 在对象已开始未完成时可再次调用会重置状态（调用方需自行保证不再使用旧流）；`attach` 只恢复对象生命周期不负责调用方未完成对象的销毁；无资源需释放（无堆）。
- 错误优先级力求与 container10/yuva11 一致；对非法流在 token 粒度上可晚至 finish 才报（例如 chunk 很小时 feed 可能先返回 NEED_MORE，finish 报错）；`feed` 从不返回 OK。`finish` 后对非零字节的 feed 返回 `ERR_TRAILING`，不撤销已成功提交标志（调用方不应再喂）。
- 状态/环境：本原型只在 WSL2 x86-64 GCC 16.2.1 `-std=c++14 -O2` 编译/运行验证；不声明其他 ABI/编译器结论。
