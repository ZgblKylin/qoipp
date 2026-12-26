# mem10 报告：固定 64 KiB 历史、单行原位解码与输出暂存分列

任务：`task-52`（mem10），树 `tree-c5b3dc507eab6ee3`，基线 `ac9996f`。工作目录与格式依据：`review-rate9/REVIEW.md` 内存段、`yuv9/FORMAT.md`、`alpha9/FORMAT.md`、`container9/REPORT.md` 工作区段、`c99ref/qoi_next.h`；YUVA10 采用 `yuva10/FORMAT.md` 冻结的 QNA9 v2 / layout 1 / flags 7 四平面语义。**本轮不使用新留出集，45 项透明图与 306+14 项 YUV 都是回归集；本报告不做泛化或新样本宣称。**

本报告不含性能、吞吐、SIMD 或 CUDA 结论；这些没有测量。所有数字来自实际编写/编译运行的原型，原始数据、实际码流与编译物在 ignored 的 `bin/qoi-next-research/build-mem10/`（YUVA10 对照流只读引用 `bin/qoi-next-research/build-yuva10/streams/`），跟踪目录只放源码、设计、报告、小型 CSV/JSON/日志。

## 1. 结论（先说结果）

1. **固定 64 KiB 历史可行（在原型中实测达到）**：`w<=65536` 时只需一个 65,536 B 行窗口，按 Y→U→V→A（或 Y→U→V）顺序处理并复用；U/V 半宽、Y/A 全宽；w=65536 实测通过。整图编码/解码可以零行历史，逐行解码可以用调用方输出行原位更新（解码器自有历史 0）。
2. **但“严格一次读取的借用行 push_row”多一块输出排序暂存**：因为 flags7 的行首 `COPY_ROW` 位要等整行比较后才决定，单行历史下不重读当前行样本就必须暂存本行已编码 payload，最坏 **67,584 B**（540,672 bit，w=65536、每个完整块 132 bit 的 maxresid 图案实测撞满）。它是**输出暂存**，不是历史；另有可选的输出 bit 暂存（基准用 65,536 B，也可为 0）。**结论应写成：固定 64 KiB 历史可行；严格单遍借用行还需要行排序暂存最多 67,584 B，并另有输出 bit 暂存 65,536 B；不是总内存恒定 64 KiB。**
3. **当前 yuv9/yuva10 参考实现未改，原约束也未正式放宽**。原型是独立目录的研究代码；给 c99ref10 的建议是“整图可诚实标注零行历史+非零堆/流式未实现”，或按本报告的分接口表采用固定历史+显式暂存，由 lead 最终冻结。

## 2. 真实流回归结果

### 2.1 YUV9 flags7：306 项主集 + 14 项补充视频

| 项目 | 实测 |
|---|---:|
| 项数 | 320（306 主集 + 14 补充视频） |
| `all_ok` | **320 / 320** |
| 参考 flags7 流字节合计 / 发布列 `tailTagRow` 对账 | **618,928,187 B = 618,928,187 B** |
| 其中 306 主集期望合计 | **600,720,356 B**（与发布列一致） |
| 14 视频期望合计 | 18,207,831 B |
| raw 合计 | 2,078,679,780 B |
| 最大宽 × 高 | 7,641 × 9,598 |
| 五种编码模式字节合计（各自对参考逐字节相等） | 均为 618,928,187 B |
| 行数 / 复制行 | 1,047,336 / 29,602 |
| 真实流最大行暂存峰值（whole 或 row） | 4,157 B |

- 参考流由只读的 `yuv9::encodeI420(...,flags=7)` 生成，并核对 306+14 的逐项期望字节（`expected_match=320/320`）；每个参考流用参考解码器回环（`ref_decode_eq=320/320`）。
- 五种编码：整图 strict、整图 twopass、借用行 strict、借用行 twopass、自持行 pull；全部与参考流逐字节相同（`bytes_equal=320/320`），且字节数/位数/行/复制行统计一致（`stats_equal=320/320`）。
- 三种解码：整图零历史、逐行原位（调用方一行兼历史）、逐行 owned-history（固定 64 KiB），输出全部等于 raw（对应各列 320/320）；读取审计 `read_audit_eq=320/320`。
- 实际流已导出到 ignored `build-mem10/streams/yuv9/`：320 个 `.qny9-flags7` 文件，合计 618,928,187 B；SHA-256 清单 320 条在 [results/streams_sha256.csv](results/streams_sha256.csv)。逐项见 [results/matrix_yuv9.csv](results/matrix_yuv9.csv)。

### 2.2 YUVA10（QNA9 v2 / layout 1 / flags 7）：45 项回归集

| 项目 | 实测 |
|---|---:|
| 项数 | 45 |
| `all_ok` | **45 / 45** |
| 参考 flags7 流字节合计 / `review-rate9/alpha.csv` `yuva_flags7` 合计 | **14,344,293 B = 14,344,293 B** |
| raw 合计 | 115,244,290 B |
| 最大宽 × 高 | 3,840 × 2,048 |
| 五种编码模式字节合计（各自与参考逐字节相等） | 均为 14,344,293 B |
| 行数 / 复制行 | 88,942 / 20,421 |
| 真实流最大行暂存峰值 | 1,145 B |
| 与 yuva10 实际导出流逐字节对照 | **45 / 45 匹配**（SHA-256 逐项一致） |

- 参考编码用 `yuva10` 的 `qna9v2::encodeYuva10`（真实参考实现，不是本原型自身），另外与 yuva10 实际导出的 45 个 `*.qna9v2-yuva` 流逐字节/SHA 对照，`actual_match=45/45`；SHA 清单交叉检查 0 个不一致。
- 与 YUV9 相同的五种编码全部逐字节等价（`bytes_equal=45/45`, `stats_equal=45/45`），三种解码输出等于 raw（45/45），读取审计 45/45；参考解码器回环 45/45。
- 实际流（本原型按参考编码导出的 YUVA10 流）在 ignored `build-mem10/streams/yuva10/`：45 个文件合计 14,344,293 B；YUVA10 实际流在 `build-yuva10/streams/` 同为 45 个、14,344,293 B；清单见 [results/streams_sha256.csv](results/streams_sha256.csv)。逐项见 [results/matrix_yuva10.csv](results/matrix_yuva10.csv)。

### 2.3 合成边界（为最大宽度与奇窄边界补齐）

`mem10_tool boundary` 生成 1,330 例：
- 宽度 1,2,3,4,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1024,2047,4095,4096,4097,8191,8192,16383,32767,32768,65535,65536；
- 高度：w≤1024 用 1/2/3/5，其余用 1/2/3；
- 图案 mixed、flat0、flat255、rowcopy_up、maxresid；两种容器（YUV9、YUVA10）。

结果：**1,330 / 1,330 通过**（逐字节参考等价、统计一致、三种解码回环、参考解码回环、读取计数、峰值不超上界）。关键最大宽度数据点：**w=65536 的 maxresid 在 YUV9 与 YUVA10 的行暂存峰值均为 67,584 B**（`results/boundary.csv` 中 `w65536_maxresid_stage_peak_row=[67584]`），包括高度 1、2、3；例如高度 1 时没有 COPY_ROW/UP，高度 2/3 覆盖上下行。奇数宽高、w=1（三个/四个平面宽度为 1，cw=1）、h=1 均通过。

### 2.4 负向自测与容量边界

`mem10_tool selftest`：**26 / 26 通过**，逐项在 [results/selftest.csv](results/selftest.csv)。要点：
- 行暂存少 1 B（整图与借行）→ `row_stage_capacity`；历史缺失/不足 → `history_capacity`；`outBuf=null` + 非零容量 → `bad_out_stage`；行长度错 → `invalid_row_length`；未送完行就 finish → `incomplete_stream`；输出/行缓冲不足 → `output_too_small` / `row_buffer_too_small`；w=65537 → `dimension_limit`。
- YUV9 全流 CRC 翻转与 YUVA10 payload CRC 翻转在整图/逐行入口都被拒绝；截断/坏 magic/坏 flags（重算 CRC 后）也拒绝。
- 精确撞满行暂存：w=65536 maxresid 整图 YUV9 `stage_peak=67584`；YUVA10 四平面借用行 `stage_peak=67584, reads=196608=raw`。
- 输出 bit 暂存容量 0/1/7/4096/65536 五种设置（整图与借行）流均为同一 228 B 样例且逐字节相同。

## 3. 固定 64 KiB 历史的证据

### 3.1 w=65536、四平面复用

- 借用行 `RowEncoder`：`historyCap=65536` 的同一窗口依次处理 Y、U、V、A（YUVA10）；U/V 只触及前 cw=32768 B，A 重新覆盖全部 65,536 B；y=0 不读旧值，完整覆盖当前平面行宽。YUV9 三平面同理。边界测试中 w=65536 的 maxresid 对 YUV9（3平面）与 YUVA10（4平面）都得到 peak 67,584，且流逐字节等价参考、解码回环。
- 逐行解码 `RowDecoder` 用同一个 65,536 B 行缓冲跨 Y/U/V/A 原位重建；`decodeToSink` 用同一固定窗口并把每行拷给 sink；两者在 1,330 例与 320+45 真实流都回环（`dec_row_ip_eq`、`dec_owned_eq` 全 1）。
- 窄帧不会把固定窗口缩小：w=64 时 `workspace.csv` 的借用行 strict 仍是 `history_bytes=65536`，实际触及 64 B；这正说明“窗口大小与宽度无关”。代价是窄帧多付固定容量；是否值得由正式 profile 决定（本原型不替 lead 选）。

### 3.2 原位解码的具体正确性

- UP：`decodeGhBody` 的 `putSample` 先读 `above[x+i]`（即原位缓冲旧值）再写 `row[x+i]`；同一块不同 i 互不重叠，后续块尚未触碰；UP 不使用 LEFT 的 prev。
- LEFT：块首 `x==0` 用 0，否则 `row[x-1]` 是刚写好的新当前行；块内 prev 局部推进。
- RUN/零块：常量取 `x==0?0:row[x-1]`（新值）；memset 当前块。
- COPY_ROW：原位缓冲不动，等于已经保留上一行；整图解码时则把 `up` memcpy 到 `cur`。
- `y==0` 全部块不再依赖旧行；U/V 半宽也不会读到上一平面遗留的尾巴。所有实流与合成例都逐字节校验通过。

## 4. 编码读取一次语义（相等比较不重读样本）

| 模式 | 当前行样本访问（计数器实测） | 说明 |
|---|---|---|
| 整图 strict（`encodeWhole strictOnce=true`） | = raw 全部样本，一次 | 通过 `RowAccess::sample` 唯一入口；`reads` 计数 +1/次；上一行直接用 `up=cur-pw` |
| 借用行 strict（`RowEncoder strictOnce=true`） | = raw 全部样本，一次 | `BorrowedRowAccess::above(i,s)` 取旧历史后写入 s；样本循环无其它当前行访问；行 payload 暂存 |
| 自持行 pull（`OwnedRowEncoder`） | 外部 RowSource = raw 一次；内部 cur 副本被比较+编码两次遍历 | 两行 `prev/cur`；外部边界读一次，内部不是严格一次内存访问 |
| 整图/借用行 twopass（`strictOnce=false`） | 非复制行两次（memcmp + 编码）；复制行仅 memcmp 一次 | 仅作低内存对照，**不**满足严格一次；不提议作为严格合同 |

读取审计 [results/read_audit.csv](results/read_audit.csv)：36 组（两种容器 × 宽度 1/31/64/123/1000/65536 × mixed/flat0/rowcopy_up，h=2），`strict_ok=36/36`。代表值（w=65536,h=2,mixed）：
- YUV9 raw=196,608：whole strict=196,608，row strict=196,608，owned 外部=196,608；twopass row=262,144（>raw）。
- YUVA10 raw=327,680：whole strict=327,680，row strict=327,680，owned 外部=327,680；twopass row=458,752。
- flat0（除首行外都是 COPY_ROW）：twopass=raw 大小，说明它只在非复制行才重读；rowcopy_up/mixed 可看到重读增量。

**结构性限制**：flags7 的 COPY_ROW 位在行首，要在整行读完后才知道是否复制；只留一行历史且不重读当前行时，必须把本行 payload 暂存到已知相等（最坏 67,584 B），或让调用方提供行相等提示（未实现），或接受两遍读（非严格）。本原型用 `RowStage` 实现严格版本；这不是额外一行历史，但也不是零成本。

## 5. 内存与分配审计（核心 0 次堆分配）

### 5.1 各接口 w=65536 的缓冲账（含调用方为编解码器预留的行工作缓冲；对象另列）

| 接口 | 固定历史 B | 行工作 B | 行排序暂存 B | 输出bit暂存 B | 对象 B | 必需缓冲合计 B | 含对象合计 B |
|---|---:|---:|---:|---:|---:|---:|---:|
| 整图 encode strict | 0 | 0 | 67,584 | 65,536 | 0 | 133,120 | 133,120 |
| 整图 encode twopass | 0 | 0 | 0 | 65,536 | 0 | 65,536 | 65,536 |
| 借用行 encode strict | 65,536 | 0 | 67,584 | 65,536 | 352 | 198,656 | 199,008 |
| 借用行 encode twopass | 65,536 | 0 | 0 | 65,536 | 352 | 131,072 | 131,424 |
| 自持行 encode（pull） | 0 | 131,072 | 0 | 65,536 | 280 | 196,608 | 196,888 |
| 逐行 decode 原位 | 0 | 65,536（调用方输出行） | 0 | 0 | 184 | 65,536 | 65,720 |
| 逐行 decode owned-history | 65,536 | 0 | 0 | 0 | 184 | 65,536 | 65,720 |
| 整图 decode | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

口径说明：
- “必需缓冲合计”包含调用方需要为编解码器准备的行缓冲（包括原位解码那 65,536 B 的输出行）；**不含**整幅输入 raw、整幅输出 raw、编码输出 stream、sink 目标。原位解码的 65,536 B 同时就是调用方输出行，解码器自有缓冲只有对象 184 B；owned-history 解码的 65,536 B 是解码器/工作区窗口，行还要另拷给调用方输出。
- w=64 的同比数据见 [results/workspace.csv](results/workspace.csv)：固定历史仍保留 65,536 B（只触及 64 B）；行暂存容量固定 67,584（h=2 mixed 实测用到 66 B）；输出位暂存仍 65,536（可选择更小/0）；对象 sizeof 不变。自持行 w=64 的行工作为 128 B。
- 输出 bit 暂存是独立选择：`outBufCap=0/1/7/4096/65536` 的五个变体输出逐字节相同；表中用 65,536 B 例。若选 0，对应列可为 0（性能未测，不作结论）。

### 5.2 实测分配与对象大小

- `mem10_tool audit` 在 `operator new/operator new[]` 计数开启期间调用每个接口（夹具 raw、输出、sink、固定窗口在计数前已分配）：w=64 与 w=65536、YUV9 与 YUVA10、八个接口，共 32 行，**全部 `core_new_calls=0, core_new_bytes=0`**（[results/workspace.csv](results/workspace.csv)）。
- `sizeof`（x86-64 g++ 构建）：`RowStage=48`、`BitWriter=72`、`Crc32=4`、`StreamEncoderCore=112`、`RowEncoder=352`、`OwnedRowEncoder=280`、`RowDecoder=184`、`BitReader=56`、`ParsedStream=56`、`DecodedInfo=88`、`EncodeStats=88`、`DecodeStats=48`、`EncodeWorkspace=56`（[results/sizeof.csv](results/sizeof.csv)）。
- 全局静态 CRC 表 `Crc32::table()` 为 256×4=1,024 B，只读共享，不是每帧/堆申请；不把 `operator new` 0 次误写成“整个进程零内存”。

### 5.3 当前真实实现的分配（同法实测）

| 实现（只读参考，未改） | w=64 encode/decode | w=65536 encode/decode | 结构 |
|---|---:|---:|---|
| `yuv9_codec.hpp` 参考 | 3 次 65,664 B / 2 次 128 B | 3 次 **196,608 B** / 2 次 **131,072 B** | encode 两条 w 行 + 64 KiB `PayloadWriter`；decode 两条 w 行 |
| `yuva10` 当前参考 | 3 次 65,664 B / 2 次 128 B | 3 次 **196,608 B** / 2 次 **131,072 B** | 同两行+64 KiB，四平面复用两行 |

（`results/current_impl_alloc.csv`；reference 的向量和 64 KiB 输出缓冲是堆分配，由 core 调用内实测；整幅流/输出 sink 的目标内存是夹具预分配，不计入这些次数。`c99ref/qoi_next.h` 的整图参考是直接引用输入/输出上下行，但 `QnBW` 用 `realloc` 增长整幅流、输出 stream/raw 用 `malloc`，故不是零堆也无流式 API。）

## 6. 对 review-rate9 内存意见的逐条回复

| 第九轮意见 | 本原型实测/结论 |
|---|---|
| 整图编码可直接引用输入上一行 | 是：`encodeWhole` 零行历史，`cur-pw` 直接引用；strict 只用行排序暂存 + 输出暂存 |
| 整图解码可直接引用已重建输出上一行 | 是：`decodeWhole` 零行历史，COPY_ROW memcpy，UP 读 `cur-pw`；输出由调用方提供 |
| 逐行编码借稳定当前行只需一行历史 | 是（一行固定 65,536 B，复用），但严格一次读还需行首 COPY_ROW 的排序暂存 ≤67,584 B；否则需两遍读/提示 |
| 自持当前行两行足够 | 是：`OwnedRowEncoder` 2w=131,072 B（w=65536），无行暂存；外部源读一次，内部副本两遍 |
| 逐行解码一行原位更新：UP 读旧 x、LEFT 读新 x-1、COPY_ROW 保持历史行 | 是：`RowDecoder` 实现并逐项回环；解码器自有历史 0（调用方行兼历史）或固定 65,536 窗口版本 |
| 严格一次读取要审计比较与后续遍历 | 是：计数器证明 strict 每当前样本一次；twopass 的 mixed w=65536 读到 262,144/458,752 B（>raw）；详见 §4 |
| 输出暂存、行历史、调用方输入输出、CRC 前暂存分列 | 是：§5 表 + §5.1 口径；CRC 校验先于输出，无解码器暂存；未实现增量边收边提交，暂态输出由调用方负责 |
| 输出 bit 暂存是另一实现选择，不称总内存恒定 | 是：表将行排序/输出 bit 暂存与固定历史分开；`outBufCap` 0..65536 流相同 |
| w=65536 固定 64 KiB 历史 Y/U/V/A 顺序复用 | 是：边界 maxresid 实测峰值 67,584（stage）；四平面复用固定历史，raw 回环通过 |
| 增量解析/CRC 通过后提交可并存 | 本原型未实现增量输入；先整容器校验再解码，因此无 CRC 暂存。后续可与 container10/container9 的增量层组合；未验证组合 |

## 7. 当前真实实现差距、可行范围与局限

- **差距**：当前 yuv9/alpha9/yuva10 参考编码两行+64 KiB、解码两行（实测见 §5.3）；整图 c99ref 虽零行历史但堆上增长整幅流、输出 malloc，无流式。`container9` 建议按宽传入 workspace（65,536+2w / 2w）会正式放宽“历史大小独立于宽度”。本原型在 flags7 上验证了保留字面约束的一条路，但把行排序暂存/输出暂存单列，不把放宽当默认。
- **可行范围**：`1<=w<=65536`；高度不增加行缓冲，仅受原型限值和 raw 256 MiB 限制（YUV9 h≤65536；YUVA10 h≤1<<24）。U/V=ceil(w/2)，A 全宽。w=65536、h=1/2/3 及奇窄边界都实测。w>65536 原型拒绝 `dimension_limit`。
- **局限**：原型仅 flags7；不实现增量输入/提交；错误码为原型级、未做 yuva10 全错误分类穷举；未测性能/吞吐/RSS/SIMD/CUDA；`sizeof` 依赖 ABI；旧参考/实际流是历史回归集，不是新留出。若未来要 w>65536 或零行暂存的一行历史，需要再设计（分段/行提示/改行位顺序等），不属于本轮冻结。

## 8. 建议（不替 lead 冻结）

1. **固定历史方向可行**：在 flags7 统一候选下，优先把“借用行一行固定 65,536 B 历史 + 原位逐行解码”作为可满足原约束的基线；同时把行排序暂存（≤67,584 B）与输出 bit 暂存（可选 65,536 B）作为单独的实现选择列账。
2. **给 c99ref10**：若正式 C99 参考只做整图，直接引用输入/输出上下行（零行历史）是合理且可实现的，但必须诚实标注“非零堆（stream/raw 缓冲由宿主或 malloc）且无流式 API”；不能宣称已满足流式固定历史。若要做流式，按 [DESIGN.md](DESIGN.md) §4–§6 的接口/缓冲表实现，保留行首比较与一次的语义说明；不要把 64 KiB 历史+67,584 B 暂存+输出暂存合称总内存恒定。
3. **不先放宽原约束**：本原型证明固定 64 KiB 历史可行，暂不需要采用 container9 的按宽 workspace 正式放宽；是否修改正式约束由 lead 在看完 c99ref10 行数与暂存成本后决定。
4. 旧 `yuv9/`、`alpha9/`、`yuva10/`、`c99ref/` 和已提交文档全部未改；YUVA10 的实际流仍以 `yuva10/FORMAT.md` 的 QNA9 v2 实验容器为准（最终统一容器属 container10）。

## 9. 产物与复现

- 设计/原语：[DESIGN.md](DESIGN.md)；核心：[fixed_mem_codec.hpp](src/fixed_mem_codec.hpp)；驱动/测试：[mem10_tool.cpp](src/mem10_tool.cpp)；[run_all.sh](src/run_all.sh) 可一键重跑（WSL；写跟踪结果与 ignored build）。
- 结果：[results/summary.json](results/summary.json)、[matrix_yuv9.csv](results/matrix_yuv9.csv)、[matrix_yuva10.csv](results/matrix_yuva10.csv)、[boundary.csv](results/boundary.csv)、[workspace.csv](results/workspace.csv)、[sizeof.csv](results/sizeof.csv)、[current_impl_alloc.csv](results/current_impl_alloc.csv)、[read_audit.csv](results/read_audit.csv)、[selftest.csv](results/selftest.csv)、[streams_sha256.csv](results/streams_sha256.csv)。
- 汇总自动检查见 `summary.json.checks`：全部 PASS（YUV9 320 all_ok、主集期望 600,720,356、YUVA10 45 all_ok、实际 45/45 匹配、边界 1,330、sum 对账、峰值 67,584、核心 0 分配、读取 36/36、自测 26/26、三类流字节总数对账）。
