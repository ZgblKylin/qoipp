# QNC2 RGBA11：RGBA 第二颜色表 64/256/1024 槽（v1，本轮冻结草案）

本文定义第十一轮 RGBA11 实验候选：在 QNC2 外壳与 RGBA10 载荷之上，为 RGBA32 增加一张可选的、零初始化的直接映射第二颜色表 `t2`。新增 `layoutflags=0x1C/0x24/0x2C`，对应 `b=6/8/10` 槽（64/256/1024）。QNC2 外壳（magic、layoutflags、最短 ULEB128 宽高、LSB-first 载荷、全流 4 B CRC、尾/补零/错误语义）沿用 [container10/FORMAT.md](../container10/FORMAT.md)，本文不改变它。

对应实现是本目录的 [qn_rgba11.hpp](qn_rgba11.hpp)；工具 [rgba11_tool.cpp](rgba11_tool.cpp)；自测 [rgba11_test.cpp](rgba11_test.cpp)；实际数据与结论见 [REPORT.md](REPORT.md) 与 [results/](results/)。**实验格式，不是 QOI/QOY 兼容格式，也不是最终产品容器；不给出性能/SIMD/CUDA 结论。**

旧 45 项与第十轮新 74 项都已被候选选择使用，均为设计集，不是新留出。本轮不按帧/图择配置：每个流由固定 layoutflags 唯一决定语法。

## 1. 与历史 profiles 的关系

| layoutflags | LAYOUT | ALPHA | SYNTAX | 载荷 | 本实现角色 |
|---:|---:|---:|---:|---|---|
| `0x04` | 0 | 1 | 0 | RGBA10（无第二表；[rgba10/FORMAT.md](../rgba10/FORMAT.md)） | 历史对照/回归；AUTO 解码保留原义，编码器可重新生成用于回归 |
| `0x1C` | 0 | 1 | 3 | 本文 RGBA + 第二表 `b=6`（64 槽） | 正式候选 |
| `0x24` | 0 | 1 | 4 | 本文 RGBA + 第二表 `b=8`（256 槽） | 正式候选 |
| `0x2C` | 0 | 1 | 5 | 本文 RGBA + 第二表 `b=10`（1024 槽） | 正式候选 |

- `SYNTAX → b` 固定：3→6，4→8，5→10。不得从同一 flags 猜 b，也不按流内容推断；旗标与 b 一一对应。其它组合（如 `0x14`、`0x34`、`0x3C`、LAYOUT≠0、ALPHA=0、bits 6..7 非 0）对 RGBA 解码器是 `ERR_FLAGS`。
- 其它 QNC2 历史 cards（`0x00` RGB24、`0x01` I420、`0x05` YUVA baseline、`0x0D` YUVA ROWRUN）含义不变；本 RGBA-only 实现对其合法 flags 报 `ERR_UNSUPPORTED`。第十一轮 lead 暂定的 YUVA 候选 `0x15` 也按合法非 RGBA flags 报 `ERR_UNSUPPORTED`，不在本文解码范围。
- 每个新 flags 使用同一份 RGBA 载荷语法，只由 `b` 决定第二表大小与 INDEX2 高位宽度。旧 `0x04` 永远没有第二表；其 `0xE0..0xFD` 仍是非法保留码字（不得按 INDEX2 解释）。
- **兼容边界**：旧 container10 C++ 解码器与旧冻结 C99 参考对 `0x1C/0x24/0x2C` 返回 `ERR_FLAGS`/`QOI_NEXT_ERR_FLAGS`；旧 `QNA9` v2 等旧 magic 仍由新解码器判 `ERR_LEGACY`。新解码器若被显式要求某个 profile（`expect=0x1C/0x24/0x2C/0x04`），flags 不等于它即 `ERR_FLAGS`，包括新 profile 解码器拒绝旧 `0x04`；AUTO 则严格按 flags 选择 0x04 旧语法或对应 b 的新语法，不混解。

## 2. QNC2 外壳（沿用 container10）

```
字节 0..3   magic `QNC2` = 51 4E 43 32
字节 4      layoutflags（上表）
字节 5..    width  ULEB128（最短，1..3 B）
            height ULEB128（最短，1..3 B）
            载荷（本文第 3..7 节；由宽高与 profile 自定界）
末 4 字节   CRC32 u32LE = CRC-32/ISO-HDLC(字节 0 .. total-5)
```

- 头长 `H = 5 + len(width) + len(height)`，即 7..11 B；无单独 version/header_bytes/raw_size/payload_bits。版本由 magic 的 `2` 固定；不兼容布局换 magic 或 flags，旧 flags 原义不改。
- width/height ∈ [1,65536]，ULEB128 必须最短（末字节 0x00 的多字节编码 → `ERR_GRAMMAR`）；0 维 → `ERR_DIMENSIONS`；>65536、需第 4 字节或前 3 字节超限 → `ERR_LIMIT`。原始字节数 `4*W*H` 必须 ≤ `0xFFFFFFFF`，否则 `ERR_LIMIT`。
- 载荷 LSB-first：字段值 bit0 先写，字节内低位先填；只在整帧末尾补齐到字节边界；最后载荷字节未用高位必须为 0。解码器解析得实际消耗位数 `p`，`payload_bytes=ceil(p/8)`，合法总长必须恰为 `H+payload_bytes+4`（不得多/少）。
- CRC 覆盖 `[0,H+payload_bytes)`（全部头字节+全部载荷整字节，含最后字节零补齐位），存为末 4 B 小端；CRC 自身不参与。算法 CRC-32/ISO-HDLC（反射多项式 `0xEDB88320`，初/终异或 `0xFFFFFFFF`）。
- COPY_UP 预算、RUN 跨行、尾规则等沿用 RGBA10：见第 6 节。

## 3. 状态、打包与第二表哈希

- `v = R<<24 | G<<16 | B<<8 | A`（完整 RGBA32；透明像素的 RGB 不丢弃、不预乘、不转换）。
- `prev` 初值 `0x000000FF`（R=0,G=0,B=0,A=255），跨行保持。
- 原 `color[64]` 初值全 0；`qoi_slot(v)=(3R+5G+7B+11A)&63`。旧 QOI 码字/旧 17-bit REF17 语义完全同 RGBA10。
- `hint[64]` 仅编码器：初值全 0；对每个 `v != prev` 的像素，`rgbkey=(3R+5G+7B)&63`；先读旧 `hint[rgbkey]` 与旧 `color` 快照，选码后设置 `hint[rgbkey]=qoi_slot(v)`；所有路径（含 GW8/COPY_UP/RUN 中的变化像素、短尾）统一维护。解码器没有 `hint`。
- **第二表 `t2[0..2^b-1]`**：32-bit RGBA 值，初值全 0（包括所有槽）。`b` 固定为 6/8/10。
  ```
  bucket_b(v) = ((uint32_t)(v * 2654435761u)) >> (32 - b)
  ```
  乘法按 mod 2^32 回绕，取乘积最高 b 位；等价 `b=6 → >>26`，`b=8 → >>24`，`b=10 → >>22`。`v=0` 的 bucket 为 0。
  - 例：`v=0x080808FF` 的 bucket 为 b=6:42，b=8:170，b=10:682，严格满足嵌套关系 `bucket_10>>4==bucket_6`、`bucket_10>>2==bucket_8`。
- 编码器 `t2` 写入只发生在 `v != prev` 的像素，且在查表/选码完成之后；解码器同样在重建出 `v != prev` 时写。写入位置恒为 `bucket_b(v)`，所以任何被写过的槽都满足 `t2[slot]` 的 bucket 等于 slot；槽 0 的初值 0 也满足 `bucket_b(0)=0`。
- `t2` 是直接映射表：写入会覆盖同 bucket 旧值；解码器不做全表搜索，也没有第二份 hint。

## 4. 像素码字与新增 INDEX2

在 MASK 的已变化像素与短尾 `same=0` 后使用；首 8 bit 记为 `b0`（LSB-first 读入的 8-bit 数值）：

| b0 | 码字 | 位数 | 语义 |
|---|---|---:|---|
| `0x00..0x3F` | INDEX | 8 | `slot=b0&63`，`v=color[slot]` |
| `0x40..0x7F` | DIFF | 8 | 同 RGBA10 |
| `0x80..0xBF` | LUMA | 16 | 同 RGBA10（再读 8 bit） |
| `0xC0..0xDF` | REF17 | 17 | 同 RGBA10（再读 1 bit 槽高位+8 bit 新 A） |
| **`0xE0..0xEF`** | **INDEX2**（仅 `b=6/8/10`） | **4+b = 10/12/14** | 见 §4.1；`0x04` 中非法 |
| `0xF0..0xFD` | 非法 | — | `ERR_GRAMMAR`（全部 RGBA profiles） |
| `0xFE` | RGB literal | 32 | 再读 R,G,B；A=prev.A |
| `0xFF` | RGBA literal | 40 | 再读 R,G,B,A |

### 4.1 INDEX2 位布局

当前 profile 的 `b∈{6,8,10}`。对 0-based `idx∈[0,2^b-1]`：

```
先写 8-bit 字段  0xE0 | (idx & 0x0F)     // 高半字节 1110 为前缀，低半字节是 idx 低 4 位
再写 (b-4)-bit   idx >> 4               // LSB-first；b-4 = 2/4/6
共 4+b bit
```

- 解码：读 `b0`，若 `(b0&0xF0)==0xE0` 且当前 profile `b>0`，则 `lo=b0&15`；再读 `b-4` bit 得 `hi`；`idx=lo|(hi<<4)`（必在范围内）。然后 `v=t2[idx]`，并**校验 `idx==bucket_b(v)`**；不相等返回 `ERR_GRAMMAR`。
- 为什么需要该校验：未写入的非 0 槽读出 `t2[idx]=0`，此时 `v=0` 而 `bucket_b(0)=0≠idx`，属于“非法未命中索引”，必须拒绝。槽 0 的零初始化 `v=0,idx=0` 满足等式，是合法命中（虽然规范编码器在首像素有更便宜的旧 INDEX0，通常不会选它）。任何被写过的槽都保持 `slot==bucket_b(t2[slot])` 不变量；该校验不会拒绝规范编码流，也不会把任意槽内容误当命中。
- 校验通过后：`color[qoi_slot(v)]=v; prev=v; changed++`；`t2` 在 `v!=旧prev` 时写回 `t2[bucket_b(v)]=v`（此处 `idx==bucket` 且已是 v，写回幂等）。`left` 的组末重算仍按实际输出像素（见 §5）。
- 等价性：首字节 8-bit 字段按 LSB-first 写入时，最低位先发 `idx` 的 bit0；`0xE1` 保存 `idx` 低 4 位=1 且高半字节为 `1110`。高位字段紧接其后，**不是字节对齐**，可以跨字节；整个码字可出现在任意 bit 偏移处（MASK 内或短尾 `same=0` 后）。
- `0x04` profile 中 `0xE0..0xFD` 全部 `ERR_GRAMMAR`，不按新 INDEX2 解释；新 profile 中 `0xF0..0xFD` 仍 `ERR_GRAMMAR`。

## 5. 全路径状态流（编码器与解码器必须一致）

### 5.1 编码器

扫描顺序为行主序、每行先 8 像素完整组（`x=0,8,...`）后行尾短尾 `W%8`。对每个完整组，先逐像素（k=0..7）：
1. 以输入像素计算 GW8 域残差；即使该像素 `v==prev` 也更新行内 `left`（残差域连续性，同 RGBA10）。
2. 若 `v==prev`：不发码字、不更新 `color/hint/t2/prev`、`mask` 该 bit=0；继续。
3. 若 `v!=prev`：置 `mask` bit、`changes++`，用当前 `(prev,color,hint,t2)` 走 §6 选码，得到该像素码长与状态槽；`pxbits += bits`；**立即提交** `color[slot]=v; prev=v; hint[rgbkey]=slot; t2[bucket_b(v)]=v`。同组后续像素看到前一像素更新后的状态。

整组 8 像素扫描完后：
- 若 `changes==0`：进入 pending RUN（每 256 组前先 flush 旧 RUN；每组恰 10 bit；不写其它 bit；`stats.groups/flat/run` 计入）。
- 否则先 flush pending RUN；计算 `cost_gw=13+8*(wR+wG+wB+wA)`（4 个 3-bit 宽度码，宽=zigzag 宽度 0/2..8）与 `cost_mask=11+Σ该组变化像素所选码字位数`（前缀 3+mask 8 plus words；新 INDEX2 计 4+b，旧 REF17 计 17，……）。
- 若 `equal_up`：`y>0 && 4W<=49152 && 本组32B==上一行同 x 32B` → 写 3 bit `111` COPY_UP（只要 `changes>0`；`changes==0` 优先 RUN，不写 COPY_UP）。
- 否则若 `cost_gw<=cost_mask`（相等取 GW8）→ GW8：写 `0` 1 bit + 4×3-bit 宽度码 + 对 k=0..7 依次写 (R-G,G,B-G,A) 各宽度残差（pixel-interleaved，同 RGBA10）。
- 否则 MASK：写 `110` + 8-bit mask + 对 mask=1 的像素按 k 顺序写其已选码字（旧 INDEX/DIFF/LUMA/RGB/RGBA/REF17 原样；INDEX2 按 §4.1）；mask=0 像素不写数据。

每组结束后 `left` 等价于由该组最后输出像素重算 `(R-G,G,B-G,A)`（对 GW8 同样）；行首 `left` 清 0。完整组扫描后先 flush pending RUN，再处理短尾。

短尾（`x=W-r..W-1`，`r=W%8`）：每个像素写 1 bit `same`；`v==prev` → 写 `1`（无码字、不改状态）；`v!=prev` → 写 `0` 后按 §6 选码并提交状态（同完整组选码，`hint/t2/color/prev` 更新）。短尾不更新 `left`（无后续完整组），每行先 flush 旧 RUN 再进短尾。

`finish()`：flush 行尾残留（正常为 0）、把不足 8 bit 的累积补零为最后载荷字节、对全部已有字节算 CRC 并追加 4 B。编码器必须对每个 `v!=prev` 像素先查后写；不得只修改实际写出码字的像素而遗漏 GW8/COPY_UP 等未发码字路径。

### 5.2 解码器

帧初：`color[64]=0; t2[2^b]=0; prev=0x000000FF`；无 hint。每行 `left=0`。
- **GW8**：读 4×3-bit 宽度码与像素交织残差，重建 `r,g,b,a`，写输出并得到 `v`。普通像素更新：若 `v!=prev`：`color[qoi_slot(v)]=v; t2[bucket_b(v)]=v; prev=v; ++changed`；若 `v==prev` 不更新。
- **RUN**：读 8-bit `count_minus_1`，`n=count_minus_1+1`；若 `n > W/8 - x/8` → `ERR_RUN`；输出 n 组×8 个 `prev`；不改任何状态（`prev/color/t2` 都不变）；不跨行。
- **MASK**：读 8-bit mask；k=0..7：bit=0 输出当前 `prev` 不更新；bit=1 读一个 §4 像素码字得到 `v` 并按下面显式码字规则提交状态；随后写像素。
- **COPY_UP**：仅 `y>0` 且 `4W<=49152`（否则 `ERR_PREFIX`）；把上一行同 x 的 32 B 原样复制到输出；对其中 8 个像素逐一重建 `v` 并执行普通像素更新（`v!=prev` 才改 `color/t2/prev/changed`）。
- **短尾**：读 1 bit `same`；1=输出当前 `prev`（不改状态，不计 changed）；0=读一个像素码字并提交；写入像素。
- **显式旧码字**（INDEX/DIFF/LUMA/RGB/RGBA/REF17）：按旧 RGBA10 规则得 `v`；`oldprev=prev`（本像素前）；然后**无条件** `color[qoi_slot(v)]=v; prev=v; ++changed`（即使 `v==oldprev`，旧语义保留）；`t2` 仅当 `v!=oldprev` 时 `t2[bucket_b(v)]=v`。规范编码流只在 `v!=prev` 发显式码字，故规范流中两者一致；对非规范但可解的旧码字流本规则唯一。
- **INDEX2**：按 §4.1 得 `idx, v` 并校验 `idx==bucket_b(v)`；通过后 `color[qoi_slot(v)]=v; prev=v; ++changed`；`t2` 在 `v!=旧prev` 时写回（幂等）。校验失败 `ERR_GRAMMAR`，不输出该像素的最终结果。
- 每个完整组（GW8/COPY_UP/MASK/RUN 的每个 n 组）结束后按最后输出像素重算 `left`：`R-G mod 256, G, B-G mod 256, A`；RUN 的最后一像素为 `prev`。短尾不参与 left。
- 解码完全按重建像素维护 `color/t2`；失败（含语法/截断/CRC/padding）前写入的输出是暂存的，调用方不得视为已提交（一次性 API 只有全部校验通过才返回 OK）。

## 6. 编码器选码（新增第二表）

仅对 `v!=prev`。先用**写入前**的 `prev,color,hint,t2` 计算旧最佳码字及位数：

| 次序 | 条件（旧次态） | 旧码字 | 旧位数 |
|---:|---|---|---:|
| 1 | `color[qoi_slot(v)] == v` | 旧 INDEX（`slot`） | 8 |
| 2 | 否则 `A != prev.A`，且旧 `hint[rgbkey]` 的 `color[h].RGB == v.RGB` | REF17（槽 h，新 A） | 17 |
| 3 | 否则 `A != prev.A` | RGBA literal `0xFF R G B A` | 40 |
| 4 | 否则（A 相同）旧 QOI 差分/luma 规则命中 | DIFF | 8 |
| 5 | 否则（A 相同）旧 luma 规则命中 | LUMA | 16 |
| 6 | 否则（A 相同） | RGB literal `0xFE R G B`（A=prev.A） | 32 |

旧规则细节同 [rgba10/FORMAT.md](../rgba10/FORMAT.md) §5：`h` 取旧 hint 快照；`color[h].RGB` 必须精确等于当前 RGB；旧 INDEX 优先级最高；diff/luma 的 signed mod256 条件、回落顺序不变。

**第二表候选**：仅当 `b>0`（0x04 无此步），计算 `idx=bucket_b(v)`；若 `t2[idx]==v`（完整 32-bit 相等）且 `4+b < 旧最佳位数`（严格更短），选 INDEX2：位长 `4+b`，`index2=idx`；否则保留旧最佳码字。相等不用新码字。实际旧最佳位数集合为 `{8,16,17,32,40}`，新位长为 `{10,12,14}`，数值上无相等情形；规则仍按严格小于定义。

- 因此：旧 INDEX8/DIFF8 永远胜过 INDEX2；LUMA16/RGB32/RGBA40/REF17(17) 在该槽命中时被相应更短的 INDEX2 替换（三种 b 的 4+b 都 <16/17/32/40）。旧 REF17 在槽未命中时仍可发 17 bit；旧 INDEX/DIFF 即使 t2 命中也不变。
- “完整 RGBA 相等”：仅同 RGB 不同 A 不算命中；`t2[idx]` 要与 `v` 的 R,G,B,A 四位全部相等。透明隐藏 RGB 保持：透明像素仍是完整 RGBA 值，按普通值选码/建表/回环。
- 选定码字之后才提交：`color[qoi_slot(v)]=v; hint[rgbkey]=qoi_slot(v); t2[bucket_b(v)]=v; prev=v; ++changed`。查 t2 必须在写 t2 之前；“先查后写”。
- **非规范消融策略 `no17`（不属于正式 profiles）**：仅编码器调优对照——把上表第 2 行禁用（`A != prev.A` 且 hint 未命中时一律先按 RGBA literal 40），再按同一 `t2[idx]==v && 4+b<旧位数` 规则用 INDEX2。流仍是合法 `0x24` 载荷、无需任何解码旗标；解码器不能也不应推测编码器策略。该消融不计入 357 条正式流，不逐图选择。

## 7. 解码校验顺序、错误码与边界

### 7.1 一次性解码顺序（本实现）
1. `stream==NULL` → `ERR_ARG`；显式 `expect` 非法 → `ERR_ARG`。`len<4` → `ERR_TRUNCATED`。前 4 B 为旧 magic（`QNC1`,`QNRG`,`QNRY`,`QNY8`,`QNY9`,`QNA9`,`QNXT`）→ `ERR_LEGACY`；否则不等于 `QNC2` → `ERR_MAGIC`。
2. 不足 5 B → `ERR_TRUNCATED`；layoutflags：若为 RGBA flags `0x04/0x1C/0x24/0x2C` 继续，此时若显式 `expect` 非 AUTO 且不等于该 flags → `ERR_FLAGS`；若不是 RGBA flags 但属于其它已知合法 QNC2 flags（`0x00,0x01,0x05,0x0D`，及本轮暂定 `0x15`）→ `ERR_UNSUPPORTED`（无论 `expect` 为何）；否则 → `ERR_FLAGS`。
3. 读 width/height ULEB128：字节不足 → `ERR_TRUNCATED`；非最短末零组 → `ERR_GRAMMAR`；>65536 或需要第 4 字节 → `ERR_LIMIT`；任一为 0 → `ERR_DIMENSIONS`。计算 `raw=4*W*H`；> `0xFFFFFFFF` → `ERR_LIMIT`。`raw_len_out` 在头合法后写所需 raw 字节数。
4. `len < H+4` → `ERR_TRUNCATED`；`raw==NULL` 或容量不足 → `ERR_CAPACITY`（可用于先查询所需大小）。
5. 按对应 profile 语法从 `H` 开始消费载荷；读位不足 → `ERR_TRUNCATED`；其它语法错误按 §7.2。解析完成的位数 `p`；`payload_bytes=ceil(p/8)`。若 `payload_bytes` < 实际载荷字节数（`len-H-4`）→ `ERR_TRAILING`；若 > → `ERR_TRUNCATED`（通常已先触发读位不足）。
6. 若 `p%8!=0`，末载荷字节高 `8-(p%8)` 位必须为 0，否则 `ERR_PADDING`。
7. `crc32(stream[0..len-4)) == get32le(stream+len-4)`，否则 `ERR_CRC`。
8. 全部通过才返回 OK 并提交整幅输出。头/载荷被破坏可能先触发语法错误或 CRC；任何错误都绝不返回 OK。

注：由于载荷自定界，任意严格前缀（任意 cut < 完整长度）在本实现下均非 OK（通常 `ERR_TRUNCATED`）；尾随/插入字节 → `ERR_TRAILING`（若 CRC 未同步则 CRC 类错误，仍非 OK）；篡改末载荷字节但保留 CRC 可能先 `ERR_GRAMMAR`/`ERR_PADDING`/`ERR_CRC`，均不提交。

### 7.2 载荷错误映射

| 情况 | 错误码 |
|---|---|
| INDEX2 的 `idx!=bucket_b(v)`（未写入非 0 槽/非法未命中） | `ERR_GRAMMAR` |
| 首字节 `0xF0..0xFD`；`0x04` 中 `0xE0..0xEF` | `ERR_GRAMMAR` |
| 位流提前耗尽（任意字段/残差/高位/尾字段） | `ERR_TRUNCATED` |
| RUN 的组数 > 本行剩余完整组数 | `ERR_RUN` |
| y==0 或 `4W>49152` 时出现 COPY_UP | `ERR_PREFIX` |
| 载荷字节多出（未消耗整字节） | `ERR_TRAILING` |
| 末字节未用高位非零 | `ERR_PADDING` |
| 全流 CRC 不符 | `ERR_CRC` |
| 未知/非法 layoutflags（包括错误 SYNTAX 与 LAYOUT/ALPHA 组合） | `ERR_FLAGS` |
| 合法但非本 RGBA 实现支持的 profile | `ERR_UNSUPPORTED` |
| 旧 magic | `ERR_LEGACY` |

### 7.3 边界与上限

- COPY_UP：`4W<=49152` 即 `W<=12288` 合法；`W=12289`（49156 B）不允许，即使 y>0。`W=12288,H=2` 的重复行可用 COPY_UP；`W=12289,H=2` 必须用其它模式（实测见 REPORT）。
- RUN：每组 8 像素，单码最多 256 组（2048 像素），不得跨行，不在短尾使用；`changes==0` 的连续组、遇到变化组或行尾必须 flush。
- 短尾 `W%8`：每像素 1 bit same + 可选码字；新 INDEX2 在短尾的码长仍 4+b；短尾不更新 left。
- 最坏码长上界：头 ≤11 B + 4 B CRC + 载荷 ≤ `2*raw+64` B（旧 RGBA10/QNA9 上界同口径，INDEX2 只会替代更长旧码字，不会提高最坏值）；故本实现给出 `encode_bound_rgba11(W,H)=2*4WH+128`。实现实际输出不超过该界。
- 第二表结构占用 4×2^b B（b=6/8/10 → 256/1024/4096 B）。这是格式的算法状态，不是本轮性能/内存测量结论。

## 8. 实际测试向量（由 rgba11_tool encode 生成并回环）

以下均为完整 QNC2 流（含 CRC），工具编码后已经以显式 profile 与 AUTO 解码逐字节回环。

### v1：W=1,H=1 raw `[00 00 00 00]`

首像素 `v=0` 同时命中旧零槽 `color[0]` 与新零槽 `t2[0]`；旧 INDEX（8 bit）更短，所以不发 INDEX2。载荷 `same=0` 1 bit + INDEX0 8 bit = 9 bit。

```
0x1C (b=6):  514e43321c0101 0000 d72f089f  (13 B, payload_bits=9)
              sha256=a61ce90d9b5b0c63bbcf07a6766620805bb82ff763f064644a8777594cf21891
0x24 (b=8):  514e4332240101 0000 90dc590e  (13 B, payload_bits=9)
              sha256=fd1fb76323b7dad4a6cc0f409e8e9e333c857cbaad97a98de1f29e23750e845d
0x2C (b=10): 514e43322c0101 0000 5197293e  (13 B, payload_bits=9)
              sha256=82aeb739513ef1bd97f4ee288b49408201c8fccc0392e533f67921316840bce4
```

### v2：W=1,H=1 raw `[01 02 03 04]`，`0x24`（b=8）

`prev=(0,0,0,255)`，A 不同且 hint 不匹配 → RGBA literal 40 bit；`t2[bucket(v)]` 未命中。载荷 = `same=0` + `0xFF 01 02 03 04` = 41 bit。

```
514e4332240101 fe0304060800 a25a58bf  (17 B, payload_bits=41, qoi_ref17=0, qoi_index2=0)
sha256=a51b0dbf657c56dbb14c31549a34815fff654e2cec2a35336ac6088d7dfb66a4
```

### v3：W=3,H=1 raw `[(00 00 00 01),(00 00 00 41),(00 00 00 01)]`（**勘误**：原文此处误写`00 00 00 65`；所列18B/49bit流实际对应A=0x41，若用0x65会得到17B/45bit且INDEX2不命中），`0x24`（b=8）

首像素 REF17(slot0,A=1)；第二像素同 RGB 不同 A 也发 REF17(slot11,A=0x41) 并覆盖旧槽 11；第三像素同 v 在 t2 的 bucket(0x00000001)=158 命中，12 bit 的 INDEX2 严格短于 17 bit REF17，被选中。`qoi_ref17=2, qoi_index2=1, payload_bits=49`，验证 REF17 与 INDEX2 并存与状态更新。

```
514e4332240301 80055816c43d01 a7773d86  (18 B)
sha256=8a943079766d17cc0c55177a43c452328f5be8e7f19bee82fb1baacc2eefde7b
```

### 负向向量（自测中构造并断言）

- `0x1C/0x24/0x2C`，W=1,H=1，短尾 `same=0` + INDEX2：`idx=1`（非零未写槽）→ `t2[1]=0`，`bucket_b(0)=0≠1` → `ERR_GRAMMAR`；`idx=2^b-1` 同理 `ERR_GRAMMAR`。
- 同 flags，`idx=0` 且 `v=0`：`0==bucket_b(0)` 通过，解码 `[0,0,0,0]` 成功（零初始化槽 0 合法命中）。
- `0x04` 的 `0xE0/0xEF` 短尾首字节 → `ERR_GRAMMAR`（旧 profile 不解释新 INDEX2）；新 profile 的 `0xF0/0xFD` → `ERR_GRAMMAR`。

## 9. 变更/冻结记录

- v1（第十一轮，lead 确认冻结）：新增 `0x1C/0x24/0x2C`；`b=6/8/10` 固定；`t2` 零初始化、bucket 乘法取高 b 位；INDEX2 4-bit 前缀 `1110`+低 4 位索引（首 8-bit=0xE0|low4）后接 b-4 bit 高位，总 4+b；仅完整 RGBA 等值且严格更短才替代；先查后写；所有模式维护两表；显式旧码字保留“无条件写 color/prev”，t2 按 `v!=prev`；解码校验 `idx==bucket_b(v)`。
- 旧 `0x04` 保持 RGBA10 原义，旧解码器拒绝新 flags；旧 QNA9/QNC1 等不由本解码器猜解。
