# mem10：flags7 固定 64 KiB 历史与单行原位原型设计

状态：**研究原型，未冻结、未改正式 codec**。本目录只验证第九轮 review-rate9 “内存与代码预算”段给出的思路；不修改 `yuv9/`、`alpha9/`、`yuva10/`、`c99ref/`，也不代表 lead 已放宽任何原约束。原型源码 [fixed_mem_codec.hpp](src/fixed_mem_codec.hpp)，驱动 [mem10_tool.cpp](src/mem10_tool.cpp)，实测见 [REPORT.md](REPORT.md)。

## 1. 结论与范围

- **固定历史可行**：`w <= 65536` 时，一个 **65,536 B** 的历史行窗口足够；Y/U/V/A 按顺序处理并复用同一块窗口（U/V 宽 `cw=ceil(w/2)`，Y/A 宽 `w`）。原型同时实现并实测了 YUV9 flags7 三平面（QNY9 v2 / I420）与 YUVA10 四平面（QNA9 v2 / layout 1 / flags 7，按 `yuva10/FORMAT.md` 冻结语义）。
- **各接口不同**：整图编码/解码都是零行历史；逐行解码可以在调用方一行输出缓冲内原位更新（解码器自有历史 0）；逐行借用行编码只需要一行历史，但“严格每个当前行样本只读一次”还需要一块**行 payload 排序暂存**（最坏 67,584 B，是输出暂存，不是历史）；自持当前行的 pull 编码需要两行（2w，w=65536 为 131,072 B）。
- **不能称总内存恒定**：历史 64 KiB、行排序暂存（0 或最多 67,584 B）、输出 bit 暂存（实现选择，例如 65,536 B；也可为 0）、对象状态（184–352 B）以及调用方输入/输出/码流缓冲，全部单列。见 §6。
- **严格一次读取与行首 COPY_ROW 的张力**：flags7 的 COPY_ROW 位在每行 payload 之前，而整行是否相等要到行尾才知道。借用行 + 一行历史 + 不重读当前行样本时，必须先把本行已编码 payload 暂存到比较结束（行排序暂存）。否则就要接受两遍读（比较+编码）或让调用方提供行相等提示（原型未实现提示接口，属未来格式/API选择）。见 §5。

## 2. 格式前提（只读引用）

- YUV9 flags7：`QNY9` v2、layout 0、flags 7（短尾 GH、标签14截断 Rice、整行 COPY 全开）、20 B 头 + payload + 12 B 尾，CRC-32 覆盖 `[0,total-4)`，尾含 `payload_bits` u32、`total_bytes` u32、CRC u32。
- YUVA10：`QNA9` v2、layout 1、flags 7、header_bytes 20、header_crc32 覆盖前 16 B、20 B 头 + 12 B 尾（`payload_bits` u64、`payload_crc32` 覆盖全部 payload 整字节含零补位）；四平面 Y(W×H)→U(cw×ch)→V(cw×ch)→A(W×H)。
- 两种格式的每平面语法完全相同，只差容器头和平面数；原型只用 flags7，YUV9 的其它 flags 组合被拒绝（`unsupported_flags`）。格式权威定义仍是 `yuv9/FORMAT.md` 与 `yuva10/FORMAT.md`；本文件只描述原型如何满足内存约束。

## 3. 行状态、上下界与不变量

### 3.1 行 payload 上界（输出排序暂存的容量依据）

对 flags7 的每个完整 16 样本块，任何合法 GH 候选都含 4 bit 标签与至多 16×8 数据位，即 **≤132 bit**；UP 只在 `H_U+5 < H_L` 时被选，所选 UP 总长严格小于所选 LEFT，绝不会超过 132 bit。短尾 n（1..15）≤ `4+8n` bit（n=15 时为 124 bit）；零残差 RUN 的令牌不重于所替代的完整块。因此排除行首 COPY_ROW 位后：

`maxRowPayloadBits(w) = 132*(w/16) + (w%16 ? 4+8*(w%16) : 0)`

在 `w<=65536` 上其最大值在 w=65536：`132*4096 = 540,672 bit = 67,584 B`。原型 `kMaxRowStageBytes=67584` 由此而来；`stage_exact_maxresid_*` 用每样本相邻差 ±128（zigzag 255，每个完整块强制 132 bit）实测撞满 67,584 B。

### 3.2 逐行解码的单行原位不变量

设调用方给 `row` 为当前平面的一行缓冲，容量 ≥pw，并在同一平面的相邻调用间保持不变。进入 `next_row` 时 `row` 保存上一行重建值（同一平面 y>0）；对本行：

- `y==0`：不读 `row` 的旧内容；LEFT 的块首预测为 0，RUN 在 x=0 的常量也是 0。整个 pw 都会被写入。
- `COPY_ROW=1`：**不写 row**，它已经等于上一行；只消费 1 bit。
- `UP`：对每个位置 x+i，先读旧的 `row[x+i]`（上一行同位置）再加残差，然后把新值写回 `row[x+i]`。每次只影响当前 i，后面的 x+i 仍是旧值。
- `LEFT`：用 `prev` 局部量继续，块首 `x==0` 用 0，否则读刚写好的 `row[x-1]`。
- `RUN`：x==0 的常量为 0，否则为刚写好的 `row[x-1]`；把后续整块填成该常量。
- 短尾 GH 与完整块同一套 `decodeGhBody`；UP 短尾也先读旧 `row[x+i]`。

因此整帧只需 **一个行缓冲**：要么是调用方的输出行（解码器自有历史 0），要么是由解码器/调用方提供的固定 65,536 B 窗口（`decodeToSink`，输出行另拷给调用方 sink）。原型 `RowDecoder` 在 `y>0` 传 `above=row`（同一指针），`y==0` 传 `nullptr`，`decodeWhole` 则传输出中真实的上一行 `cur-pw` 并把 COPY_ROW `memcpy` 到当前行。

### 3.3 借用行编码的一行历史更新不变量

`BorrowedRowAccess` 只有一行 `hist[0..w)`。在 `encodeRowPayload` 的样本循环中，对每个位置 i：
1. 从调用方当前行**只读一次** `s = sample(i)`；
2. `a = above(i,s)` 先取旧 `hist[i]`，再把 `s` 写入 `hist[i]`；
3. 用旧 `a` 与 `s` 计算 UP 残差及整行相等位；用局部 `prev` 计算 LEFT 残差。

行结束时 `hist` 已是当前行。若整行相等，则丢弃本行暂存并写 COPY_ROW=1；否则写 0 并把暂存 payload 追加进输出。不读回、不预读后续行。y=0 时虽不使用旧 `a`，仍会把当前行写入 `hist` 供下一行使用；换平面后 y=0 会完整覆盖 `hist[0..pw)`，旧平面数据不会被读取（U/V 更窄，只覆盖前 cw 字节）。

## 4. 原型接口（各入口与内存语义）

所有接口在 `namespace mem10`，核心不分配堆；缓冲由调用方提供（`EncodeWorkspace` 或参数）。以下签名略有简化，以源码为准。

### 4.1 整图入口（零行历史）

```cpp
EncodeStats encodeWhole(Container fmt, const uint8_t* raw, size_t rawLen,
    uint32_t w, uint32_t h, ByteSink& sink,
    uint8_t* rowStage, size_t rowStageCap,
    uint8_t* outBuf, size_t outBufCap, bool strictOnce = true);
DecodedInfo decodeWhole(const uint8_t* stream, size_t size,
    uint8_t* out, size_t outCap);
```

- `encodeWhole`：直接以 `cur-pw` 引用输入上一行（不拷贝历史行）。`strictOnce=true` 为每个当前样本读一次并把本行 payload 暂存在 `rowStage` 直到相等已知；`strictOnce=false` 先 `memcmp` 再编码，无行暂存但非严格一次读取，仅作内存/读取对照。
- `decodeWhole`：输出整幅由调用方提供；上一行就是 `out` 中已重建的上一行 `cur-pw`。COPY_ROW 用 `memcpy(cur,up,pw)`；其余块直接写入输出当前行。无额外行缓冲。

### 4.2 逐行借用当前行的编码器（一行固定历史）

```cpp
struct EncodeWorkspace {
    uint8_t* history; size_t historyCap;   // 一行历史；w<=65536 用固定 65,536 B 窗口
    uint8_t* rowStage; size_t rowStageCap; // strictOnce 时的行 payload 排序暂存（<=67,584 B）
    uint8_t* outBuf; size_t outBufCap;     // 可选输出 bit 暂存；0 表示无缓冲 sink 写入
    bool strictOnce;
};
RowEncoder::begin(Container, uint32_t w, uint32_t h, ByteSink&, const EncodeWorkspace&);
RowEncoder::push_row(const uint8_t* row, size_t len); // 每个 Y/U/V[/A] 行按顺序调用一次，len==pw
RowEncoder::finish();
```

- `strictOnce=true`：走 §3.3，`sample()` 每个位置恰好一次；行首相等位在 `rowStage` 完成后才写，随后把暂存 bit 追加到 `outBuf`/sink。`rowStageCap` 必须 ≥ `maxRowStageBytes(w)`，否则 `begin` 直接 `row_stage_capacity`。
- `strictOnce=false`：`memcmp` 决定 COPY_ROW；非复制行再调用 `encodeRowPayload`（同一行第二遍读），无 `rowStage` 需求；这是对照，不满足严格一次读取。
- `historyCap` 只要求 ≥w；原型测试用容量恰为 65,536 B 的固定窗口，w=64 时只写前 64 B，但容量仍固定 65,536 B（不按宽度缩小，符合“历史大小独立于宽度”）。

### 4.3 自持当前行的 pull 编码器（两行）

```cpp
OwnedRowEncoder::begin(Container, w, h, ByteSink&,
    uint8_t* rowA, size_t capA, uint8_t* rowB, size_t capB,
    uint8_t* outBuf, size_t outBufCap);
OwnedRowEncoder::push_row_from(RowSource& source); // 内部 read(cur, pw) 一次
OwnedRowEncoder::finish();
```

`prev` 与 `cur` 两个行缓冲交替；`source.read` 每行恰好调用一次（外部样本交付一次）；复制到自己的 `cur` 后，比较和编码会两次遍历内部 `cur` 副本。它需要两行（2w）而非一行固定窗口；没有行暂存，输出直接写 `outBuf`/sink。若严格要求“每一次内存访问都只读一次”，此模式不算；若“读取一次”指调用方 RowSource 边界，则外部满足（`owned_source_read_once` 自测）。

### 4.4 逐行解码与仅历史所有权变体

```cpp
RowDecoder::begin(const uint8_t* stream, size_t size); // 解析并校验整个容器后才可 next_row
uint32_t RowDecoder::next_row(uint8_t* row, size_t rowCap); // 返回本次 pw；原位更新 row
RowDecoder::finish(); // 必须恰好消费全部行/位
DecodedInfo decodeToSink(const uint8_t* stream, size_t size, ByteSink& out,
                         uint8_t* history, size_t historyCap);
```

- `RowDecoder` 本身**没有历史数组**：`row` 由调用方提供并在同一平面相邻行之间保持。传入一个固定的 65,536 B 缓冲即可覆盖所有 `w<=65536` 的 Y/U/V/A 平面并原位复用；这就是“历史固定 64 KiB、输出行兼历史”。调用方若要保留上一行之外的旧输出，必须自己拷出，因为下次 `next_row` 会覆盖它。
- `decodeToSink` 是同一原语的“解码器/工作区自有固定窗口”版本：拿一个 65,536 B 历史窗口就地重建当前行，再把完成行 `out.write(history,pw)` 给调用方 sink/output；窗口可跨平面重复使用。它适合“输出缓冲另有一行/整幅、希望历史窗口固定”的接口。

## 5. 严格一次读取、行首 COPY_ROW 与不可省的行排序暂存

- 在严格模式下，`encodeRowPayload` 对当前行的唯一访问入口是 `RowAccess::sample(i)`，每位置调用一次；`WholeRowAccess`/`BorrowedRowAccess` 的可选 `reads` 计数器在每次 `sample` 时 +1。自测 26/26，其中 w=37,h=3 的混合样本：整图/借用行 strict 都是 187 B = raw 大小，twopass 借用行为 299 B（memcmp+编码）；分配审计的 `read_audit.csv` 共 36 组（含 w=65536 mixed/flat0/rowcopy）严格模式全部等于 raw 字节数。
- 必须强调的结构性事实：flags7 的 `COPY_ROW` 1 bit 在行首，而在读到该行最后一个样本前无法知道整行是否相等。只留一行历史且不重读调用方当前行时，必须先把行 payload 写入暂存（最大 67,584 B），比较结束再决定写 1（丢弃 payload）还是写 0 并提交暂存。这不是历史行，不随高度增长，但确实是宽度相关上界的输出暂存；**不能把它从内存表中删掉后宣称“只有 64 KiB”**。
- 不采用行暂存时有两条替代：
  1. 两遍读（先比较后编码）——原型 `strictOnce=false`；读取计数器显示 mixed w=65536,h=2 YUV9 为 262,144 B（raw 196,608），YUVA10 为 458,752 B（raw 327,680）；flat0 全复制行时为 raw 大小（只比较，不编码）。
  2. 自持当前行（pull，两行）——外部 RowSource 读一次，内部当前行副本被比较与编码两遍读。
  3. 若未来由调用方传入 row-copy 提示或把行位改到行尾，可省行暂存；这会改 API/格式，原型未实现，也不是本轮冻结内容。
- 整图 strict 同样用了行暂存（因为行位仍在前）；整图 twopass 则不需要行暂存。整图输入已在调用方内存，因此两种都仍是零行历史。

## 6. 缓冲归属、峰值与分配核算（实测）

表中 w=65536；`对象` 为 `sizeof`，`必需缓冲` 包含调用方为编解码器预留的行工作缓冲。详见 [results/workspace.csv](results/workspace.csv) 与 [results/sizeof.csv](results/sizeof.csv)。

| 接口 | 固定历史 | 行工作缓冲 | 行排序暂存（输出） | 输出 bit 暂存 | 对象 sizeof | 必需缓冲+对象 | 备注 |
|---|---:|---:|---:|---:|---:|---:|---|
| 整图 encode strict | 0 | 0 | 67,584 | 65,536 | 0 | 133,120 | 直接引用输入 `cur-pw`；输入 raw/输出 stream 调用方所有 |
| 整图 encode twopass | 0 | 0 | 0 | 65,536 | 0 | 65,536 | 读两遍，非严格一次 |
| 借用行 encode strict | 65,536 | 0 | 67,584 | 65,536 | 352 | 199,008 | 固定历史窗口可复用 Y/U/V/A；行暂存为输出排序 |
| 借用行 encode twopass | 65,536 | 0 | 0 | 65,536 | 352 | 131,424 | 非复制行读两遍，非严格一次 |
| 自持行 encode（pull） | 0 | 131,072（2w） | 0 | 65,536 | 280 | 196,888 | 两行非固定；外部源读一次、内部当前副本两遍 |
| 逐行 decode 原位 | 0 | 65,536（调用方输出行） | 0 | 0 | 184 | 65,720 | 解码器自有历史 0；该行兼作输出与唯一历史 |
| 逐行 decode owned-history | 65,536 | 0 | 0 | 0 | 184 | 65,720 | 固定窗口原地重建，完成后拷给调用方 sink |
| 整图 decode | 0 | 0 | 0 | 0 | 0 | 0 | 上一行即调用方输出 `cur-pw`；输出 raw 调用方所有 |

（整图函数各接口的栈上局部量为 `BitReader/ParsedStream/DecodedInfo` 等小对象，见 `sizeof.csv`；未计作行历史。）

- **核心堆分配实测 0 次/0 B**：`mem10_tool audit` 在 w=64 与 w=65536、h=2、两种容器上，对八个接口在 `operator new` 计数开启期间调用；32 行 `workspace.csv` 全部 `core_new_calls=0, core_new_bytes=0`。所有 raw/输出/码流/窗口/暂存缓冲均在计数前由夹具预分配。
- **固定历史不随宽度缩小**：w=64 的借用行 strict 中 `history_bytes=65536` 保留，`history_touched_bytes=64`（只使用前 64 字节）；w=65536 时 touched=65536。w=64 行暂存容量同样是固定 67,584，实测 h=2 mixed 只用到 66 B；w=65536 实测用到 67,584。
- **输出 bit 暂存是选择**：`outBufCap=0`（无缓冲 sink 写入）与 1、7、4096、65536 的流逐字节相同（自测 `out_stage_variants_*`）；生产可选任意容量。表中以 65,536 B 例；它是输出 bit 暂存，不是历史。
- **只读常量**：`Crc32::table()` 为全局静态 256×u32=1,024 B（另有静态初始化守卫），共享、不随帧/实例分配，也不属于堆申请；`sizeof` 常量表见 [results/sizeof.csv](results/sizeof.csv)。
- **调用方缓冲另计**：整图 raw（YUV9 3/2 wh；YUVA10 的 Y+U+V+A）、整图输出 raw、输出 stream、sink 目标、原位解码的一行输出缓冲、外部目标行、夹具的 `std::vector` 不计入上表核心；它们的实际大小见 REPORT 矩阵和数据布局。
- **CRC 完成前暂存**：`decodeWhole` 与 `RowDecoder::begin` 均先完成整个容器的长度/CRC/头字段校验（YUV9 全流 CRC；YUVA10 header CRC + payload CRC），通过后才写任何输出字节；解码器没有 CRC 暂存缓冲。尾/补零等校验也先于输出。若载荷在 CRC 通过后语法非法，已写出的输出可能是部分结果，调用方必须丢弃；原型不提供回滚副本。真正的增量输入/校验后提交不是本原型的范围（容器10/container9 的方向）；在未校验前调用方看到的行只是 tentative，绝不能被描述为解码器已承诺输出。

## 7. 边界、可行范围与局限

已实测：
- w 集合 1,2,3,4,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1024,2047,4095,4096,4097,8191,8192,16383,32767,32768,65535,65536；h 为 1/2/3/5（w≤1024）或 1/2/3；5 种图案（mixed、flat0、flat255、rowcopy_up、maxresid）；两种容器，共 1,330 例，全部通过（字节等价参考、三种解码回环、读取计数、参考解码回环）。
- height=1、奇数宽高、w=65536 的各种边界均在上述集合内；`w=65536, maxresid` 在 YUV9 与 YUVA10 的行暂存峰值均实测 67,584 B（含 h=1 及多行 h=2/3）。
- **可行范围**：`1<=w<=65536`；高度不占额外行缓冲，仅受 32-bit/`kMaxRawBytes=256 MiB` 与容器维度限制（原型 YUV9 h≤65536、YUVA10 h≤1<<24）。`w>65536` 在原型 `checkedRawBytes` 直接 `dimension_limit`。若保持一行固定 64 KiB，更大宽度需要分段/新格式，不在本轮。
- **局限**：只支持 flags7（两种容器）；不提供增量解析/边收边提交；错误码是原型级 `CodecError.code`（负向自测 26/26，但未做完整 yuva10 错误分类穷举）；未测 RSS/性能/SIMD/CUDA（按任务不写这些结论）；`sizeof` 为 x86-64 g++ 构建值，其他 ABI 可能不同；夹具与参考 codec 的 vector 内存不属于核心。

## 8. 当前真实实现差距与给 c99ref10 的建议

- **当前 yuv9 参考**：`encodeI420`/`decodeI420` 各分配 `prevRow(g.width)`、`curRow(g.width)` 两个 `std::vector`，编码另有 `PayloadWriter` 64 KiB 内部缓冲；实测 w=65536 encode 3 次共 196,608 B（65,536+2w）、decode 2 次共 131,072 B（2w）。**alpha9/yuva10 参考**同样两行 + 64 KiB，实测 YUVA10 w=65536 encode 3 次 196,608 B、decode 2 次 131,072 B；都是宽度相关按需分配，核心内部有堆。
- **容器9 建议**的调用方 workspace `65,536+2w` / `2w` 仍随宽度增长；本原型未采纳该放宽，而是把“历史窗口”缩成固定 65,536 B，再把严格单遍所需的行排序暂存（最多 67,584 B）和输出 bit 暂存显式列入输出侧。
- **c99ref 当前参考**（只读核对）：`qoi_next.h` 声明“No file wrappers, streaming API, heap-free core”（27–36 行）；整图编解码直接引用输入/输出上下行（715–716、874–875 行），无行历史；但编码 `QnBW` 通过 `realloc` 动态增长整幅流（85–93 行），返回 `malloc` 的 stream，解码 `malloc` 整幅 raw（864 行附近）；所以它有零行历史，但不能称零堆，也没有流式 API。
- **建议 c99ref10**：若正式参考只做整图，就明确写“整图、零行历史；stream/raw 由宿主缓冲或 malloc，非零堆；流式未实现”，不要写成已满足流式固定内存；整图 strict 一次读需行暂存，twopass 不需但读两遍。若要做流式固定历史，直接用本原型的 `RowEncoder`（借行固定历史+行排序暂存）与 `RowDecoder`（原位，调用方行即历史）或 `decodeToSink`（自有固定窗口），并把 §6 的表按接口写进规范/行数预算；不要把 64 KiB 历史+67,584 B 暂存+输出 bit 暂存合称“总内存恒定”。是否采用本原型、是否放宽原约束仍由 lead 冻结。

## 9. 复现

在仓库根目录的 WSL 中运行 `bash research/qoi-next/mem10/src/run_all.sh`。脚本只写 `research/qoi-next/mem10/` 与 ignored 的 `bin/qoi-next-research/build-mem10/`；参考头以只读 include 方式引用 `research/qoi-next/yuv9/src/yuv9_codec.hpp` 与 `research/qoi-next/yuva10/`，YUVA10 实际流对照只读 `bin/qoi-next-research/build-yuva10/streams/`。全部原始流/编译物在 ignored build；结果在 [results/](results/summary.json)。
