# QNC2 紧凑容器与 YUVA ROWRUN 扩展格式（第十轮冻结草案 v1）

本文定义新的 QNC2 容器与可选的 `YUVA420P + ROWRUN` 实验 profile。QNC2 是独立于既有 QNC1（magic `QNC1`）、QNA9、QNY9、QNRG 的新格式：旧 QNC1 解码器在看到 magic 时拒绝，新 QNC2 解码器对旧 magic 一律显式拒绝，绝不静默按旧格式解释。既有 QNC1 v1 与其 20 B 头 + 12 B 尾保持不变。

状态：**容器包络（字节 0..4、ULEB128 宽高、尾 CRC 与校验规则）冻结为 QNC2 v1 草案**；`SYNTAX=0` 为基线载荷绑定；`SYNTAX=1` 的 YUVA ROWRUN 是本轮新增 profile，完整定义见 §6，经 lead 依据实测同意作为正式核心候选（待 c99ref10 集成与 verify10 独立复核）。解码器对不支持的合法 profile 必须返回 `ERR_UNSUPPORTED`，不得猜解。

实现参考：[qnc2.hpp](qnc2.hpp)（独立 C++17 原型）、[qnc2_test.cpp](qnc2_test.cpp)、[REPORT.md](REPORT.md)。实测数字见 REPORT；本文只定义格式。

## 1. 总览

```
字节 0..3   magic `QNC2` = 51 4E 43 32
字节 4      layoutflags（见 §2）
字节 5..    width  ULEB128（规范最短，1..3 B）
            height ULEB128（规范最短，1..3 B）
            载荷（按 layoutflags 决定的字节长度/位流；自定界）
末 4 字节   CRC32 u32LE = CRC-32/ISO-HDLC(字节 0 .. total-5)
```

- 头长 `H = 4 + 1 + len(width) + len(height)`，7..11 B。无单独 version 字节：版本由 magic 的最后一字节 `2` 固定表达；更换不兼容布局必须使用新 magic 或新 magic 字节，旧解码器因 magic 不符拒绝。无 header_bytes、无 raw_size、无 header CRC、无 payload_bits。
- 所有多字节无符号整数字段均为小端（仅尾 4 B CRC；宽高为 ULEB128）。
- 载荷位流 LSB-first：字段值 bit0 先写，字节内低位先填，写满 8 bit 输出一字节。整帧所有平面连续拼接，仅在整帧末尾补齐到字节边界；最后一个载荷字节内未用高位必须为 0。
- 载荷长度不存储在头/尾中，由语法（宽高与 profile）完全确定：解码器逐块/逐行解完后得到消耗位数 `p`，`payload_bytes = ceil(p/8)`。合法流总长必须恰为 `H + payload_bytes + 4`，不得有尾随字节。
- CRC 覆盖 `[0, H+payload_bytes)`，即头全部字节 + 载荷全部整字节（含最后字节的补零位）。尾 4 B CRC 自身不参与 CRC。算法 CRC-32/ISO-HDLC（反射多项式 `0xEDB88320`，初值 `0xFFFFFFFF`，终值异或 `0xFFFFFFFF`，与 zlib.crc32 相同），尾中存储 `crc32(...) u32LE`。
- 取消头 CRC、payload_bits、显式 total_length 的理由与代价见 DESIGN §2：全流 CRC 已覆盖头，头损坏在 CRC 前可能得到语法类错误但绝不能 OK；全流只保留一个 4 B 完整性字段。尾/长度不再是可预读的帧界，解析由语法驱动。

## 2. layoutflags（字节 4）

```
bits 0..1  LAYOUT   0 = packed RGB（每像素 R,G,B[,A] 连续，行主序）
                    1 = planar I420（Y,U,V 平面；alpha 时 A 在全分辨率末平面）
                    2,3 = 保留，出现即 ERR_FLAGS
bit  2     ALPHA    0 = 无 alpha；1 = 有 alpha（直通/straight，不预乘，不丢 A）
bits 3..5  SYNTAX   0 = 本轮基线载荷（见 §3）
                    1 = YUVA420P ROWRUN（仅 LAYOUT=1, ALPHA=1；见 §6）
                    2..7 = 保留，出现即 ERR_FLAGS
bits 6..7  保留，必须为 0，否则 ERR_FLAGS
```

合法组合只有：

| layoutflags | LAYOUT | ALPHA | SYNTAX | 逻辑布局 | 载荷 |
|---|---:|---:|---:|---|---|
| `0x00` | 0 | 0 | 0 | RGB24 | RGB8 v1（QNRG v1，research/qoi-next/rgb8/FORMAT.md） |
| `0x04` | 0 | 1 | 0 | RGBA32 | RGBA10（QNA9 v2 layout0 的 17-bit hint 颜色引用载荷，research/qoi-next/rgba10/FORMAT.md） |
| `0x01` | 1 | 0 | 0 | I420 | YUV9 flags=7 终态语义（短尾 GH、标签14 截断 Rice、整行 COPY；research/qoi-next/yuv9/FORMAT.md） |
| `0x05` | 1 | 1 | 0 | YUVA420P | YUVA10（QNA9 v2 flags7 四平面载荷，research/qoi-next/yuva10/FORMAT.md §2） |
| `0x0D` | 1 | 1 | 1 | YUVA420P | QNC2 ROWRUN 实验载荷（§6） |

其它任何 layoutflags 值，或合法布局与 SYNTAX 的不匹配组合（如 `0x08`、`0x09`、`0x03` 等）→ `ERR_FLAGS`。QNC2 不携带 SHORT_TAIL/TAG14/ROW_COPY 的独立开关位：基线 profile 固定为其冻结语义；旧 QNY9/QNA9 v2 的多 flags 实验流仍由其原容器定义与解码，不迁移到 QNC2 的其他组合。

注：`0x04` 的载荷逐位等于 RGBA10（research/qoi-next/rgba10/FORMAT.md §3–§8，QNA9 v2 `layout=0, flags=0x01`）的载荷位串与末字节补零；不得将旧 QNA9 v1 RGBA 载荷冒充 RGBA10。基线载荷的原始布局与扫描顺序沿用各自格式；YUVA420P 的 A 位于 V 之后，全分辨率 W×H，straight alpha；四个平面顺序固定 Y,U,V,A，宽度高度分别为 Y/A=W×H、U/V=ceil(W/2)×ceil(H/2)。QNC2 不做颜色转换、不检查 alpha 与 RGB/YUV 的一致性。

## 3. 基线载荷（SYNTAX=0）

- RGB24：与 `research/qoi-next/rgb8/FORMAT.md` 定义的 RGB8/GW8 载荷逐位相同（8 像素组、GW8/RUN/MASK+QOI/COPY_UP、行尾短尾等）。COPY_UP 仍只在 y>0 且 `W*3 <= 49152` 时可用（固定 49,152 B 上一行历史）；QNC2 不新增开关、不改门限。
- RGBA32：RGBA10 载荷逐位相同（research/qoi-next/rgba10/FORMAT.md：8 像素完整组、QNA9 v1 的短尾规则、17-bit hint 颜色引用，COPY_UP 仅 y>0 且 4W≤49152；其行尾/哈希/状态细节以该 FORMAT 为准）。
- I420：与 YUV9 flags=7 的 Y,U,V 平面载荷逐位相同（短尾用长度 n=1..16 的 GH 块、标签14 截断 Rice、每平面 y>0 每行 1 bit 整行 COPY、行内零残差 RUN、UP 判据 `H_U+5 < H_L` 严格、整帧末一次补零）。
- YUVA420P：与 `research/qoi-next/yuva10/FORMAT.md` §2 的四个平面载荷逐位相同（四平面均为 YUV9 flags7 语义；Y/U/V/A 顺序；A 全分辨率）。

基线载荷的错误分类沿用 QNC2 统一命名：标签14 转义后 u<4 → `ERR_GRAMMAR`；UP 内 body 标签15 → `ERR_GRAMMAR`；首行 UP → `ERR_PREFIX`；RUN 越行/欠账 → `ERR_RUN`；Rice 一元 q>255 或 u>255 → `ERR_BITS`；输入提前耗尽 → `ERR_TRUNCATED`（流式在未 EOF 前等待）。

## 4. ULEB128 宽高与上限

- width、height 各自为无符号 LEB128：每个字节低 7 bit 为数据（小端组），最高 bit=1 表示后续还有字节。只允许 1..3 字节。
  - 例：`1 -> 01`，`127 -> 7F`，`128 -> 80 01`，`256 -> 80 02`，`65536 -> 80 80 04`。
- 规范最短：多字节编码的最后一个字节不得为 `0x00`（否则等价于更短编码，非规范）；第 3 字节之后不得再有续字节。
- `width==0` 或 `height==0` → `ERR_DIMENSIONS`。`width>65536` 或 `height>65536` → `ERR_LIMIT`。需要第 4 个字节才能结束、或前 3 字节已超过上限 → `ERR_LIMIT`；非最短编码 → `ERR_GRAMMAR`。
- 宽高用 u64 推导 raw 字节数：RGB24=`3wh`，RGBA32=`4wh`，I420=`wh+2cwch`，YUVA420P=`2wh+2cwch`（cw=ceil(w/2)，ch=ceil(h/2)）。要求 `raw_bytes <= 0xFFFFFFFF`，否则 `ERR_LIMIT`。解码者可另设更小资源上限（例如 256 MiB）并以 `ERR_LIMIT` 或 `ERR_CAPACITY` 拒绝；编码器不得输出超过规范上限的流。
- 宽高上限沿用 QNC1 v1 的 65,536（旧 QNRG/QNA9 的 2^24 维不属于 QNC2 包络）。

## 5. 校验顺序、错误与提交语义

符号错误码（C99 可用 `QNC2_` 前缀）：`OK, ERR_ARG, ERR_IO, ERR_CAPACITY, ERR_MAGIC, ERR_LEGACY, ERR_FLAGS, ERR_DIMENSIONS, ERR_LIMIT, ERR_TRUNCATED, ERR_TRAILING, ERR_PADDING, ERR_CRC, ERR_GRAMMAR, ERR_BITS, ERR_PREFIX, ERR_RUN, ERR_OVERFLOW, ERR_UNSUPPORTED`。流式内部可另有 `NEED_MORE`（非终态、非错误）。

### 5.1 全量（一次性）解码顺序
1. `stream==NULL` → `ERR_ARG`；`len<4` → `ERR_TRUNCATED`；前 4 B 若是已知旧 magic（`QNC1`、`QNRG`、`QNY8`、`QNY9`、`QNA9`、`QNXT`）→ `ERR_LEGACY`；否则若不等于 `QNC2` → `ERR_MAGIC`。
2. 不足 5 B → `ERR_TRUNCATED`；layoutflags 不在合法表 → `ERR_FLAGS`（已识别但未实现的合法 profile 可在实现层返回 `ERR_UNSUPPORTED`；不得按别的 profile 解）。
3. 读 width/height ULEB128：字节不足 → `ERR_TRUNCATED`；非规范 → `ERR_GRAMMAR`；超限 → `ERR_LIMIT`；0 → `ERR_DIMENSIONS`；再算 raw_bytes 并检查 ≤0xFFFFFFFF（→ `ERR_LIMIT`）与资源上限（→ `ERR_LIMIT`/`ERR_CAPACITY`）。
4. 载荷解析：按 profile 语法从偏移 H 开始消费位流。解析所需位超出可用载荷区域（`len-4` 字节之外）→ `ERR_TRUNCATED`。语法/标签错误按 §3 或 §6。
5. 解析完成得消耗位数 p：`payload_bytes=ceil(p/8)`。若 `H+payload_bytes+4 < len` → `ERR_TRAILING`；若 `> len` → `ERR_TRUNCATED`（先比较长度，再验补零与 CRC）。
6. 若 `p%8 != 0`，末载荷字节的高 `8-(p%8)` 位必须为 0，否则 `ERR_PADDING`。
7. 计算 `crc32(stream[0..H+payload_bytes-1])` 与尾 4 B 小端值比较，不等 → `ERR_CRC`。
8. 全部通过才返回 `OK` 并置 committed；此前写入输出缓冲的字节均为 tentative，调用方在非 OK 时必须丢弃。

### 5.2 流式解码
- 状态：`HEADER`（逐字节收齐 magic/flags/两个 ULEB128）→ `PAYLOAD`（按 profile 增量解析）→ `TAIL`（收 4 B CRC）→ `COMPLETE`；任何错误进入粘滞 `FAILED`。
- `feed(buf,n)` 只能返回 `NEED_MORE`（已接受）或错误；若在 `COMPLETE` 后再收到非零字节 → `ERR_TRAILING`。`finish()` 声明输入结束：只有 `COMPLETE` 才返回 `OK` 且 `committed=true`；否则 `ERR_TRUNCATED`（不提交）。
- 头前缀（4/5/6..11 B）应收紧到可判早失败：magic、flags、ULEB128 非法可在对应字节到达时立即失败；不需要等完整载荷。
- 解析以行为/块为单位：不足一个完整单元所需位时回滚该单元的草稿状态，等下一片。CRC 校验通过前输出为 tentative；实现可写调用方整幅输出缓冲但不得置 committed。要支持“边产出边不可撤回交付”需要整帧暂存或分段校验，QNC2 v1 不提供，失败时调用方必须丢弃输出。
- 尾 4 B 收齐后才核对全流 CRC；CRC 失败 → `ERR_CRC`。

### 5.3 版本/互操作
- 旧 QNC1 解码器：看到 `QNC2` magic → 非 `QNC1` 即拒绝；未知 version 的 QNC1 仍拒绝。
- QNC2 解码器：旧 magic → `ERR_LEGACY`；不认识的 layoutflags → `ERR_FLAGS`；未实现的合法 profile → `ERR_UNSUPPORTED`。
- 不得从旧 QNA9/QNY9 等流自动猜测 QNC2 profile；迁移工具必须显式重打包（本任务不改旧流）。

## 6. SYNTAX=1：YUVA420P ROWRUN 行段扩展（实验，本轮新增）

仅当 `layoutflags=0x0D`（LAYOUT=1, ALPHA=1, SYNTAX=1）。几何、四平面 Y→U→V→A、A 在全分辨率末平面、RAW 布局均与 YUVA10 相同。它**复用 YUVA10 的行内块语法**（flags7：短尾 GH、标签14、zero-RUN、UP、LEFT），只替换每行的整行 COPY 标志。

### 6.1 行级包络

对每个平面 `pw×ph`、`y=0..ph-1`，行首读取如下前缀码（按位读取，不按字节对齐）：

| 前缀 | 名称 | 后续字段 | 含义 |
|---|---|---|---|
| `0` | CODED_ROW | 该行的 YUVA10 块编码 | 按 YUVA10 §2.2–2.5 编码一行：16 样本完整块的 GH16（LEFT/UP 选择、zero-RUN）、行末 `n=1..15` 短尾 GH；**不再写 YUVA10 的 per-row COPY 位**（该 `0` 位就是 y>0 时的非复制信号） |
| `10` | REPEAT_RUN | Elias gamma(n) | 仅 y>0；把上一行的 `pw` 字节原样复制到接下来 n 行；`n>=1`，`n<=ph-y`；y==0 → `ERR_PREFIX` |
| `11` | CONST_RUN | 8 bit 样本值 v，Elias gamma(n) | 接下来 n 行全部为 pw 个字节 v；`n>=1`，`n<=ph-y`；任意 y（含 y=0）；v 的 8 bit 按 LSB-first 逐位写入（等价于写一个 8-bit 样本值） |

- 处理完一个 token 后：CODED_ROW 使 y+=1；REPEAT_RUN/CONST_RUN 使 y+=n。平面内所有行被恰好覆盖；不足/越过平面剩余行 → `ERR_RUN`（REPEAT_RUN 在 y=0 → `ERR_PREFIX`）。
- 每个平面重置“上一行”状态（没有跨平面复制）。上一行初值为全 0 仅在块语法 UP/预测需要时由 `y>0` 条件保证不可用；REPEAT_RUN 在 y=0 被禁止。
- CODED_ROW 解码时 `above` = 同一平面上一已解行（y>0 时）；y 为该行实际行号。若前面是 run，上一行就是该 run 的填充内容。LEFT 在每行首样本重置为 0，与 YUVA10 相同。
- 不按行、不按平面、不按 run 对齐字节；整帧最后一个位后只补齐一次。帧末未使用高位必须为 0。

### 6.2 Elias gamma 计数（n 为正整数，不是 n-1）

令 `k = floor(log2(n))`，则 `k∈[0,16]`（n≤65536）。编码写：k 个 `0` bit，随后写 n 的 `(k+1)` 位无符号二进制，**最高位先**（先 `1`，再 n 的 k 个低位 bit 从高到低）。总长 `2k+1` bit。

| n | k | 位序列（按写入先后） | 长度 |
|---:|---:|---|---:|
| 1 | 0 | `1` | 1 |
| 2 | 1 | `0 10` | 3 |
| 3 | 1 | `0 11` | 3 |
| 4 | 2 | `00 100` | 5 |
| 255 | 7 | 7 个 `0` + `11111111` | 15 |
| 256 | 8 | 8 个 `0` + `1` 后 8 个 `0` | 17 |

解码：先逐 bit 读到第一个 `1`，此前读到的 `0` 个数为 k；若 k>16 或读不到 `1`（输入结束）按 §5/§6.4 处理。随后读 k 个 bit 组成 r（**先读到的为高位**，`r=(r<<1)|bit`），`n=(1<<k)|r`。检查 `n>=1`（恒真）且 `n<=ph-y`；否则 `ERR_RUN`。位读取始终按载荷 LSB-first 字节内位序（bit0 先），gamma 的“最高位先”指逻辑位序列先写，不是 MSB-first 字节。

### 6.3 编码器单遍策略（规范化但不强制解码端）

编码器按 Y→U→V→A、每平面 y 递增，从输入一次读取一行（只读一次、不预扫描整图、不回填）。维护 `prev` 上一行、`cur` 当前行与一个待定 run `(kind,value,count)`：
1. 读入一行后判断是否常量行（整行 `pw` 个字节相同）及常量值 v；非常量行时与 `prev` 逐字节比较是否相同。
2. 若为常量行 v：若待定 run 是 CONST_RUN 且值 v，递增 count；否则 flush 旧 run，开始新 CONST_RUN(v,1)。否则若 `y>0` 且行等于 `prev`：若待定 run 是 REPEAT_RUN，递增 count；否则 flush，开始 REPEAT_RUN(1)。否则 flush 旧 run，立即写 CODED_ROW（`0` 位 + 该行块编码）。
3. 行处理结束令 `prev=cur`。遇首个异值/非重复行时先 flush 待定 run 再写当前行；待定 run 只保存种类/值/计数，不保存多行数据。平面结束或 EOF 时 flush。

解码器不依赖该选择策略：合法前缀一律按 §6.1 解码。编码器无需逐帧/逐平面预扫描；常量前缀在遇到首个不同值时结束并继续，常数计数只随输入递增，flush 时可增量追加输出。

### 6.4 错误与边界

- REPEAT_RUN y==0 → `ERR_PREFIX`；n>ph-y → `ERR_RUN`；gamma k>16 → `ERR_RUN`。
- CONST_RUN 的 v 任意 0..255（不设颜色特例）；n 同上限。
- CODED_ROW 内所有 YUVA10 flags7 错误按 §3 映射；y=0 出现 UP 前缀 → `ERR_PREFIX`；UP body 标签15 → `ERR_GRAMMAR`；标签14 转义后 u<4 → `ERR_GRAMMAR`；RUN 越行或不足 → `ERR_RUN`；Rice 一元 q>255 或 u>255 → `ERR_BITS`；位不足且已到输入结束 → `ERR_TRUNCATED`。
- 平面行数/宽高必须精确消耗；任一 run 不得跨平面或跨帧尾；帧后尾随字节 `ERR_TRAILING`；补零非零 `ERR_PADDING`；CRC 不符 `ERR_CRC`。

### 6.5 最小示例（256×256 四平面常量，非规范补零之外的字节随实际值变化）

若 Y,U,V,A 各为单值常量（所有行/平面值为 v）：编码器在每个平面写一个 CONST_RUN：`11` + 8-bit v + gamma(ph)。Y/A：`2+8+gamma(256)=27` bit；U/V：`2+8+gamma(128)=25` bit；四平面共 104 bit = 13 B。W=H=256 时头为 4+1+2+2=9 B，尾 4 B，**总 26 B**。原型已对 5 组任意常值（含 0/半透明）以及两个实际 256×256 纯色样本（syn_flat_transparent、syn_flat_semitransparent）编码→解码回环并逐字节核验，实际总字节均为 26 B（QOY4 为 34 B，QNA9 v2 为 146/150 B）；逐项证据见 REPORT 与 results/comparison.csv。

## 7. 复杂度与线数归属

QNC2 容器必要部分：magic/头/ULEB128/CRC/长度补零校验/错误分类、全量入口与流式头/尾状态机，应计入核心预算；YUVA ROWRUN 的行包络与编码器 run 状态机属于实验 profile，若正式冻结则计入核心，否则作为适配器单列。实际行数见 REPORT 的“预算归属”表。
