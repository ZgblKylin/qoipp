# stream13 — 正式平面 flags 修复、对照隔离与 RGB/RGBA 流式原型接口合同

状态：第十三轮独立研究原型（task-71，tree `tree-0d5c83f0c4888f01`），**未集成正式库/构建**。基线：从只读 `stream12/` 派生，吸收 `review-rate12/stream.patch` 的 flags 修复；C99 参考以 `c99ref12`（798 行）为当前四布局正式基线。本目录不改 C99、不改 QNC2 外壳、不新增解码操作码/压缩机制。本文的“必须/保证”只描述本原型接口语义；实测证据见 [REPORT.md](REPORT.md) 与 `results/`。

## 1. 范围与两个入口

| 入口 | 类 | 接受 layoutflags | 说明 |
|---|---|---|---|
| 正式平面入口（P0） | `RowEncoder` / `StreamDecoder` | 编码/解析 `0x01` I420 flags7、`0x15` YUVA420P ROW RUN+gap8 | 与 stream12 的平面类/算法/字节完全一致；本轮只收紧 flags 分类 |
| RGB/RGBA 流式入口（P1，独立） | `RgbRowEncoder` / `RgbStreamDecoder` | 编码/解析 `0x00` RGB24、`0x24` RGBA32 | 同 QNC2 容器/CRC、同 c99ref12 载荷语法；新增的独立类，不改变正式平面 `StreamDecoder` 的 256 flags 分类 |

`0x04`、`0x05`、`0x0D` 不是正式入口；旧实验平面格式只保留在定义 `QNC2_STREAM13_CONTROLS` 的**独立对照测试二进制** `stream13_controls_test` 中（单独编译、单独链接，不混入正式二进制）。正式 `stream13_test`/`check_flags256` 不定义该宏。

QNC2 容器（不改）：magic `QNC2`(4B) + layoutflags(1B) + 最短 ULEB128 w/h + LSB-first 载荷位流 + 末 4B CRC32/ISO-HDLC u32LE；CRC 覆盖 `stream[0 .. total-4)`。w/h ∈ 1..65536；raw `<= 0xFFFFFFFF`；整帧末尾补零一次，末载荷字节未用高位必须为 0；总长由语法确定 `H + ceil(p/8) + 4`。

## 2. flags 分类（正式构建，256 项枚举见 results/flags256.csv）

| 分类 | layoutflags | formal `StreamDecoder::feed` 5B 头 | formal `RowEncoder::plan/begin` | `RgbStreamDecoder::feed` 5B 头 | `RgbRowEncoder::plan` |
|---|---|---|---|---|---|
| 正式平面 | `0x01` I420、`0x15` YUVA420P | `NEED_MORE`（继续解析） | `OK` | `ERR_UNSUPPORTED` | `ERR_ARG` |
| 合法未支持（对平面入口） | `0x00` RGB24、`0x24` RGBA32 | `ERR_UNSUPPORTED` | `ERR_ARG` | `NEED_MORE`（继续解析） | `OK` |
| 其余 252 项 | 含 `0x04`、`0x05`、`0x0D` 等 | `ERR_FLAGS` | `ERR_ARG` | `ERR_FLAGS` | `ERR_ARG` |

- lead 确认口径：`RowEncoder::plan/begin` 非 `0x01/0x15` 统一 `ERR_ARG`（与 review patch 一致），仅要求 OK 集合 = `{0x01, 0x15}`；`formalFlagsStatus(f)` 提供 256 分类器（`OK` / `ERR_UNSUPPORTED` / `ERR_FLAGS`），`rgbFlagsStatus(f)` 为 RGB 入口对应分类器。
- 解码器在 `feed` 收到第 5 字节即分类并进入失败（粘滞、不 commit）；`check_flags256` 用真实空闲 decoder 状态喂 5B 头 `{'Q','N','C','2',f}` 枚举 256 项，差异 0。
- 已知旧 magic（QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT）→ `ERR_LEGACY`；其他非 QNC2 → `ERR_MAGIC`。
- 对照构建（仅 `stream13_controls_test`）：定义 `QNC2_STREAM13_CONTROLS` 后 `flagsSupported` 额外含 `0x05`/`0x0D`，旧单测 2,594 保持；正式二进制禁止定义该宏、禁止与对照目标文件混链。

## 3. 公共 API（`stream13_codec.hpp`，namespace `stream13`）

仅依赖 C++14 标准头 `cstddef/cstdint/cstring/new`；核心不使用 STL 容器/异常/堆调用；`new (ptr) T()` 仅出现在静态 `attach()`（placement new，非分配）。

### 3.1 状态与错误

`enum Status { OK=0, NEED_MORE=1, ERR_ARG=2, ERR_IO=3, ERR_CAPACITY=4, ERR_MAGIC=5, ERR_LEGACY=6, ERR_FLAGS=7, ERR_DIMENSIONS=8, ERR_LIMIT=9, ERR_TRUNCATED=10, ERR_TRAILING=11, ERR_PADDING=12, ERR_CRC=13, ERR_GRAMMAR=14, ERR_BITS=15, ERR_PREFIX=16, ERR_RUN=17, ERR_UNSUPPORTED=18, ERR_OVERFLOW=19 }`。`ByteSink { void* ctx; bool (*write)(void*, const uint8_t*, size_t); }`；回调 false → `ERR_IO`，不得重入 codec。

### 3.2 正式平面 `RowEncoder` / `StreamDecoder`（与 stream12 合同相同）

- `RowEncoder::plan(Profile,w,h,staged,outputStageBytes,&p)`：仅 `0x01/0x15` 返回 `OK`；其它 profile（含 `0x00/0x24/0x04/0x05/0x0D` 等）返回 `ERR_ARG`；w/h=0 → `ERR_DIMENSIONS`；>65536 或 raw>0xFFFFFFFF → `ERR_LIMIT`。
- `RowEncoder::begin`：同样仅 `0x01/0x15` 成功（其余 `ERR_ARG`）；`staged=true` 需要 `history>=65,536` + `prefixStage>=4,608`，`staged=false` 只需 history；`outputStage` 可选。逐行 `push_row(row,pw)`，交付顺序 Y→U→V→(A)；`finish()` 写 CRC 尾。外部单读 `externalReads==raw_bytes`；导出/重放两种变体输出逐字节相同。
- `StreamDecoder`：`begin(ws, mode)`；`feed(data,len)` 任意切分，只有 `NEED_MORE` 或错误；`finish()` 唯一 commit 点。`DecodeWholeRaw` 直接写调用方整幅 raw（tentative）；`DecodeRowSink` 写调用方单行 scratch + 65,536 B history，每行完成回调 `rowSink`（tentative，不可撤回）。`inputScratch>=1,024`；`maxRawBytes` 可作资源上限。错误分类与 stream12 相同（`ERR_MAGIC/LEGACY/FLAGS/UNSUPPORTED/DIMENSIONS/LIMIT/TRUNCATED/TRAILING/PADDING/CRC/GRAMMAR/BITS/PREFIX/RUN/CAPACITY/IO/ARG/OVERFLOW`）。
- 详细语法/位级语义/状态机继续只读引用：[container10/FORMAT.md](../container10/FORMAT.md)、[yuva11/FORMAT.md](../yuva11/FORMAT.md)、[yuv9/FORMAT.md](../yuv9/FORMAT.md)、[yuva10/FORMAT.md](../yuva10/FORMAT.md) 与 [c99ref12/FORMAT.md](../c99ref12/FORMAT.md)；本层未改动。

### 3.3 RGB/RGBA 流式入口（P1，新增独立类）

```cpp
enum RgbProfile : uint8_t { RgbProfile_Rgb24_0x00 = 0x00u, RgbProfile_Rgba32_0x24 = 0x24u };
struct RgbEncodeStats { rows, groups, gwGroups, runGroups, maskGroups, copyGroups, tailPixels;
    externalReads, histCompareLoads, histStores; qoiIndex/qoiDiff/qoiLuma/qoiRgb/qoiRef17/qoiRef40/qoiTab2;
    payloadBits, payloadBytes, padBits, headerBytes, totalBytes; };
struct RgbEncodeWorkspace { uint8_t* history; size_t historyCapacity;  // 必需 >= 49,152 B
    uint8_t* outputStage; size_t outputStageCapacity; };                // 可选
struct RgbEncodePlan { alignment,totalBytes,stateOffset,stateBytes,historyOffset,historyBytes,outputStageOffset,outputStageBytes; };
class RgbRowEncoder {
    static Status plan(RgbProfile, uint32_t w, uint32_t h, size_t outputStageBytes, RgbEncodePlan*);
    static RgbRowEncoder* attach(void* block, size_t blockBytes, const RgbEncodePlan&);
    Status begin(RgbProfile, uint32_t w, uint32_t h, const ByteSink&, const RgbEncodeWorkspace&);
    Status push_row(const uint8_t* row, size_t len); // len == w*ch
    Status finish(); const RgbEncodeStats& stats() const; ... };
struct RgbDecodeInfo { layoutflags,width,height,headerBytes,rawBytes,payloadBits,payloadBytes,totalBytes,
    rows,groups,gwGroups,runGroups,maskGroups,copyGroups,tailPixels; };
typedef DecodeWorkspace RgbDecodeWorkspace;  // 字段复用：output/outputCapacity, history/historyCapacity, rowSink, inputScratch/..., maxRawBytes
class RgbStreamDecoder {
    static Status plan(RgbProfile, DecodeOutputMode, uint32_t maxWidth, DecodePlan*);
    static RgbStreamDecoder* attach(void* block, size_t blockBytes, const DecodePlan&);
    Status begin(const RgbDecodeWorkspace&, DecodeOutputMode);
    Status feed(const uint8_t* data, size_t len); Status finish();
    bool committed() const; bool finished() const; Status error() const; const RgbDecodeInfo& info() const; ... };
```

- `RgbRowEncoder::plan/begin`：仅 `0x00/0x24` 成功；其它 profile（含 `0x01/0x15`、`0x04/0x05/0x0D` 等）→ `ERR_ARG`；w/h=0 → `ERR_DIMENSIONS`；>65536 或 raw>0xFFFFFFFF → `ERR_LIMIT`。`history` 始终要求 ≥49,152 B（即使 `rowBytes` 超过 49,152，此时 COPY_UP 不参与且不写历史）；`push_row` 每行一次，`len==w*ch`；行缓冲只在调用期间借用，返回后调用方可立即覆盖（测试有立即毒化行缓冲）。`outputStage` 语义同平面编码器；`finish` 补末字节零位并写 4B CRC 尾。
- `RgbRowEncoder` 对所有完整 8 像素组按 c99ref12 的四模式逐组选择：GW8（前缀 0）/ 长 RUN（10）/ MASK+QOI（110）/ COPY_UP（111）；行尾 `w%8` 像素直写（RGB 24 bit；RGBA 1 bit + 可选 QOI 码字）。编码器状态=对象内 `color[64]`（256 B，RGB 初值 0xFFFFFFFF、RGBA 初值 0；RGBA 初值 0 即合法透明黑并按 c99ref12 处理）、`tab2[256]`（1,024 B）、`hint[64]`（64 B）、`prev`（RGBA 初值 0x000000FF，RGB 初值 0），以及显式 workspace 的 49,152 B 上一行历史（仅当 `rowBytes<=49,152` 用于 COPY_UP）。**没有隐藏整幅缓冲**；pending RUN 限于行内 1..256 组，跨组/行状态有界。
- `RgbStreamDecoder::plan`：`DecodeWholeRaw` → row/history 0；`DecodeRowSink` → `rowBytes=maxWidth*ch`、`historyBytes=49,152`、`inputScratchBytes=1,024`。`begin`：`inputScratch>=1,024`；RowSink 需 `rowSink.write`、`output`（行 scratch，容量≥头中 `w*ch`）、`history>=49,152`；WholeRaw 需 `output`（容量≥rawBytes）。头完成后才按 w/h 校验容量；失败不写输出/不回调。
- **逐 token 流式**：解码器把输入按“一个完整组 token / 一个行尾像素 token”（或 RUN/COPY 令牌）为单元解析；未到齐的 token 用对象内临时 QOI 状态副本重算，不写半块、不修改持久状态、不推进 bit 偏移；到齐后才写输出、更新 QOI 状态、提交 CRC/游标。因此可在前缀位、GW8 通道位、MASK 码字中、RUN 计数字节、COPY_UP 前缀、载荷/尾/CRC 任意字节处切断，后续 `feed` 正确恢复。最大 token 上界：MASK = 3+8+8×40=331 bit（RGBA），加字节内偏移 ≤7 → 43 B；`inputScratch=1,024 B` 余量充足。
- **tentative/commit**：与平面解码器同一状态机 `HEADER→PAYLOAD→TAIL→COMPLETE`；`feed` 永不返回 OK/永不 commit；只有 `finish()` 返回 OK 才 `committed=true`。`DecodeWholeRaw` 直接写调用方整幅 raw（tentative）；`DecodeRowSink` 每行完成回调 `rowSink`（tentative，CRC 失败时也可能已回调全部行，调用方必须按 committed/finish 判断）。CRC 失败时输出可能已是完整 raw，但未提交。
- **文法与错误**：COPY_UP 在 `y==0` 或 `rowBytes>49,152` → `ERR_PREFIX`；RUN 的组数超出当前行剩余完整组（`n>remaining`）→ `ERR_RUN`；QOI 保留码字/未初始化 INDEX（RGB）/tab2 索引不匹配 → `ERR_GRAMMAR`；截断 → `finish` 报 `ERR_TRUNCATED`；尾随 → `ERR_TRAILING`；未用高位非零 → `ERR_PADDING`；CRC 错 → `ERR_CRC`；容量不足 → `ERR_CAPACITY`；`feed` 错误粘滞。解码器只拒结构非法，不强制最短编码（例如全 prev 的组用 MASK 而非 RUN、或可由 COPY_UP 表示的组用 GW8/MASK，均为合法流，见单测）。
- **与 c99ref12 的位级绑定**：载荷语法/QOI 码字选择/颜色表与第二表及 hint 17-bit 引用/40-bit RGBA 直写/COPY_UP 的 49,152 B 行预算/GW8 变换域和宽度码/tail 行为，以 `../c99ref12/qoi_next.h` 的 `qn_rgb_put`/`qn_rgb_get`/`qn_code`/`qn_gpix` 为准。本层未新增任何码字或解码操作码；实际 RGB59/RGBA119/25/4 流逐字节对拍 c99ref12 qnref（见 REPORT）。

## 4. workspace 与内存（实测 x86-64 WSL GCC 16.2.1 `-std=c++14 -O2`，见 results/workspace.csv）

| 项 | 实测字节 | 说明 |
|---|---:|---|
| `sizeof(RowEncoder)` | 456 | 平面 encoder state（同 stream12） |
| `sizeof(StreamDecoder)` | 408 | 平面 decoder state（同 stream12） |
| `sizeof(RgbRowEncoder)` | 1,696 | 含 QOI `color/tab2/hint/prev`、位写器、stats；无内嵌历史 |
| `sizeof(RgbStreamDecoder)` | 1,664 | 含 QOI 状态、头/CRC/游标、DecodeInfo；无内嵌历史/输入 |
| `RgbEncodePlan` RGBA 65536×64 + outputStage 4096 | 54,944 | state 1,696 + history 49,152 + outputStage 4,096（对齐） |
| `RgbDecodePlan` WholeRaw RGBA | 2,688 | state 1,664 + inputScratch 1,024 |
| `RgbDecodePlan` RowSink RGBA maxW=65536 | 313,984 | state + scratch 1,024 + row 262,144 + history 49,152 |
| 平面 EncodePlan/DecodePlan | 同 stream12 | 例如 Yuva0x15 staged+ostage 74,696；whole 1,432；rowSink maxW65536 132,504 |

**不要把总内存写成对象 sizeof**：RGB/RGBA 编码另需 49,152 B 历史（调用方）+ 可选 outputStage；解码 RowSink 另需 `w*ch` 行 scratch + 49,152 B 历史 + 1,024 B 输入暂存；WholeRaw 另需调用方整幅 raw。`sizeof/plan` 是 ABI 相关实测，不跨平台保证；接口容量下限（49,152/1,024/≈）才是合同。

**零隐藏堆**：核心头无 `malloc/calloc/realloc/free/new/delete`（除 attach 的 placement new）、无 STL 容器、无变长栈数组；RGB 解码 token 的局部结构为固定大小（`RgbQoiState` 约 1.4 KB + 8×4 像素数组）。测试在 codec 调用区间覆写全局 `operator new/new[]` 并断言 0 次/0 B（实际与合成运行均验证）。

## 5. 范围外与未完成（明确）

- **不新增解码操作码/压缩机制**：仅复用已定 0x01/0x15 与 c99ref12 的 0x00/0x24 语法；4:2:2/4:4:4、packed/hybrid gap8 未实现。
- **无性能/吞吐/RSS/周期结论**：本原型使用逐位读写/逐位 CRC；运行时间只作复跑记录。最终性能计时结论仅由 perf13 给出；本目录不声明速度比较。
- **无 SIMD/CUDA/多线程**；单对象非线程安全，不同对象可各自使用独立 workspace；未做 AArch64/其他编译器实测。
- **数据集**：RGB59（round8 holdout 旧设计集）、RGBA119（旧 45 + 第十轮 74）、RGBA25（第十一轮 25）、round12 的 4 项、YUVA119、I420 320（review-rate8 306 + round9 video 14）均为设计/回归集，**不是新留出**；原始流只放 ignored `build-stream13`。
- **未集成正式库/规范**；QNC2 规范文档与 c99ref12 均未改；QNC2 外壳/CRC/padding 规则保持。
