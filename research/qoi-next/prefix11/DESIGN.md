# prefix11：相等前缀延迟提交与 ROW RUN 固定历史原型设计

任务 task-58（树 tree-63731d7c648bbd7a，分支 feat-qoi-next）。状态：**研究原型，未集成正式 codec，未冻结 Alpha 载荷**。只读依据：mem10 的 DESIGN/REPORT/fixed_mem_codec.hpp、yuv9/yuva10/container10 的 FORMAT 与源码；YUVA11 的 0x15 语法与实际流来自 yuva11 的 qn_yuva11.hpp / build-yuva11（只读对照，不是我方定义的新格式）。本文的实际数字均见 REPORT.md 与 results/；本文中标注“理论/推导”的位宽计算不是实测。

本目录只写 research/qoi-next/prefix11/ 与 ignored bin/qoi-next-research/build-prefix11/，没有改旧目录。旧 45、第十轮新 74、YUV9 320 都是已见设计/回归集，**不是新留出**。

## 1. 问题

mem10 的严格单遍借用行编码必须先暂存整行 payload，因为 flags7 的 COPY_ROW 位在行首，而整行是否相等到最后一个样本才知道；w=65536 时最坏 67,584 B。ROW RUN（QNC2 0x0D/0x15）把行首换成三态：CODED_ROW / REPEAT_RUN / CONST_RUN，整行常量和整行重复也要到行尾才能确定，且还挂着跨行的 pending run（种类/值/计数）。

本原型验证两件事，分别独立落账：

1. 基线 flags7 COPY_ROW：相等期间不写行头、不暂存整行；若整行相等直接 COPY_ROW=1；首次差异后确定 CODED 行并补齐此前相等前缀（同 LEFT/UP 决策、同 zero-RUN pending 状态）。
2. ROW RUN：常量 / 重复 / 普通三态与 pending run；在常量与重复均未排除前不覆盖历史；确定普通行时补齐前缀；行尾仍是常量则 CONST_RUN 优先并更新历史。

原型只做**借用行 encoder**（调用方传入当前行指针，每次调用后即可失效）。固定历史是调用方给的一块 65,536 B 窗口，按 Y/U/V/A 顺序复用；w<65536 时也保留 65,536 B 容量（只触及前 w 字节）。不包含固定历史解码器实现；回环验证用只读参考解码器 / mem10::decodeWhole / yuva11 decode。

## 2. 接口与三个 Profile 族

C++ 原型：namespace prefix11，DeferredRowEncoder（见 src/prefix11_codec.hpp）。接口语义见 FORMAT.md。

| Profile | 容器/头 | 行包络 | 块候选 |
|---|---|---|---|
| Yuv9Flags7 | QNY9 v2 flags7（YUV9 3 平面） | y>0: 1 bit COPY_ROW；y=0 无 | 旧 flags7 GH/Rice/tag14/zero-RUN/UP |
| Yuva10Flags7 | QNA9 v2 layout1 flags7（4 平面） | 同上 | 同上 |
| Qnc2Base | QNC2 layoutflags=0x05 | 同上（语义同 YUVA10） | 同上 |
| Qnc2RowRun | QNC2 0x0D | `0`=CODED_ROW；`10`+gamma=REPEAT_RUN；`11`+v+gamma=CONST_RUN | 同上 |
| Qnc2Gap8 | QNC2 0x15（yuva11 暂定新 profile） | 同 0x0D | 旧候选 + 10bit gap8 稀疏候选，仅严格更短时取 |

QNC2 外壳（magic、layoutflags、最短 ULEB128 w/h、LSB-first 载荷、全流 CRC、尾/补零语义）未改；旧 0x05/0x0D 旧义保持。0x15 只是按 yuva11 的实现/实际流做逐字节对照，本目录不定义/冻结它。RGBA 0x04 与新 RGBA profile 不在本任务范围。

## 3. 基线 COPY_ROW：两个延迟提交变体

### 3.1 变体 A：历史重建（无前缀暂存）

对 y>0 行：

1. 逐样本读外部 row[i] 与 hist[i] 比较，**每个外部样本只读一次**。比较过的 hist[i] 在后续不再变化（此时当前值仍等于历史，写到历史也是同值）。
2. 若 p==pw 全等：写 1 bit COPY_ROW，结束；历史天然等于当前行。
3. 否则 p 为首差位置：写 0 bit，然后从块 0 开始按原 flags7 块循环重新走一遍整行：
   - i<p：当前样本与 above 都从 hist[i] 取（**一次历史 load 同时供 LEFT 的 s 和 UP 的 above**，计入 histReplayLoads）；历史已等于当前，无需写。
   - i==p：当前样本用比较时保存的 sDiff；above 用比较时读到的 aDiff；把 sDiff 写入历史。
   - i>p：读外部 row[i]（此时才第一次读这些后缀样本）；读旧 hist[i] 作 above，然后写 hist[i]=s。
4. 块循环与 mem10::encodeRowPayload 完全同决策：完整块 LEFT 全零→pendingRun++；否则先 flushRun（13bit 长段/4bit 短段规则原样）、再选 GH 的 LEFT/UP（H_U+5<H_L 严格）、尾部短块先 flush 再 GH。因为此前相等前缀也被逐块重放，pendingRun 与 LEFT 的 prev 状态自然延续，不依赖额外保存的块级 pending 位流。
5. 整行相等时不回放任何历史，不写历史（因为相等）。y=0 行无比较、无 above：正常单遍编码并写历史；不读取旧 hist（与 mem10 BorrowedRowAccess 始终读旧值不同，但输出位无关，读计数更少）。

关键不变量：全等判断只到 p；i<p 时当前行样本 == 旧 hist[i]，所以 i<p 的当前样本与旧 above 是同一个字节；i==p 保存 diff 样本与 diff above；i>p 尚未读外部样本。因此外部单读成立，历史回读次数可审计（见 REPORT §5）。

### 3.2 变体 B：有界前缀暂存

逐块扫描；维护 pendingRun 与 LEFT 的 prev；完整块暂存容量上限 K=4,608 B。

- 对**尚未出现差异的完整 16 样本块**（所有 16 个样本 == 旧历史）：
  - 若 LEFT 残差全零（块内 16 个样本都等于 prev；等价于 ml==0）：pendingRun++，不写任何位（与格式的 zero-RUN 优先级一致，哪怕 UP 也更短）。
  - 否则：先把 pendingRun flush 到前缀 stage（每零块摊 ≤4 bit），再写 9 bit 的“UP 零块”：`1111` tag15 + `1` ext + `0000` tag0。理由（推导）：UP 残差全零 → H_U=4 total；LEFT 残差非全零时 H_L（含 4bit 标签）至少 20 bit；H_U+5=9<H_L，选 UP。9 bit<H_L。0x15 下 gap8 头+体 ≥10 bit，仍不改变此 9 bit 选择。
  - 每完整块摊 ≤9 bit：非零块 9 bit；零块 RUN ≤4 bit/块。即使不做优化，4096×9/8=4,608 B。本原型对 **w=65536 的最后一个完整块**（无短尾）若读完全等就整行 COPY，可直接 skip 其暂存；故实测最大 stage 触及 4,607 B=36,855 bit（4095 块×9）。容量仍取 4,608 B 以覆盖所有宽度/无 skip 论证。
- 逐样本把当前块已经读过的相等样本存入 group[16]（当前组最多 16 B）。出现首个差异 p 在块内第 r 个样本：sDiff 单独保留 1 B，**不重读外部**；写行首 0，把 stage 位按原序 flush 到输出 writer；从该块开始用 StageAccess 编码：
  - 块内 j<r：当前样本取 group；因为相等前缀，above==当前，直接复用（不读历史）；
  - j==r：sDiff；above/suffix 读旧 hist 并写历史；
  - 之后的块：正常单读外部样本 + 历史 above 更新。
  传给块循环的 prev 是块前 prev、pendingRun 是块前值（当前块未定稿）；因此用与参考相同的循环就得到正确 pending 延续与 UP/LEFT 决策。
- 若全部完整块与短尾都相等：写 COPY_ROW=1，丢弃 stage；历史不变（它已等于当前）。若差异发生在短尾，同样 flush stage 后从短尾块编码（短尾先 flush pendingRun，再 GH，不参与 RUN）。
- group 只在一个块内有效：块定稿为相等前缀后清零复用，因此最多 16 B；同时 stage 达到 36,855 bit 的时刻 group≤16 B、held≤1 B，实测同时峰值 4,623 B（见 REPORT §4）。

计数口径：暂存位数计入 stage；`stage_bytes_peak=ceil(stage_bits/8)`（含未满字节的 acc 所代表的逻辑字节）；`group_bytes_peak` 为当前组已保存样本数；`held_peak` 为是否保存差异样本（0/1）；`stage_data_peak` 是三者**同时**的峰值。位累加器（uint64 acc+int nbits=12 B）与更大的对象状态不混入 4,623，单列于 REPORT §4。所有外部样本只经 Access::sample 计数；stage 变体 histReplayLoads=0，仅在比较/当前块之后 above 时读历史。

### 3.3 ROW RUN 的三态与 pending run

每个平面独立维护 `pendingKind∈{NONE,CONST,REPEAT}, pVal, pCount`；按行只做如下分类（与 container10/qnc2 规范及 yuva11 相同）：

1. 常量行（整行 == cv）优先：若 pending 是 CONST 且值同 cv → count++；否则 flush 旧 pending，开 CONST(cv,1)。历史更新为 cv（若 same==true 已等，无需写）。
2. 否则若 y>0 且整行 == 上一行（same，非 CONST）：若 pending 是 REPEAT → count++；否则 flush 旧 pending，开 REPEAT(1)。历史已是该行。
3. 否则普通 CODED_ROW：flush 旧 pending，写行首 `0`，写该行块体。
4. 平面结束 / 切换平面时 flush pending；0x0D/0x15 的 y=0 也要写 `0`（若 CODED）。gamma(n) 对正整数 n 写 k 个 0 + n 的 k+1 位 MSB-first；count 可达 65536（k=16），已在 selftest tall 数据覆盖。

flush 格式：CONST = `11`+v(8bit)+gamma(count)；REPEAT = `10`+gamma(count)。顺序/优先级与参考 qnc2/yuva11 编码器一致，所以常量且重复的行发 CONST 而不是 REPEAT；非恒定且重复才 REPEAT。

### 3.4 ROW RUN 的延迟提交与历史保护

逐行单遍读当前行，同时只维护：

- `isConst`（尚未见到 ≠cv 的样本）、首值 `cv`、首次打破常量的位置 pConst；
- `same`（y>0 且目前所有样本与 hist 相等）、首个与 hist 不同的位置 pSame（y=0 时 same 恒假，pSame=0）；
- `q=max(pSame,pConst)` 是第二个条件被排除的位置。若到行尾两者仍未同时为假，按 row end 分类（isConst→CONST，否则 same→REPEAT）。

**不覆盖历史的不变量**：在 `!isConst && !same` 成立之前，历史一字节都不写（常量行只在结束确定为 CONST 时整行写 cv；same 行不写；普通行在 q 之后才逐位置写）。

**前缀可重建引理**（推导）：对任意 i<q，因为 q=max(pSame,pConst)，必有 i<pSame 或 i<pConst：
- i<pSame：当前样本 s[i]==旧 hist[i]；
- 否则 i<pConst：当前样本 s[i]==cv。

于是已读而未编码的样本可完全由“旧历史或首值 cv”重建，不需要每块暂存任意（非恒定）样本：

- 变体 A（历史重建）：q 时 flush 行级 pending、写 `0`，从块 0 重放：i<pSame 取 hist[i]（一次 load 供 s/above）；pSame≤i<q 取 cv，above 仍读旧 hist；i==q 用保存的 sDiff；i>q 外部单读并正常更新 hist。对 i∈[pSame,q) 写入 hist[i]=cv，i<pSame 不写（已等），i≥q 由 Access 写。末尾分类为 CONST（且 !same）时 `memset(hist,cv,pw)`；REPEAT 时历史不变。
- 变体 B（有界前缀 stage）：状态更细，见 §3.5；q 时 flush pending + 写 `0` + flush stage，再把 `[pSame,startX)` 的已扫常值前缀写入历史（stage 时块扫描未写历史），从 q 所在块用 group/sDiff/StageAccess 编码余下部分。

**ROW RUN 的推测暂存（变体 B）**：在未定性的阶段，完整块分三类：

- same==true 的完整等前缀块：与基线一样 stage 9bit UP-zero 或累计 pendingRun（≤9bit/块）；同一个 pendingRun 是块级 zero-RUN，和行级 pending run 独立。
- same 已 false、isConst 仍 true 的完整块：整块都是 cv（因为常量还成立）。
  - x>0：prev==cv，LEFT 全零 → pendingRun++（不读 above、不写位）；
  - x==0：LEFT 只有首个样本非零（除非 cv==0），这是该行作为 CODED 行时必须发出的块。构造 ul（首样本 zigzag(cv)），从旧 hist 读 above 构造 uu，调用与正常块相同的决策（含 0x15 gap8 候选），结果写入前缀 stage。此位序列正好是参考编码器对“若后面常量被打破、该行作为 CODED 行”的块 0 输出。
- same 与 isConst 都 false 的瞬间：立即 commit（见上）。若在块内 q 才成立，当前块没有提前定稿，prev/pendingRun 仍是块前值，按正常块循环编码，附 group 已读前缀。

若行尾仍 isConst：丢弃 stage 与其中的 pendingRun，转 handleConst（可能合并/启动 CONST_RUN），历史写 cv（!same 时）；若行尾 same 且 !isConst：丢弃 stage，转 REPEAT_RUN，历史不动。**结尾仍是常量时 CONST_RUN 优先**，且只在确定后写历史，满足用户要求。0x15 下这些推测块的 gap8 候选也按 yuva11 的严格更短规则选择（尤其 block0 常量块），否则会与参考不一致；等前缀块仍取旧 9bit UP-zero（gap8 不会更短）。

## 4. 0x15 gap8 的块决策（仅复用 yuva11 已定语法）

仅在 Qnc2Gap8 profile 打开：对非全零 LEFT 完整块与短尾，在原 GH/Rice/tag14/UP 最小成本之外比较：
- gap8 头 10 bit = 外层 tag15(4)+ext1(1)+内层 tag15(4)+预测选择 1。LEFT/UP 各算 cost=10+bodyBits；
- body：按选定预测的 ZigZag 残差从左计连零 g，进入非零前写 gamma(g+1)，再写该非零 u 的 8 bit；末尾有连零再写 gamma(g+1)；末尾非零无额外结束符；
- 只有严格小于 legacy 成本才取 gap8（并列保留 legacy；gap8 左右并列取 LEFT）；完整块 LEFT 全零仍是原 zero-RUN，不比较 gap8；短尾即使全零也照常比较（通常 legacy tag0 胜）；首行无 UP 候选。
这与 yuva11/qn_yuva11.hpp 的 chooseBlock/writeBlock 相同；prefix11 只把它嵌进延迟提交后的块循环/推测 block0 选择中。0x15 的完整流与 yuva11 实际 119 条逐字节相同（REPORT §3.3）。

## 5. 内存分列（实测 w=65536 对抗 + 真实流峰值）

| 项 | 变体 A 历史重建 | 变体 B 前缀暂存 |
|---|---:|---:|
| 固定历史窗口（调用方） | 65,536 B | 65,536 B |
| 行暂存/前缀 stage（调用方容量） | 0 | 4,608 B（实测触及 4,607 B） |
| 当前块样本组 group | 未使用（仍在对象字段） | ≤16 B |
| 差异样本 held | 0（sDiff 在寄存器/局部） | 1 B |
| stage 位累加器+位计数 | 0 | 12 B（uint64 acc + int nbits） |
| 输出 bit 暂存 outBuf（可选，实测设置） | 65,536 B | 65,536 B |
| 对象 sizeof(DeferredRowEncoder) | 536 B | 536 B |
| 阶段数据同时峰值（stage+group+held） | 0 | 4,623 B |
| 含组/位状态的阶段峰值（+12 B） | 0 | 4,635 B |
| 历史+stage+outBuf+对象（容量口径） | 131,608 B | 136,216 B |
| 历史+stage+对象（不计可选 outBuf） | 66,072 B | 70,680 B |
| 局部块数组 ul/uu（调用栈 work，非持久） | 32 B | 32 B |

- 4,608 B 是**理论前缀载荷上界** 4096×9/8；实测触及 4,607 B（最后完整块若全等整行直接 COPY/REPEAT/CONST，无需暂存它，省 1 B）。把 group16/held1/位累加器12 计入是 4,635 B=4.526 KiB，比裸 4,608 多 27 B；这是“约4.5KiB”之外的固定小状态，不是隐藏历史。完整对象 536 B 另列（含 ContainerCore 216、Stats160、RowStage48、group16 等），输出 bit 暂存 65,536 B 也是独立可选项；本原型未测 outBuf 更小/0 的变体，不能把表里的必需缓冲写成“总内存 4.6KiB”。真实流上 stage 最大值只有 229 B(YUV9)/48 B(YUVA)，不能把对抗上界当典型值。
- 与 mem10：整行行暂存容量 67,584 B → 本变体 B 前缀 stage 4,608 B（+group/位状态）；对象 352→536 B。是否采用由 lead/c99ref11 依据行数与接口决策，不替 lead 冻结。

## 6. 计数与审计定义

- externalReads：唯一通过 Access::sample(i) 读取调用方 row 的次数；每位置最多调用一次。所有非负向测试编码 external==raw_bytes（REPORT §4）。
- histCompareLoads：等值扫描读 hist；histReplayLoads：变体 A 重放相等前缀（ROW RUN 的 [pSame,q) 常值前缀不需 replay，只读 above）；histAboveLoads：为 UP 残差/推测常量块读旧 above；histStores：写历史次数。旧 y=0 的 above 不读旧历史（只写）。总历史 load=三类相加，与外部读分开。
- 变体 B 的 stage 不读 histReplay；当前块已读前缀从 group 取，差异之后的块 normal above 更新。0x15 常量推测 block0 会额外读 histAbove（见真实数字）。
- 没有性能、吞吐、RSS、SIMD、CUDA 结论；没有做 operator new 计数审计（core 源码无堆容器，但本轮未声称零分配实测）。

## 7. 未做/局限

- 只有 encoder；无 prefix11 decoder API、无增量流式解析、无全错误分类穷举（错误码为 mem10::CodecError 原型级；负向只测容量/长度/未完成/CRC 解码拒绝等 7 项）。回环用旧参考解码器/QNC2 解码器/yuva11 decode。
- w 限制 65536（与固定历史一致）；未验证 >65536；未对 YUV9 做完整宽度边界 sweep（只做 320 真实 + w65536 selftest），相同平面语法由 YUVA10 边界和 YUV9 真实流覆盖。
- 0x15 是 yuva11 本轮暂定新 profile，尚未冻结；我们只按其实流与实现逐字节对照，不替代其规范/验证。
- 编码器是调用方借用行接口：row 不得与 history 别名（执行读/写历史）；不保存 row 指针跨调用。未实现“调用方 RowSource 拉取/自有当前行”或固定历史解码接口。
- 旧 45 / 新 74 / YUV9 320 都是设计回归集，不是新留出；没有泛化或新样本宣称。旧 build 的 YUVA10/QNC2 实际流未在工作树保留，参考按只读旧编码器从旧 raw 重建；YUVA11 的 119 条实际 0x15 流由 yuva11 落盘，只读比对 SHA。
