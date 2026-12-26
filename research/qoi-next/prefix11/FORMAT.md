# prefix11 固定历史流式接口契约（不改码流格式）

本文不是新的位级格式。载荷位义仍以既有文档为准：yuv9/FORMAT.md、yuva10/FORMAT.md、container10/FORMAT.md（0x05/0x0D）、yuva11/FORMAT.md（暂定 0x15；本轮只读对照）。本文件只把 prefix11 原型的**接口、缓冲与语义**写清，供 c99ref11 评估/派生固定历史 API。

## 1. 位级绑定（未改）

| Profile 枚举 | 流 | 行包络/块语法 |
|---|---|---|
| Yuv9Flags7 | QNY9 v2, flags=7, Y/U/V 三平面 | 旧 flags7：y>0 每行 1bit COPY_ROW；短尾 GH；tag14 截断 Rice；UP/LEFT 严格判据；LEFT 全零 RUN |
| Yuva10Flags7 | QNA9 v2, layout=1, flags=7, Y/U/V/A | 同上（A 全分辨率末平面） |
| Qnc2Base | QNC2 layoutflags=0x05 | 同 YUVA10 flags7 载荷，只换 QNC2 外壳 |
| Qnc2RowRun | QNC2 layoutflags=0x0D | `0`=CODED_ROW；`10`+gamma(n)=REPEAT_RUN（仅 y>0）；`11`+8bit v+gamma(n)=CONST_RUN；块体同 flags7 |
| Qnc2Gap8 | QNC2 layoutflags=0x15（yuva11 暂定） | 同 0x0D，块候选另加 10bit gap8 稀疏头，严格更短才取 |

- QNC2：magic `QNC2` + layoutflags(1B) + 最短 ULEB128 w/h + LSB-first 载荷 + 全流 CRC32（覆盖头与载荷整字节含补零位）4B 尾；末字节补零非零拒绝。未改。
- ROW RUN：CONST 优先于 REPEAT；gamma 正整数 n（k=floor(log2 n) 个 0，再 n 的 k+1 位 MSB-first 逻辑位序，写进 LSB-first 字节）；每平面独立 pending run，平面结束 flush；n≤该平面剩余行数。未改。
- 编码器输出必须与这些格式的参考实现逐字节相同；本原型实测见 REPORT §3。错误分类沿用各格式；原型抛 mem10::CodecError(code)（非正式 API）。

## 2. 编码器对象与调用顺序（C++ 原型原型签名）

`cpp
namespace prefix11 {
struct Workspace {
    uint8_t* history; size_t historyCap;      // 必需；historyCap >= w；固定窗口容量 65536 可跨平面复用
    uint8_t* prefixStage; size_t prefixStageCap; // staged=true 必需；cap >= 4608
    uint8_t* outBuf; size_t outBufCap;        // 可选输出 bit 暂存；0 允许，非0必须非空
};
enum class Profile { Yuv9Flags7, Yuva10Flags7, Qnc2Base, Qnc2RowRun, Qnc2Gap8 };
DeferredRowEncoder::begin(Profile p, uint32_t w, uint32_t h, ByteSink& sink,
                          const Workspace& ws, bool staged);
DeferredRowEncoder::push_row(const uint8_t* row, size_t len); // len 必须 == 当前平面宽 pw
DeferredRowEncoder::finish();
prefix11::Stats DeferredRowEncoder::stats();
}
`

行交付顺序固定：Y 各行 y=0..H-1 → U 各行 → V 各行 → (若 YUVA) A 各行；每行 `len==pw`（Y/A=W，U/V=ceil(W/2)）；row 指针只在本次调用期间有效，紧随的读写历史完成后即可由调用方复用/覆盖。调用方**不得**让 row 与 history 别名；不要把 row 保存到下次调用之后。

- 输入字节只从 row 读一次（`externalReads`）：每个位置恰好一次，没有 pre-scan 后再编码的第二次外部读；比较/编码共享已读样本。外部读计数器通过 Access::sample 唯一入口加一；测试断言总 externalReads == raw_bytes。
- 历史是调用方一块缓冲区：进入每个平面 y=0 时不依赖旧内容，整行由该行写满；U/V 半宽只触及前 cw 字节；同一窗口可复用 Y→U→V→A。内部读历史与外部读分开计数（HistCompare/HistReplay/HistAbove），定义见 DESIGN §6 与 Stats。
- 采用交付后即完成的写法：push_row 在该行分类确定后写出所有属于该行的位；没有跨行的当前行状态（ROW RUN 只保留 pending run 的种类/值/计数，不保留多行数据）。没有回填/重定位输出。

## 3. 两种实现选项（同一 begin 的 staged 参数）

### staged=false（历史重建 A）
不需要 prefixStage（传 nullptr/0）。相等前缀在 commit 时从历史重读重放；前缀重放的内部历史 load 计入 histReplayLoads。适合不想给 4608 B 前缀缓冲、但可接受额外内部历史回读的调用方。外部读仍严格一次。

### staged=true（有界前缀暂存 B）
要求 prefixStage 容量 >= 4,608 B。等前缀完整块只暂存 9bit/块或零 RUN 的累计状态（stage 位流≤4,607 B 实测，理论上界 4,608 B），当前块样本最多 16 B，差异样本 1 B 单独保存；不重读外部样本，也不重放整个已读前缀（histReplayLoads 恒 0）。在行尾仍是相等整行时直接 COPY_ROW；在 ROW RUN 行尾仍常量/重复时丢弃推测 stage，分别发 CONST_RUN/REPEAT_RUN。

## 4. 内存语义与上限

- 固定历史 65,536 B（w≤65536）；prefixStage 容量 4,608 B（staged）；输出 bit 暂存 outBuf 独立可选（本原型测试固定 65,536 B，未测 0/更小）；对象 sizeof(DeferredRowEncoder)=536 B（x86-64 g++ C++20；其他 ABI 可能不同）；块循环内局部 ul/uu 各16B。总工作内存=上述调用方缓冲+对象，未计 raw/码流/sink/参考编码器/夹具；本轮没有做 operator new 审计，也不宣称零堆或总内存恒定。
- 实测最坏（w=65536 对抗）：stage 触及 4,607 B；stage+group+held 同时峰值 4,623 B；另位累加器/计数 12 B → 4,635 B（4.526 KiB），比裸 4,608 多 27 B。group=16 B、held=1 B 的上界来自当前16样本块+首差样本；块定稿后 group 复用。详见 DESIGN §5 / REPORT §4。
- 若调用方只关心“行级排序暂存”从 67,584 B（mem10 整行 payload）下降到 4,608 B 量级：是（staged 变体）；但对象+状态+输出暂存/历史另计，不要写成总内存 4.5 KiB。

## 5. ROW RUN 的编码语义（实现必须遵守）

对每个平面、y 递增、每行只读一次：
1. 读行时仅记录 isConst/首值 cv/pConst、same/pSame（y=0 same 恒假），不写历史、不写输出（除 pending run 尚未 flush）。同时可把线性的前缀编码推测到有界 stage（仅 staged 变体）。
2. 若 !isConst && !same 在某位置 q 成立：这是普通 CODED_ROW。flush 行级 pending；写 `0`；写该行块体（从块0补齐前缀；参考候选规则）；然后历史=当前行。之后没有回看。
3. 若行尾 isConst（不管 same 是否真）：**CONST_RUN**（若 pending CONST 同值则计数++，否则 flush 旧并启新）；历史写入 cv（same 时无需写）。
4. 否则若行尾 same（且 !isConst）：**REPEAT_RUN**（pending REPEAT 计数++/新开）；历史不动（已等于当前）。
5. 否则普通行（在 2 已处理）。
6. flush 格式/优先级/gamma 按 §1；平面结束 flush pending；不跨平面。

前缀可重建引理：对 i<q 必有 i<pSame（当前==旧历史）或 i<pConst（当前==cv）。因此只需保留 cv、两个首次位置/状态、当前块已读样本 group（staged 时≤16B）与单个 sDiff，即可在 q 到来时不重读外部、不覆盖未排除前的历史。

## 6. 范围与非目标

- 只定义 encoder 原型/契约；**不提供** decoder、增量 feed、固定历史 decoder API。decoder 原位语义已由 mem10 的 RowDecoder/decodeToSink 说明（仅基线 flags7），ROW RUN 解码请用 yuva11/qnc2 参考或另行设计并验证。
- 未集成正式 C99 头、未改任何旧源码/旧格式；0x15 的正式冻结由 lead/yuva11/verify11 决定。
- 测试数据均为已见设计/回归集（旧45、新74、YUV9 306+14），不是新留出；无性能/RSS/SIMD/CUDA 结论。
