# QOI Next 格式规范

## 内存描述符 `desc.format`

`format` 是独立的 8 位无符号枚举。位 0 为最低位。使用掩码和移位提取字段，不依赖编译器的位域布局。格式名按地址递增的字节顺序或平面列表顺序解释，与整数端序无关。

| 位 | 掩码 | RGB（0–127） | YUV（128–255） |
|---|---|---|---|
| 7 | `0x80` | `0` | `1` |
| 6–5 | `0x60` | `00` packed，`10` planar | `00` packed，`01` semi-planar，`10` planar |
| 4–0 | `0x1F` | 分量排列编号，含 alpha 信息 | 采样、alpha 和排列编号，见下表 |

未定义的组合均保留，接口必须在访问样本前拒绝。每个分量占 8 bit。输入和输出各自指定内存格式。码流只需标识颜色模型、采样和 alpha 等逻辑属性，不写入内存格式字节。改变布局不得改变有效样本值。

### RGB

低 5 位取下表的十进制编号。packed 按编号指定像素内的字节顺序，planar 按相同编号指定平面顺序。0 和 31 保留。

| 编号 | 按编号递增的排列 |
|---|---|
| 1–6 | BGR、BGRA、RGB、RGBA、ARGB、ABGR |
| 7–10 | RBG、GRB、GBR、BRG |
| 11–14 | ARBG、AGRB、AGBR、ABRG |
| 15–20 | RAGB、RABG、GARB、GABR、BARG、BAGR |
| 21–26 | RGAB、RBAG、GRAB、GBAR、BRAG、BGAR |
| 27–30 | RBGA、GRBA、GBRA、BRGA |

例如 RGB 为 `0x03`，RGBA 为 `0x04`，四平面 R/G/B/A 为 `0x44`。A 为有效样本，不表示填充字节。

### YUV

| 位 | 掩码 | 含义 |
|---|---|---|
| 4–3 | `0x18` | `00` 4:4:4，`01` 4:2:2，`10` 4:2:0，`11` 保留 |
| 2 | `0x04` | `0` 无 alpha，`1` 带全分辨率 alpha |
| 1–0 | `0x03` | 按下表选择排列，横线表示保留 |

| 布局 | 采样 | 编号 0 | 编号 1 | 编号 2 | 编号 3 |
|---|---|---|---|---|---|
| planar | 全部 | Y/U/V | Y/V/U | — | — |
| semi-planar | 全部 | Y/UV | Y/VU | — | — |
| packed | 4:4:4 | YUV | YVU | — | — |
| packed | 4:2:2 | YUYV | UYVY | YVYU | VYUY |
| packed | 4:2:0 | Y00 Y01 Y10 Y11 U V | Y00 Y01 Y10 Y11 V U | — | — |

斜线分隔平面。planar 和 semi-planar 的 alpha 平面追加在末尾。packed 4:4:4 带 alpha 时在每个像素前置 A，得到 AYUV 或 AYVU。packed 4:2:2 与 4:2:0 带 alpha 的组合保留。

packed 4:2:2 每组覆盖水平相邻的两个像素，要求偶数宽度。packed 4:2:0 每组覆盖 2×2 像素，要求宽高均为偶数，Y 的下标依次表示组内行、列。平面和半平面布局允许奇数尺寸，色度平面在降采样方向向上取整。

例如 YUYV 为 `0x88`，UYVY 为 `0x89`，NV12 为 `0xB0`，NV21 为 `0xB1`，I420 为 `0xD0`，YV12 为 `0xD1`。
