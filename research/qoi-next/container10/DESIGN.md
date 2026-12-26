# QNC2 紧凑容器与 YUVA ROWRUN 设计说明（第十轮）

本文记录 `container10`（task-51，tree-c5b3dc507eab6ee3）的设计依据、字段取舍、行级编码、内存/流式语义与冻结建议。位级规范在 [FORMAT.md](FORMAT.md)，实测与复跑入口见 [REPORT.md](REPORT.md)。本文不宣称性能、SIMD、CUDA 或固定内存结论；原型未集成进正式 C99 核心。

## 1. 问题与边界

第九轮实测中两个 256×256 纯色透明样本的 QOY4 都是 34 B；要严格更小，候选完整流至多 33 B。旧 QNC1 / QNA9 v2 是 20 B 头 + 12 B 尾 = 32 B，只剩 1 B。仅四平面逐行 COPY 标志就需要 `255+127+127+255=764 bit ≈ 96 B`，再加首行块编码；因此只换 Rice、块大小或预测器无法解决，必须先减少固定开销，并给整行/整平面常量提供通用表示。

本轮交付：新的 QNC2 紧凑容器（独立 magic，不改旧流）；`SYNTAX=1` 的 YUVA420P ROWRUN 实验 profile；独立 C++17 原型 `qnc2.hpp`（实际编解码、流式、CRC 失败不提交）与自测、45 项实际流对照、负向样本。旧 QNC1、QNA9 v1/v2、QNRG、QNY8/QNY9 均不改。

## 2. 旧开销审计与 QNC2 字段取舍

### 2.1 既有 32 B 固定开销

QNC1 v1：头 20 B = magic4 + version1 + layout1 + flags u16(2) + width u32(4) + height u32(4) + header_crc32 u32(4)；尾 12 B = payload_bits u64(8) + 全流 CRC u32(4)。QNA9 v2 仍是 20+12 B：额外存 version/layout/flags/header_bytes/header_crc、u64 payload_bits、payload-only CRC；QNA9/QNRG 等旧格式均另有自己的头尾。

对 256×256 YUVA：旧 QNA9 v2 两个纯色样本是 146 B / 150 B（32 B 固定 + 114/118 B 载荷）；QNC1 若封装同一 flags7 载荷也是 `32 + 114/118`。32 B 固定开销远大于纯色目标剩余预算，这是必须换容器的直接原因。

### 2.2 QNC2 字节布局（256×256 时 9 B 头 + 4 B 尾）

| 字段 | 旧 QNC1 | QNC2 | 保留/删除理由 |
|---|---|---|---|
| magic | 4 B `QNC1` | 4 B `QNC2` | 需要独立识别并让旧解码器拒绝；不静默改旧流 |
| version | 1 B | **并入 magic 第 4 字节** | `QNC2` 固定为第 2 代容器；不兼容变化必须换 magic，不能误读 |
| layout+flags | 1+2 B，并含多个 profile 位 | 1 B `layoutflags` | base layout 2 bit + ALPHA 1 bit + SYNTAX 3 bit + 2 保留位；一个 byte 已够本代所有合法组合，其余一律拒绝 |
| width/height | 各 4 B u32 | 各 ULEB128，1–3 B | 256 只各 2 B；UTF-8 式最短编码拒绝过编码；上限 65,536（沿用 QNC1 v1） |
| header CRC | 4 B | **删除** | 全流 CRC 已覆盖头全部字节；头 CRC 只提供“更早失败/错误定位”，不提供额外完整性。代价是头损坏可能先报语法/维数错误而非 CRC，但任何非 OK 都不提交 |
| raw_size / total_bytes / header_bytes | 部分旧格式有，QNC1 已取消 | **不存** | 由 layoutflags 与宽高推导；头长由 varint 实际长度确定；不重复 |
| payload_bits | u64 8 B | **删除** | 载荷语法自定界：解完四平面/所有行即得实际位数 p，尾紧接 `ceil(p/8)` 之后；补零位仍参与 CRC；节省 8 B，且避免“先信尾再解” |
| 完整性 CRC | 头 CRC4 + 尾 CRC4（或 payload CRC） | **只保留全流 CRC32 4 B** | 覆盖 `[0,total-4)`（头 + 载荷整字节含补零），尾自身不覆盖；算法与其他格式同为 CRC-32/ISO-HDLC。截断/尾随由语法与尾字节数检测 |

256×256 时 QNC2 固定开销 = 4+1+2+2 + 4 = **13 B**，比 32 B 少 19 B；1..127 维最小头 7 B（固定 11 B）；宽高都需 3 B 时最大头 11 B（固定 15 B）。“更短 magic/2 B CRC”会把完整性或互操作鲁棒性降到不必要的水平，且纯色 26 B 已过 33 B 门槛，故不采用。

### 2.3 为什么只留一个 CRC 仍可接受

- 全流 CRC 覆盖 magic、layoutflags、两个 varint、整个载荷字节（包含末字节高位补零）。任何一处损坏若导致不同解析，必须同时碰巧命中 CRC32 才可能被接受（非密码学强度，与既有格式同级）。
- 头 CRC 去除后，头字段损坏可能更早返回 `ERR_GRAMMAR/ERR_DIMENSIONS/ERR_LIMIT/ERR_FLAGS` 而不是 `ERR_CRC`；错误码优先级不是安全边界，任何非 OK 均不提交。若要“收齐头立即以 CRC 区分头损坏”，应保留旧 QNC1 或另立版本，不在本紧凑版本中同时加回 4 B。
- 载荷边界：语法在几何结束处停止，剩余位只允许末字节高位零补；任何多出的字节 → `ERR_TRAILING`，不足 → `ERR_TRUNCATED`。不存在可被忽略的尾部长度字段。

### 2.4 layoutflags 表与基线绑定

完整表见 FORMAT §2。合法值：`0x00` RGB24/RGB8；`0x04` RGBA32/RGBA10；`0x01` I420/YUV9 flags7 终态；`0x05` YUVA420P/YUVA10（= QNA9 v2 载荷）；`0x0D` YUVA420P/ROW RUN。其它（含 2..3 layout、SYNTAX 2..7、bits6..7 非零、不匹配组合）→ `ERR_FLAGS`。QNC2 不带 SHORT_TAIL/TAG14/ROW_COPY 开关位：基线 profile 固定其最终语义。旧 QNY9/QNA9 v2 多开关实验流仍由原容器定义，不迁入 QNC2 其它组合。`0x04` 的载荷与 [rgba10/FORMAT.md](../rgba10/FORMAT.md) 冻结的 RGBA10 位串/补零相同。

## 3. 跨行重复 / 常值行段（ROW RUN，SYNTAX=1）

### 3.1 需求与候选

要求：(i) 编码器严格单遍读取输入，不回读、不预扫描整图；(ii) 可增量追加，常量前缀遇首个异值即结束并继续后面的普通编码；(iii) 不针对两种颜色设特例，对任意输入通用；(iv) 普通非纯色流不因新语法普遍变大。

| 方案 | 结论 | 原因 |
|---|---|---|
| 只保留 flags7 逐行 COPY（旧） | 否 | 四平面常量需 764 bit，纯色目标不可达 |
| 平面开头一个“整平面常量”位 | 否 | 需预扫描/缓冲整平面才能决定写 0 还是 1，破坏无回填追加；除非整平面暂存 |
| 每行一个持续位（unary 续行） | 否 | 256 行常量仍需 255 bit/平面，共约 128 B，不够 |
| 固定块长（如每次 16 行）的常量块 token | 次优 | 256 行需 16 个 token，且短段/混合段不灵活 |
| **行首三态前缀 + 待定 run 计数（Elias gamma）** | **采用** | 只需缓存 `(kind,value,count)` 与相邻两行；遇变化即 flush；常量整平面 1 个 token；普通行零/一 bit 开销；无颜色特例 |

### 3.2 位级语法（详见 FORMAT §6）

每个平面 `pw×ph` 的每一行开头，连续位流读取以下前缀码（不按行、不按平面、不按字节对齐）：

- `0` → **CODED_ROW**：该行用原 YUVA10 flags7 行内块语法编码（GH_n、tag14 截断 Rice、zero-RUN、LEFT/UP、短尾 GH），但**不再写原 per-row COPY 位**；这个 `0` 就是 y>0 时的“不复制”信号。
- `10` → **REPEAT_RUN** + gamma(n)：仅 `y>0`；把上一行原样复制到接下来 n 行。
- `11` → **CONST_RUN** + 8-bit 值 v + gamma(n)：接下来 n 行每行 pw 个字节 v；任意 y（包括 y=0）可用，不限制 v。

计数为 **Elias gamma(n)**（正整数 n，非 n-1）：`k=floor(log2 n)` 个 0，随后 n 的 `k+1` 位二进制 MSB-first。n=1→`1`（1 bit）；n=2→`010`；n=255→15 bit；n=256→17 bit；n=65536→33 bit。解码先数 0 到首个 1 得 k，再读 k 位按 MSB-first 拼 r，`n=(1<<k)|r`；k>16 或 n>该平面剩余行数 → `ERR_RUN`。REPEAT_RUN 在 y=0 → `ERR_PREFIX`。每个平面重置上一行；run 不跨平面/帧；整帧末只补零一次。

### 3.3 编码器单遍状态与“遇异值即结束”

编码器按 Y→U→V→A、每平面行序调用输入一次读一行到 `cur`，同时持有 `prev` 行与一个待定 run `(kind,value,count)`：
1. 读入一行后在一次本地扫描判是否为常值行（值 v），非常值行时再与 `prev` 比较是否相等；不重新读取输入。
2. 常值行若与待定 CONST_RUN 同 v → count++；否则先 flush 旧 run，再开始新 CONST_RUN(v,1)。非常值且 `y>0` 且等于上一行：若待定 REPEAT_RUN → count++；否则 flush 后开始 REPEAT_RUN(1)。其它情况：flush 旧 run，写 CODED_ROW（`0` 位 + 行体）。
3. 行末 `prev=cur`。首个不同值/非重复行到达时，旧 run 立刻 flush 并写当前行；待定状态只保存种类/值/计数，不保存多行像素；平面末 flush。因此常量前缀在首个异值处结束并继续，无整图预读/回填。

### 3.4 信令成本（只计字节/bit，不做性能结论）

| 情形 | 旧 flags7 成本 | ROW RUN 成本 | 差值 |
|---|---:|---:|---:|
| y=0 普通行 | 无行前缀 | CODED_ROW 前缀 1 bit | 每平面 +1 bit（整帧 +4 bit） |
| y>0 普通（非重复）行 | 1 bit `Copy=0` | 1 bit `CODED_ROW=0` | 0 |
| n=1 的孤立重复行 | 1 bit | `10`+gamma(1)=3 bit | +2 bit（45 项中仅 3 项因此各 +2 B） |
| n=2..7 的重复行段 | n bit | 2+gamma(n)=5..7 bit | 短段多 0..3 bit；n=7 时持平 |
| n=8 的重复行段 | 8 bit | 2+9=11 bit | +3 bit；n≥9 起逐渐变小 |
| n=16 的重复行段 | 16 bit | 2+11=13 bit | −3 bit |
| n=255 的重复行段 | 255 bit | 2+15=17 bit | −238 bit |
| n 行常值行段（首次非复制） | 首行编码 + n−1 个 COPY 位 | 2+8+gamma(n) | n 越大越省；纯色整平面仅一个 token |

纯色 256×256：Y/A 平面各 `2+8+17=27 bit`，U/V 平面各 `2+8+15=25 bit`，合计 104 bit=13 B；头 9 B + 尾 4 B = **26 B**。相同样本无 ROW RUN 的 QNC2 基线（flags7 载荷）是 127/131 B；QNA9 v2 是 146/150 B；QOY4 34 B。101–105 B 的节省来自整平面 token 取代逐行 COPY 与首行块编码，而不是任何颜色特例。

### 3.5 为什么不对普通输入设“自动选 profile”

选择编码模式由调用方选择 QNC2 的 `SYNTAX=0/1` 头值，不在帧内逐图试编码或嗅探；一个流只按一个 profile 解释。本轮没有引入“按内容自动挑方案”的字节回退，也不修改基线 flags7 语义。基线 `0x05` 保留用于逐位对账、A/B 分解与不实现 ROW RUN 的接收端；正式核心是否同时保留两个 profile 由 lead/c99ref10 依据预算决定，但纯色尺寸门只有 ROW RUN 能过。

## 4. 内存、流式与失败原子性

### 4.1 原型实际结构（不是正式核心固定内存声明）

- **编码器（C++17）**：`prev`、`cur` 两条 W 字节行缓冲（U/V 复用）；一个 `(kind,value,count)` 待定 run；BitWriter 累加器与调用方传入的 `std::vector` 输出。按行从 `RowSource` 只读一次：矩阵/45 项测试统计调用次数 = `2H+2ch`、读取字节 = 原始 raw 字节数。常量判定与上一行相等比较只读本地行缓冲，不回读源或输出。输出顺序为头→载荷→尾 CRC，无回填。
- **解码器**：调用方提供整幅 raw；原型另用一条 W 字节 `work_` 行做 CODED_ROW 的草稿（失败/等待时丢弃，避免污染已提交行）与 ULEB/状态常量。输入用增量字节缓冲，已完整消耗的字节在 CRC 更新后丢弃；仅保留当前未完成行所需字节与新到分片。流式 256×256 噪声流用 64 B 分片实测 `maxBufferedBytes=64`（单个样本、单分片配置；**不**外推为任意流的固定上界；最坏需容纳当前行的编码位与分片）。整幅 raw 输出本身就是 `2WH+2cwch` 字节，和增量暂存分列。
- **CRC 更新**：头字节先入 CRC；每提交一个行/段单元后，把已完全消耗的载荷字节喂 CRC 并丢弃；最后不足一字节的前导部分与末字节补零在结束时入 CRC。CRC 与补零通过前输出只是 tentative。

### 4.2 流式/提交契约

状态 `HEADER → PAYLOAD → TAIL → COMPLETE`；失败进入粘滞 `FAILED`。`feed` 仅返回 `NEED_MORE` 或错误；收齐尾并核对 CRC 后进入 `COMPLETE`，`finish()` 仅此时返回 `OK` 并置 `committed=true`。EOF 时未完成 → `ERR_TRUNCATED`；`COMPLETE` 后多余字节 → `ERR_TRAILING`。头前缀可在 4/5/6..11 B 到达时尽早拒绝 magic/flags/ULEB/维数错误；因没有头 CRC，CRC 只能在尾到达时验证。

**失败原子性**：默认不提供“CRC 前不可撤回交付局部结果”。输出缓冲在失败时可能已有 tentative 行（按已提交行边界写入，草稿行不会写入），但 `committed` 必为 false；调用方必须丢弃。若产品需要每行立即可消费的不可撤回输出，必须整帧暂存后交付或采用分段校验/索引（QNC2 v1 不含，属另一个版本级设计）。

## 5. 实测摘要与验证（详见 REPORT）

- `syn_flat_transparent`（Y/U/V/A=47/132/126/0）与 `syn_flat_semitransparent`（81/149/111/128）：QNC2 ROW RUN 均 **26 B**（≤33 B，QOY4 34 B）；QNC2 基线 127/131 B；QNA9 v2 146/150 B；回环逐字节一致。
- 45 项既有透明回归集（不是新留出）：QOY4 19,733,097 B；QNA9 v2 实际 14,344,293 B；QNC2 基线 14,343,413 B；QNC2 ROW RUN **14,340,714 B**。ROW RUN 相对基线：38 小 / 4 平 / 3 大（均 +2 B），合计 −2,699 B；相对 QOY4：38 胜 / 0 平 / 7 负（基线 35 胜 / 10 负）。
- 45 项 QNC2 基线载荷与 yuva10 实际流 45/45 逐位一致（去掉两者头尾后比较，含 payload bits）；两种模式 45/45 回环。
- `qnc2_test`：**5931 checks / 0 fail**；独立 Python 校验（只用标准库解析容器/CRC/SHA/平面值）**2342 checks 通过**、90 条流。

## 6. 冻结建议与未决项

**建议冻结**
1. QNC2 容器包络：magic `QNC2`、1 B layoutflags、最短 ULEB128 宽高、仅尾 4 B CRC32、无 payload_bits/头 CRC；layoutflags 合法表与拒绝优先级。它把 256×256 固定开销从 32 B 降到 13 B，并保留旧流。
2. `layoutflags=0x0D` 的 YUVA420P ROW RUN（FORMAT §6）纳入正式核心候选（lead 已同意按证据纳入）。它不设颜色特例，通用行段/常值行令牌；在 45 项上净省 2,699 B 且只有 3 项各 +2 B，纯色样本从 127/131 B 降到 26 B。若正式核心不纳入它，则纯色 ≤33 B 不成立。

**实验/不计正式预算**：本目录 C++17 原型、测量/发射/校验脚本、所有报告结果；原型不是已集成的 C99 核心。`qnc2.hpp` 只实现 YUVA 的 `0x05` 与 `0x0D`；RGB24/RGBA32/I420 的 QNC2 绑定在 FORMAT 定义，由 c99ref10 的正式核心按各自载荷实现。

**行数归属（去空行/注释，`count_lines.py`，C++17 原型实测）**：`qnc2.hpp` 非空非注释 794 行。其中容器核心（status/flags/CRC/raw/ULEB/parseHeader/appendUleb）121，encode 头尾胶水 23，StreamDecoder 框架/一次性入口（不含 decodeUnit 行级分派）219 → **容器必要含流式框架约 363 行**；ROW RUN 的 gamma 读写 27 + 行包络/编码循环 101 = **约 128 行**（该循环仍含基线与统计代码，精简会少些）；共享 YUVA10 块体/GH 288 行不属容器。C++ 原型的写法冗长；正式 C99 的行数必须由 c99ref10 重新实测，但**容器读写/校验与流式框架不能当免费适配器**，800 行预算是否容纳需用实测决定。

**未做/限制**
- 未做性能、SIMD、CUDA、吞吐或固定内存结论；未把原型说成已集成核心。
- 未新增留出集或用户 PNG；45 项是已见过的透明回归集，仅作回归与失败保留；纯色两样本同样在回归集内。
- 原型未实现 RGBA10 载荷编解码，未在 QNC2 下实编 RGBA/RGB/I420；这些由 c99ref10 集成后验证；`0x04` 的载荷定义引用 rgba10 冻结 FORMAT。
- 失败样本全部保留：7 项仍大于 QOY4、3 项比无 ROW RUN 基线 +2 B，均在 `results/comparison.csv`；负向流测试在 `qnc2_test.cpp`/`results/selftest.log`，没有删除或挑图重跑。
