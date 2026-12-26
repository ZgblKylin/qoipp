# QOI Next canonical 帧头与 flags（v1 草案）

实现头文件：[qn_canonical.hpp](qn_canonical.hpp)。本轮只定义**一套**版本化帧头；编码器、解码器与后续 alpha/字典/共享标签工作流共用本文件里的枚举、校验与 `total_tags` 公式。旧的实验 flags 一律不是 canonical flags，见 §4。

## 1. 32 字节帧头（多字节均小端）

| 偏移 | 字节 | 字段 | 取值 |
|---:|---:|---|---|
| 0 | 4 | magic | ASCII `QNXC`（`51 4E 58 43`）|
| 4 | 1 | version | `1` |
| 5 | 1 | layout | `0`=RGB 交织（RGB24），`1`=I420 平面，`2`=NV12 半平面 |
| 6 | 1 | model | layout 0 必须为 `0`；layout 1/2 必须为 `1`（与 layout 一致，不一致拒绝）|
| 7 | 1 | alpha | `0`=无 A；`1`=追加全分辨率 8 位 A 平面（RGBA32 / YUVA420P / NV12A）|
| 8 | 4 | width | u32，`1..0x7FFFFFFF` |
| 12 | 4 | height | u32，`1..0x7FFFFFFF` |
| 16 | 4 | flags | canonical flags，见 §2 |
| 20 | 4 | reserved0 | 必须为 0 |
| 24 | 4 | total_tags | 由 layout+alpha+宽高决定的完整 16 样本块（带标签块）个数 |
| 28 | 4 | reserved1 | 必须为 0 |

原实验头的 `(model, sampling, alpha)` 三元组无法区分 I420 与 NV12、YUVA420P 与 NV12A；canonical 头用显式 `layout` + `alpha` 唯一确定内存布局与块顺序，`model` 只作为一致性校验（0/1 或 0/2 可由 `layout` 推出，数值沿用旧实验语义）。

布局与旧名称的对应：

| layout | alpha | 名称 | 样本顺序 |
|---:|---:|---|---|
| 0 | 0 | RGB24 | R,G,B 交织，3 B/px |
| 0 | 1 | RGBA32 | R,G,B,A 交织，4 B/px |
| 1 | 0 | I420 | Y 全分辨率；U、V 各 ⌈W/2⌉×⌈H/2⌉ 平面，`Y \| U \| V` |
| 1 | 1 | YUVA420P | `Y \| U \| V \| A`，A 全分辨率 |
| 2 | 0 | NV12 | Y 全分辨率；UV 交织（U,V 交替），`Y \| UV` |
| 2 | 1 | NV12A | `Y \| UV \| A`，A 全分辨率 |

本轮 integrate-core 的解码器只实现 alpha=0 的 RGB24/I420/NV12。`alpha=1` 的帧头是合法的 canonical v1 头（由 integrate-alpha 工作流按其块顺序实现编解码），本轮解码器在完成头部校验后返回 `DEC_ERR_UNSUPPORTED`。

## 2. flags（u32，小端）

| 位 | 字段 | v1 规则 |
|---|---|---|
| 31 | canonical 标记 | 必须为 1（`0x80000000`）|
| 24..30 | reserved1 | 必须 0 |
| 20..23 | slice_mode | 0 = 单 Slice；其它值保留（拒绝）|
| 16..19 | shared_mode | 0 = 逐块标签；其它值预留给共享组标签语法（拒绝）|
| 12..15 | alpha_coding | 0 = 由头部 alpha 字节选择的全分辨率 8 位 A；其它值预留给 A 编码方式（拒绝）|
| 8..11 | dict_mode | 0 = 无字典；其它值预留给字典模式（拒绝）|
| 5..7 | reserved0 | 必须 0 |
| 0..4 | tier_mask | 位 0=DIFF2，位 1=DIFF3，位 2=DIFF4，位 3=DIFF5，位 4=DIFF6 |

合法档位集合（只有下面 5 个 tier_mask，编码器与解码器共用 `qncanon::policy_mask` / `tier_mask_allowed`）：

| policy 名 | tier_mask | 启用档位 | canonical flags（`0x80000000 \| tier_mask`）|
|---|---:|---|---|
| `2_4` | `0x05` | DIFF2, DIFF4 | `0x80000005` |
| `2_3_4` | `0x07` | + DIFF3 | `0x80000007` |
| `2_4_5` | `0x0D` | + DIFF5 | `0x8000000D` |
| `2_3_4_5` | `0x0F` | + DIFF3, DIFF5 | `0x8000000F` |
| `full` | `0x1F` | + DIFF3, DIFF5, DIFF6 | `0x8000001F` |

其余任何 flags 值（缺 bit31、reserved 非零、dict/alpha_coding/shared/slice 非零、tier_mask 不在上表）都是 `DEC_ERR_FORMAT`。因此 canonical v1 的 flags 正常只有上表 5 个值；**任何旧实验 flags（全部 < 0x100000，bit31=0）都不可能通过 canonical 校验**。

## 3. 标签集合由 tier_mask 唯一决定

标签字节与旧 lean/tiers 实验一致（原型兼容）：RUN `0x00`、DIFF2 `0x01`、DIFF4 `0x02`、RAW `0x03`、DIFF3 `0x06`（6 B 负载）、DIFF5 `0x07`（10 B）、DIFF6 `0x08`（12 B）。每个完整 16 样本块 = 1 标签 + 负载（DIFFb 为 2b 字节，16 个二补码残差按 LSB-first、每样本 b 位打包；RAW 为 16 B 原样本）。长度 <16 的短块（仅末条带/末行）直接写原始样本、无标签、不计入 `total_tags`，并把 left 预测值更新为该短块最后一个样本。

| tier_mask | 合法标签 | 禁用标签（出现即 `DEC_ERR_CORRUPT`）|
|---|---|---|
| `0x05` {2,4} | RUN, DIFF2, DIFF4, RAW | DIFF3, DIFF5, DIFF6, INDEX, 所有未定义值 |
| `0x07` {2,3,4} | 上 + DIFF3 | DIFF5, DIFF6, INDEX, 未定义 |
| `0x0D` {2,4,5} | 上 + DIFF5 | DIFF3, DIFF6, INDEX, 未定义 |
| `0x0F` {2,3,4,5} | 上 + DIFF3 + DIFF5 | DIFF6, INDEX, 未定义 |
| `0x1F` full | RUN, DIFF2, DIFF3, DIFF4, DIFF5, DIFF6, RAW | INDEX (`0x40..0x7F`), 其它未定义 |

canonical v1 不存在字典：`0x40..0x7F` 的 INDEX 标签永远非法；`0x04`、`0x05`、`0x09..0x3F`、`0x80..0xFF` 全部非法。`qncanon::tag_allowed(mask, tag)` 是唯一判定函数。完整档位编码出的 DIFF3/DIFF6 块被改标成 `{2,4}`/`{2,4,5}` 等精简档位时（标签未启用）必然被拒绝；仅把 flags 的 tier_mask 调大而负载里没有相应标签则仍可解，这是超集解码，不改变合法标签集合的定义。

## 4. 旧实验 flags 的处理

canonical 头使用新 magic `QNXC` + version 1。旧流（magic `QNXT`）由 `qncanon::parse_header` 直接返回 `DEC_ERR_LEGACY`；旧 flags 数值写在 `QNXC` 头里则因缺 canonical 标记 / 超过合法 bits 返回 `DEC_ERR_FORMAT`。**不做猜测试解，也不做映射**：旧实验流如需进入 canonical，必须由对应编码器重新生成（payload 编码不变，仅重写 32 B 头；本轮测试验证 payload 与旧编码器逐字节一致）。

| 旧 flags | 来源 |
|---:|---|
| `0x0004` / `0x0005` / `0x0006` | prototype / dict-opt / dict-tiers `{2,4}` 的 none / direct-FNV / FIFO |
| `0x0404` / `0x0405` / `0x0406` | tiers-fast、dict-tiers `{2,4,5}` none / direct-FNV / FIFO |
| `0x0805` | dict-opt / dict-tiers `{2,4}` direct-fast |
| `0x0C05` | dict-tiers `{2,4,5}` direct-fast |
| `0x5C04` / `0x7C04` / `0xDC04` / `0xFC04` / `0x1FC04` | lean-tiers / lean-hot / geometry / isa-opt / alpha：`4 \| 0x400 \| 0x800 \| (mask<<12)`，mask=0x05/0x07/0x0D/0x0F/0x1F |

`qncanon::legacy_flags_origin(flags)` 给出上表的机器可读副本（测试逐值验证拒绝）。

## 5. total_tags 与边界

`total_tags = expected_full_tags(layout, alpha, W, H)`（`uint32`，写入偏移 24），编码器在写第一个 payload 字节前一次写入，绝不回填。定义：

- RGB（layout 0）：`H × (W/16) × (alpha ? 4 : 3)`。RGBA32 每组 4 块 R,G,B,A；短尾列（`W%16`）无标签。
- 420（layout 1/2）：逐 32×2 组计数：组内 `l0=min(16,W-x0)`、`l1=min(16,W-(x0+16))`（x1<W 时）、`lc=min(16,cw-cx)`（cx<cw 时）。上排 Y 中 `l0==16`/`l1==16` 各计 1 标签；下排存在（`y0+1<H`）再计一次；U、V 各一块，`lc==16` 时计 2 标签；`alpha=1` 时 A 平面按与 Y 完全相同的上/下排条件再计一遍。
- 短尾块（长度 <16）与奇数末行缺失的下排都不计标签。

解码器在消费完 payload 后先判 `p != end -> DEC_ERR_TRAILING`，再判 `tags != total_tags -> DEC_ERR_CORRUPT`（与旧实验解码器错误优先级一致）；因此 `parse_header` 不提前比较 `total_tags`，截断仍返回 `DEC_ERR_TRUNCATED`。

## 6. 头部校验顺序与错误码

`qncanon::Status`：`0 ok`、`1 argument`、`2 truncated`、`3 magic`、`4 version`、`5 format`、`6 dimension`、`7 corrupt`、`8 index`、`9 trailing`、`10 capacity`、`11 unsupported`、**`12 legacy`**。

`parse_header(src, n, &h)` 顺序：`src/out 为空 -> ARGUMENT`；`n<32 -> TRUNCATED`；magic==`QNXT` -> **LEGACY**；magic!=`QNXC` -> MAGIC；version!=1 -> VERSION；flags 任何非法位/非法 tier_mask -> FORMAT；layout>=3 -> FORMAT；model 与 layout 不符 -> FORMAT；alpha>1 -> FORMAT；宽高为 0 或 >0x7FFFFFFF -> DIMENSION；reserved0/reserved1 非零 -> CORRUPT。

解码器在头部校验之后：`alpha==1 -> UNSUPPORTED`（integrate-core；integrate-alpha 实现后不再返回）；`dst==nullptr -> ARGUMENT`；`dst_size < raw_bytes_for(layout,alpha,W,H) -> CAPACITY`。

## 7. 给 integrate-alpha（task-28）的接口

- 直接 `#include "../integrate-core/qn_canonical.hpp"` 或整份复制到自己的目录（保持文件名/命名空间 `qncanon` 不变，别改本目录文件）。
- 头文件已包含 alpha=1 的全部定义：`alpha` 字节、`layout_name_ex(layout,alpha)`、`expected_full_tags(layout,alpha,W,H)`、`raw_bytes_for(layout,alpha,W,H)`、`encode_bound(layout,alpha,W,H)`、`build_header(dst,layout,alpha,W,H,tier_mask)`、`parse_header`（返回完整 `Header`，含 `alpha`）。
- 编码 alpha=1 时：`build_header(dst, layout, 1, W, H, mask)`（`total_tags` 自动按 A 块计入），随后按 alpha 块顺序（RGB 组 R,G,B,A；420 组 Y 上左/上右/下左/下右、U、V、A 上左/上右/下左/下右；短尾无标签）写 payload；只有 `alpha` 字节与 `total_tags` 与 alpha=0 不同。`qn_canonical.hpp` 不包含解码器，alpha 解码逻辑仍在你的目录。
- 解码时用 `qncanon::parse_header` 取 `Header`：`layout` 0/1/2 + `alpha`=1 即 RGBA32/YUVA420P/NV12A；`tier_mask` 是唯一档位来源，不再有 `policy` 参数/旧 flags。禁用标签集见 §3。旧实验（magic `QNXT`、flags 4/5/6/0x404..、0x5C04/0xDC04 等）一律 `DEC_ERR_LEGACY` 或 `DEC_ERR_FORMAT`，不要在你的解码器里放行旧头。
- 本目录的 `qn_core_decode.hpp` 是 alpha=0 参考实现（`qncore` 命名空间）；你的解码器可以只借用 `qn_canonical.hpp`，与本文件对拍时用相同的 32 B 头与 `total_tags` 规则即可双向互解。

## 8. 已知限制（本轮）

- 仅单 Slice、逐块标签、无字典、无共享组语法：对应 flags 位保留且必须为 0；多 Slice、字典、共享组标签在未来版本定义。
- alpha=0 的 RGB24/I420/NV12 在本轮 `qn_core_decode.hpp` 有 SIMD 与标量实现；alpha=1 仅提供帧头/公式，由 integrate-alpha 实现编解码。
- 行无 padding（紧排）：解码 API 不接收 stride；非紧排（带行填充）输入不受支持，需要调用方先拷贝/裁剪或留待后续版本。
