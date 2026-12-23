# QOY 4:2:0 纯 YUV 格式规范

## 1. 范围

本规范定义 qoypp 当前实现的 QOY 4:2:0 纯 YUV 码流，包括 14 字节 header、2×2 块编码、chunk 语法、alpha 与 run 规则、8 字节结束标记，以及解码器必须执行的校验。码流与上游 `qoy.h` 的 `QOY_FORMAT_YCBCR420A` 纯 YUV 编解码路径兼容；不包含 RGBA 与 YCbCr 之间的颜色转换。

qoypp 对外支持三种内存布局：`yuv420p`、`yuva420p` 与 `nv12`。布局只决定调用方平面数据的排列方式，不写入码流；header 的 `channels` 字段只区分是否携带 alpha。

`yuv422p`、`yuva422p` 与 `yuyv` 在 qoypp 的 `format` 枚举中占位，不属于本规范；当前解码器将 header `channels` 不等于 3 或 4 的输入判为非法。

## 2. 数值约定

- 多字节 header 字段使用大端序。
- 像素、色度与 alpha 样本均为 8 位无符号整数。
- chunk 的 tag 与字段按 MSB-first 打包，字段宽度以 bit 计，每个 chunk 的总 bit 数为 8 的整数倍。
- 差分是两个无符号字节的 8 位补码回绕差：先计算 `(a - b) & 0xFF`，再把结果解释为 `[-128, 127]` 的有符号数。例如 `255 - 0` 的差分为 `-1`。解码时把差分加到前值并按 256 取模；实现不得依赖实现定义的有符号窄化转换。
- 偏置 `bias` 表示字段存储值为差分加 `bias`；解码时差分为字段值减 `bias`。

## 3. Header

码流以 14 字节 header 开始：

| 偏移 | 长度 | 字段 | 含义 |
| --- | --- | --- | --- |
| 0 | 4 | magic | 固定 ASCII `qoyf`。 |
| 4 | 4 | width | 图像真实宽度，大端 `uint32_t`，必须非零。 |
| 8 | 4 | height | 图像真实高度，大端 `uint32_t`，必须非零。 |
| 12 | 1 | channels | `3` 表示无 alpha，`4` 表示带 alpha；其它值非法。 |
| 13 | 1 | colorspace | `0` 表示 sRGB 与线性 alpha，`1` 表示全线性；仅作信息提示，不影响编解码。其它值非法。 |

编码使用的块网格宽度为 `bw = (width + 1) / 2`，块网格高度为 `bh = (height + 1) / 2`，总块数为 `bw * bh`。header 保存真实宽高，不保存补齐后的偶数宽高。

## 4. 内存布局与边界样本

记 `cw = (width + 1) / 2`，`ch = (height + 1) / 2`。

| 布局 | 平面 | 尺寸（字节） | 排列 |
| --- | --- | --- | --- |
| `yuv420p` | Y、U、V | `width*height`、`cw*ch`、`cw*ch` | 三个平面分别按行优先排列。 |
| `yuva420p` | Y、U、V、A | 在 `yuv420p` 基础上增加 `width*height` 的 A 平面 | A 与 Y 同尺寸、同位置。 |
| `nv12` | Y、UV | `width*height`、`2*cw*ch` | 先 Y 平面；UV 平面对每个色度样本依次存放 U、V，按色度行优先排列。 |

块 `(bx, by)` 对应色度样本 `(bx, by)`。四个 Y 样本按上游的列优先顺序排列：`y0` 在 `(2*bx, 2*by)`（左上），`y1` 在 `(2*bx, 2*by+1)`（左下），`y2` 在 `(2*bx+1, 2*by)`（右上），`y3` 在 `(2*bx+1, 2*by+1)`（右下）；alpha 的 `a0`、`a1`、`a2`、`a3` 使用相同的列优先顺序。

当 `width` 或 `height` 为奇数时，编码器对块网格中落在真实图像外的 Y 与 A 样本按最近边缘复制：坐标 `(x, y)` 的样本取 `(min(x, width-1), min(y, height-1))`。色度平面本身按 `cw × ch` 定义，每个块都有对应的真实色度样本。解码器始终按完整块状态 `{y0, y1, y2, y3, cb, cr, a0, a1, a2, a3}` 更新，越界位置的样本也参与后续块预测；仅在写出输出平面时跳过真实宽高之外的像素，这些越界像素不计入输出字节数。

## 5. 块状态与预测

编解码双方维护同一个当前块状态：

```text
y0 y1 y2 y3 cb cr a0 a1 a2 a3
```

初始状态为 `y0 = y1 = y2 = y3 = 0`、`cb = cr = 0`、`a0 = a1 = a2 = a3 = 255`。每解码或编码一个完整块后，当前状态成为下一个块的前一状态。块按 `by` 从上到下、每个块行内按 `bx` 从左到右处理，行末接下一块行首，不重置状态。

当前块相对于前一状态计算差分：

```text
dy0 = y0 - prev.y2    dy1 = y1 - prev.y3    dy2 = y2 - y0    dy3 = y3 - y1
dcb = cb - prev.cb    dcr = cr - prev.cr
da0 = a0 - prev.a2    da1 = a1 - prev.a3    da2 = a2 - a0    da3 = a3 - a1
```

YCbCr 与 alpha 分开编码。带 alpha 的码流（`channels = 4`）在每个块的块数据 chunk 之前可以出现一个 alpha chunk；没有 alpha chunk 表示按 6.3 节重复 alpha。无 alpha 的码流（`channels = 3`）不出现 alpha chunk，解码器保持 alpha 状态为 255。

## 6. Chunk 语法

chunk 由 tag 前缀与紧随其后的字段组成。tag 按字节高位在前解析。0x00–0xFE 均对应某种 chunk 起始字节；其中 0xF8–0xFB 只在 `channels = 4` 的 alpha 位置出现，0xFF 是结束标记字节，不能作为块数据区的 chunk 起始字节。

### 6.1 YCbCr chunk

下表中的差分字段按 `dy0`、`dy1`、`dy2`、`dy3` 顺序排列；未特别说明的差分字段均有偏置。

字节内位分布按每字节从 bit7 到 bit0 列出，括号内为位宽；字段跨字节时按 MSB-first 连续拼接，不插入填充：

| 名称 | byte0 | byte1 | 其余字节 |
| --- | --- | --- | --- |
| `321` | `tag(1) dy0(3) dy1(3) dy2高1(1)` | `dy2低2(2) dy3(3) dcb(2) dcr(1)` | — |
| `433` | `tag(2) dy0(4) dy1高2(2)` | `dy1低2(2) dy2(4) dy3高2(2)` | byte2: `dy3低2(2) dcb(3) dcr(3)` |
| `554` | `tag(3) dy0(5)` | `dy1(5) dy2高3(3)` | byte2: `dy2低2(2) dy3(5) dcb高1(1)`；byte3: `dcb低4(4) dcr(4)` |
| `666` | `tag(4) dy0高4(4)` | `dy0低2(2) dy1(6)` | byte2: `dy2(6) dy3高2(2)`；byte3: `dy3低4(4) dcb高4(4)`；byte4: `dcb低2(2) dcr(6)` |
| `865` | `tag(5) dy0高3(3)` | `dy0低5(5) dy1高3(3)` | byte2: `dy1低5(5) dy2高3(3)`；byte3: `dy2低5(5) dy3高3(3)`；byte4: `dy3低5(5) dcb高3(3)`；byte5: `dcb低3(3) dcr(5)` |
| `888` | `tag(8)` | `y0(8)` | byte2–6: `y1 y2 y3 cb cr` 各 8 bit |

| 名称 | tag 位模式 | 总字节数 | 字段与偏置 |
| --- | --- | --- | --- |
| `321` | `0` | 2 | `dy0..dy3` 各 3 bit，bias 4；`dcb` 2 bit，bias 2；`dcr` 1 bit，bias 1。 |
| `433` | `10` | 3 | `dy0..dy3` 各 4 bit，bias 8；`dcb` 3 bit，bias 4；`dcr` 3 bit，bias 4。 |
| `554` | `110` | 4 | `dy0..dy3` 各 5 bit，bias 16；`dcb` 5 bit，bias 16；`dcr` 4 bit，bias 8。 |
| `666` | `1110` | 5 | `dy0..dy3` 各 6 bit，bias 32；`dcb` 6 bit，bias 32；`dcr` 6 bit，bias 32。 |
| `865` | `11110` | 6 | `dy0..dy3` 各 8 bit，bias 128；`dcb` 6 bit，bias 32；`dcr` 5 bit，bias 16。 |
| `888` | `11111110` | 7 | 6 个字面字节，依次为绝对 `y0`、`y1`、`y2`、`y3`、`cb`、`cr`。 |

对差分型 chunk，解码顺序为：先用旧状态更新 `y0 = old.y2 + dy0`、`y1 = old.y3 + dy1`；再用新 `y0`、`y1` 更新 `y2 = y0 + dy2`、`y3 = y1 + dy3`；最后更新 `cb = old.cb + dcb`、`cr = old.cr + dcr`。

### 6.2 Alpha chunk（仅 `channels = 4`）

| 名称 | tag 位模式 | 总字节数 | 字段与偏置 |
| --- | --- | --- | --- |
| `A18` | `11111000` | 2 | 1 个字面字节，同时赋给 `a0..a3`。 |
| `A42` | `11111001` | 2 | `da0..da3` 各 2 bit，bias 2；byte1 从 bit7 到 bit0 依次为 `da0(2) da1(2) da2(2) da3(2)`。 |
| `A44` | `11111010` | 3 | `da0..da3` 各 4 bit，bias 8；byte1 为 `da0(4) da1(4)`，byte2 为 `da2(4) da3(4)`。 |
| `A48` | `11111011` | 5 | 4 个字面字节，依次为绝对 `a0`、`a1`、`a2`、`a3`。 |

差分型 alpha chunk 的解码顺序为 `a0 = old.a2 + da0`、`a1 = old.a3 + da1`、`a2 = new.a0 + da2`、`a3 = new.a1 + da3`。

### 6.3 Alpha 重复规则

在 `channels = 4` 且当前块没有 alpha chunk 时，解码器把 `a0`、`a1`、`a3` 更新为前一状态的 `a2`，`a2` 保持不变；即 `a0 = old.a2`、`a1 = old.a2`、`a3 = old.a2`、`a2 = old.a2`。

每个带 alpha 的块最多出现一个 alpha chunk，且必须位于该块的块数据 chunk 之前。alpha chunk 之后必须紧跟一个非 alpha、非 `0xFF` 的块数据 chunk 起始字节（YCbCr 差分/字面 chunk 或 run chunk），否则码流非法。

### 6.4 Run chunk

| 名称 | tag | 总字节数 | 含义 |
| --- | --- | --- | --- |
| `RUN_1` | `b0 = 0xFC` | 1 | 1 个重复块。 |
| `RUN_X` 短形式 | `b0 = 0xFD`，`b1` 最高位为 0 | 2 | `count = b1 & 0x7F`（7 bit）；连续块数为 `count + 2`，范围 2–129。 |
| `RUN_X` 长形式 | `b0 = 0xFD`，`b1` 最高位为 1 | 3 | `count = ((b1 & 0x7F) << 8) \| b2`（15 bit）；连续块数为 `count + 130`，范围 130–32897。 |

Run chunk 的首块以及后续重复块都执行 YCbCr 平铺更新：`y0 = old.y2`、`y1 = old.y3`，`y2`、`y3` 保持原值。`cb`、`cr` 保持不变。`RUN_1` 等价于连续块数为 1 的 run。

run chunk 的首块若前面带 alpha chunk，则该 alpha chunk 作用于首块；后续重复块按 6.3 节规则重复 alpha（`a0 = a1 = a3 = old.a2`，`a2` 不变）。无 alpha chunk 时，run 中每个块都按该规则更新 alpha。

一个 run chunk 声明的连续块数不得超过剩余块数；超出时整个 chunk 非法，解码器不得写出该 chunk 的任何块。

### 6.5 结束标记

最后一个块之后紧跟 8 个 `0xFF` 字节。块数据区中的 0xFF 只能作为某一 chunk 的载荷字节出现，不能作为 chunk 起始字节；在块尚未解完时应读取 chunk 起始字节的位置遇到 0xFF 判为非法数据。

## 7. 编码规则

对单个块，alpha chunk（仅 `channels = 4`）位于该块块数据 chunk 之前；前一块尚未写完的 run chunk 必须先于当前块的 alpha chunk 写出（见 7.3 节）。

### 7.1 Alpha 编码

- 若 `a0 == a1 == a2 == a3`：当该值不等于 `prev.a2` 时写 `A18`；等于时省略 alpha chunk。
- 否则计算 `da0..da3`：若四者都落在 `[-2, 1]` 写 `A42`；否则若都落在 `[-8, 7]` 写 `A44`；否则写 `A48` 字面值。

### 7.2 YCbCr 编码

计算 `dy0..dy3`、`dcb`、`dcr`。若六者全为零，进入 7.3 节的 run 处理；否则结束当前 run，并按下列位宽选择第一个满足条件的 chunk：

```text
y_bits  = 3  当 dy0..dy3 都落在 [-4, 3]
        = 4  当都落在 [-8, 7]
        = 5  当都落在 [-16, 15]
        = 6  当都落在 [-32, 31]
        = 8  其它
cb_bits = 2  当 dcb 落在 [-2, 1]
        = 3  当落在 [-4, 3]
        = 5  当落在 [-16, 15]
        = 6  当落在 [-32, 31]
        = 8  其它
cr_bits = 1  当 dcr 落在 [-1, 0]
        = 3  当落在 [-4, 3]
        = 4  当落在 [-8, 7]
        = 5  当落在 [-16, 15]
        = 6  当落在 [-32, 31]
        = 8  其它

按顺序选择：
321   若 y_bits <= 3 且 cb_bits <= 2 且 cr_bits <= 1
433   若 y_bits <= 4 且 cb_bits <= 3 且 cr_bits <= 3
554   若 y_bits <= 5 且 cb_bits <= 5 且 cr_bits <= 4
666   若 y_bits <= 6 且 cb_bits <= 6 且 cr_bits <= 6
865   若 y_bits <= 8 且 cb_bits <= 6 且 cr_bits <= 5
888   其它情况，写绝对 y0..y3、cb、cr
```

`y_bits`、`cb_bits`、`cr_bits` 分别对四个 Y 差分整体取范围；单个差分的符号与偏置按 6.1 节写入。

### 7.3 Run 编码

当前块需要写 alpha chunk 时，先结束并写出前一块尚未写出的 run chunk（若有），再写当前块的 alpha chunk；随后按当前块 YCbCr 差分处理：六个差分全为零时从当前块开始新的 run（当前块为新的 run 首块），否则写出当前块的 YCbCr chunk。六个 YCbCr 差分全为零且没有 alpha chunk 时递增当前连续 run 块数。

编码器写出的 run chunk 形式如下：

- 连续块数为 1：写 `RUN_1`。
- 连续块数为 2–129：写 `RUN_X` 短形式，`count = 连续块数 - 2`。
- 连续块数为 130–32769：写 `RUN_X` 长形式，`count = 连续块数 - 130`。

长形式 15 bit `count` 字段可表示连续块数到 32897；上游编码器在 32770 块处重新计数，因此为与上游编码器逐字节一致，qoypp 编码器写出的单个连续 run chunk 最多表示 32769 块，达到 32769 后下一个零差分块开启新的 run chunk。解码器按 6.4 节接受所有合法 `RUN_X` 计数（2–32897）。

### 7.4 结束

全部 `bw * bh` 个块处理完后，写出当前尚未结束的 run chunk（若有）和 8 个 `0xFF` 字节。

## 8. 解码校验规则

解码器按下列顺序处理输入：

1. 输入不足 14 字节为截断；header 的 magic、宽高非零、`channels` 为 3 或 4、`colorspace` 为 0 或 1 任一不满足为非法 header。
2. 解析 chunk 时按下列优先级处理：
   - 在应读取 chunk 起始字节的位置读到非法起始字节时立即判为非法数据，不等待后续载荷：`channels = 3` 时出现 alpha tag（`0xF8`–`0xFB`）、`channels = 4` 时 alpha chunk 之后仍出现 alpha tag、以及块数据区任意 chunk 起始位置出现 `0xFF`。
   - 合法 chunk 的载荷不足时判为截断；块总数尚未完成而输入结束（没有下一个 chunk 起始字节；整图与 range 在输入结束时、流式在 `end` 时），以及 alpha chunk 完整但后继块数据 chunk 的起始字节或载荷尚未到达且输入结束，同样为截断。
   - `RUN_X` 必须先收齐 2 字节短形式或 3 字节长形式；仅读到 `0xFD`、或长形式只读到 `0xFD` 与最高位为 1 的 `b1` 时为截断。收齐后若连续块数超过剩余块数，立即判为非法数据，且不写出该 chunk 的任何块。
   - chunk 载荷解析完整并通过上述检查后才应用状态更新与输出；`channels = 3` 码流中的 alpha chunk、非法 alpha 位置、RUN 超界均不产生部分输出。
3. 已解码全部块后，按顺序校验 8 个结束标记字节：前缀正确但不足 8 字节为截断；遇到首个不匹配字节立即为非法数据；8 字节全部匹配后若还有输入字节为非法数据。

解码器不要求输入使用编码器的最短 chunk 形式；所有符合本节语法和校验规则的 chunk 序列都合法。解码输出只包含真实宽高范围内的样本。

## 9. 与上游 qoy.h 的兼容边界

- 对 `channels = 3` 或 4、宽高为偶数且块样本相同的纯 YCbCr420A 输入，qoypp 编码输出与 `qoy_encode(..., QOY_FORMAT_YCBCR420A)` 逐字节一致；奇数宽高时，上游从调用方提供的补齐块样本读取，若补齐样本符合第 4 节的最近边缘规则，编码输出仍一致。
- qoypp 解码器接受上游 `qoy_encode` 生成的合法纯 YUV 420 码流，真实宽高范围内的解码像素与上游 `qoy_decode(..., QOY_FORMAT_YCBCR420A)` 一致。
- 上游 `qoy_decode` 不严格校验 alpha 位置、RUN 越界与结束标记，对畸形或截断输入可能返回成功或忽略多余块；qoypp 按第 8 节返回 `truncated` 或 `invalid_data`。兼容性比较针对合法流，这类差异只影响畸形或截断输入。
- 上游使用约 6 亿像素的实现上限；qoypp 使用固定宽度逻辑尺寸与溢出检查，不沿用该实现上限。
- 上游 `qoy.h` 的差分写入依赖赋给 `signed char` 窄化类型的实现定义回绕；qoypp 显式实现第 2 节定义的 8 位补码回绕差，不依赖实现定义行为。
