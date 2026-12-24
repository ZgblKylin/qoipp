# QOI Next 纯 C99 原型（实验版）

本目录是 [research/qoi-next/PLAN.md](../PLAN.md) 原型工作流的产物：一份纯 C99、只依赖标准库的单翻译单元编解码核心与自测驱动。码流按 PLAN 的暂定约定实现，用于 bench 与 arm64 的互操作实验；格式与实验开关尚未定稿。规范草案 [docs/qoi-next-spec.md](../../../docs/qoi-next-spec.md) 中的内存格式位布局在原型中全部实现。

## 文件

| 文件 | 作用 |
|---|---|
| [qoi_next_proto.h](qoi_next_proto.h) | 冻结的 C API（`QN_PROTO_API_VERSION 1`）、枚举、选项与格式常量 |
| [qoi_next_proto.c](qoi_next_proto.c) | 纯 C99 编解码实现（无堆分配、无外部依赖） |
| [test_proto.c](test_proto.c) | 独立布局读写的自测驱动（不参与编解码库构建） |
| [build.sh](build.sh) | 构建、运行与行数统计入口 |
| [count_lines.py](count_lines.py) | 非空非注释 C 行数统计 |

## 构建、测试与统计

在 WSL 的 Linux 侧进入本目录后运行；默认构建目录为 `/tmp/qoi-next-proto-build`，可用 `QN_BUILD_DIR` 覆盖。编译器可用 `CC` 覆盖。

```sh
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/prototype
./build.sh test    # -O2 -DNDEBUG，gcc -std=c99 -Wall -Wextra -Wpedantic -Werror，编译并运行 test_proto
./build.sh san     # 同一测试在 ASan+UBSan（-O1 -fno-sanitize-recover=all，检测泄漏）下运行
./build.sh lib     # 生成 qoi_next_proto.o 供 bench/arm64 链接
./build.sh all     # lib + test + san
./build.sh count   # 行数统计
```

直接调用等价于下面的命令。

```sh
gcc -std=c99 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror qoi_next_proto.c test_proto.c -o /tmp/qn_test
/tmp/qn_test
```

测试退出码为 0 表示全部断言通过；失败时向标准错误输出 `FAIL <file>:<line>: ...`，并在末尾打印 `checks, failures`。测试不依赖当前目录之外的文件。

## C API

### 数据结构

`qn_plane` 描述一个平面：`data` 指向第一个有效样本，`stride` 是相邻行（打包 4:2:0 为相邻的 2×2 组行）的字节距离，`capacity` 是从 `data` 起可访问的字节数；`capacity` 为 0 表示跳过可访问字节检查。

`qn_desc` 包含 `width`、`height`、`format`、`options` 与 `planes[5]`。编码时它描述输入；解码时它描述目标输出，`width`/`height` 为 0 时由码流头回填，否则必须与头一致。

`qn_options` 的字段都是 `uint8_t`，`reserved[7]` 必须为 0。`qn_info` 由 `qn_decode_info` 回填码流头的逻辑属性与语义选项；其中 `raw_skip` 与 `swar` 恒为 0，因为它们不进入码流。

`qn_options_default` 设置基线：`dict = QN_DICT_DIRECT`、`diff2 = 1`，其余为 0。任何会改变解码语义的字段都由编码器写入码流头，解码器不从 `dst->options` 读取它们。

### 函数

| 函数 | 契约 |
|---|---|
| `void qn_options_default(qn_options *opt)` | 填入基线选项；`opt` 为空时无操作。 |
| `int qn_format_check(uint32_t format)` | 返回 `QN_OK` 或 `QN_ERR_FORMAT`。大于 255 的值一律非法。 |
| `size_t qn_encode_bound(const qn_desc *src)` | 编码上界（含头、Slice 目录、全部标签与载荷）；描述符非法时返回 0。该上界保守，不保证紧。 |
| `int qn_encode(const qn_desc *src, uint8_t *dst, size_t dst_cap, size_t *out_size)` | 编码到调用方缓冲区。成功时写出字节数（`out_size` 可为空）；失败时 `dst` 可能已部分写入，`out_size` 不保证有意义。 |
| `int qn_decode_info(const uint8_t *src, size_t src_size, qn_info *info)` | 只解析并校验 32 字节头及由其决定的几何，不读取载荷或 Slice 目录。 |
| `int qn_decode(const uint8_t *src, size_t src_size, qn_desc *dst, size_t *consumed)` | 整图解码；成功时恰好消耗 `src_size` 字节并回填 `dst->width/height`，`consumed` 可为空。 |
| `int qn_decode_slice(const uint8_t *src, size_t src_size, uint32_t slice_index, qn_desc *dst)` | 独立解码一个 Slice。`src` 仍是完整码流，`dst` 仍描述整幅图像并写到整幅坐标；越界索引返回 `QN_ERR_ARGUMENT`。 |
| `const char *qn_error_str(int err)` | 错误码短名；未知码返回 `"unknown"`。 |

错误码：`QN_OK=0`，`QN_ERR_ARGUMENT=1`（空指针或非法调用参数），`QN_ERR_FORMAT=2`，`QN_ERR_DIMENSION=3`，`QN_ERR_STRIDE=4`，`QN_ERR_CAPACITY=5`，`QN_ERR_TRUNCATED=6`，`QN_ERR_MAGIC=7`，`QN_ERR_VERSION=8`，`QN_ERR_CORRUPT=9`，`QN_ERR_OPTION=10`，`QN_ERR_OVERFLOW=11`，`QN_ERR_INDEX=12`（INDEX 引用了未初始化的字典槽），`QN_ERR_TRAILING=13`（完整解码后仍有剩余字节）。

### 调用约束

- 编码只读取 `src->planes` 中 `format` 所需的平面；`stride` 必须不小于该平面的行字节数，`capacity != 0` 时必须不小于 `(rows - 1) * stride + rowbytes`。尺寸必须为 1..65535；打包 4:2:2 要求宽度为偶数，打包 4:2:0 要求宽度和高度均为偶数。
- 解码要求 `dst->format` 与码流头的模型、采样和 alpha 完全一致，不做任何隐式转换或重采样；`dst->planes` 与 `format` 匹配且可访问。即使调用 `qn_decode_slice`，`dst` 的容量也按整幅检查。
- 解码时 `dst->options` 只使用 `swar`；其余字段被忽略。编码时整个 `options` 都参与校验与码流生成（`swar` 除外）。
- 成功返回前，解码器要求 `tags_read == total_tags`；输入不足返回 `QN_ERR_TRUNCATED`，多余尾字节返回 `QN_ERR_TRAILING`，其余不合法字节返回 `QN_ERR_CORRUPT`。失败时输出缓冲区内容未定义。
- 核心不做堆分配。`qn_encode` 与 `qn_decode` 只使用调用方提供的缓冲区与栈上状态（栈上包含 64×16 字节字典与少量组缓冲）。
- 整数运算使用 64 位检查尺寸溢出；`qn_encode_bound`、`qn_encode` 对非法描述符、非法选项组合与溢出按上表错误码拒绝。

调用示例：

```c
qn_desc src = {0};
src.width = w; src.height = h; src.format = QN_FMT_RGB24;
src.planes[0].data = rgb;
src.planes[0].stride = (size_t)w * 3;
src.planes[0].capacity = (size_t)w * h * 3;
qn_options_default(&src.options);
size_t bound = qn_encode_bound(&src);
uint8_t *stream = (uint8_t *)malloc(bound);
size_t stream_size = 0;
int e = qn_encode(&src, stream, bound, &stream_size);

qn_info info;
qn_decode_info(stream, stream_size, &info);
qn_desc dst = {0};
dst.format = QN_FMT_RGBA32; /* width/height 为 0 时按头回填 */
for (unsigned p = 0; p < 1; ++p) {
    dst.planes[p].stride = (size_t)info.width * 4;
    dst.planes[p].capacity = (size_t)info.width * info.height * 4;
    dst.planes[p].data = (uint8_t *)malloc(dst.planes[p].capacity);
}
e = qn_decode(stream, stream_size, &dst, NULL);
```

## 内存格式与平面约定

`format` 是 [docs/qoi-next-spec.md](../../../docs/qoi-next-spec.md) 定义的 8 位枚举：bit 7 区分 RGB/YUV；RGB 的 bit 6–5 为 00 packed 或 10 planar，低 5 位是 1..30 的排列编号；YUV 的 bit 6–5 为 00 packed、01 semi-planar、10 planar，bit 4–3 为采样（0 表示 4:4:4、1 表示 4:2:2、2 表示 4:2:0），bit 2 为全分辨率 alpha，bit 1–0 为排列编号。未定义组合一律拒绝：合法值共 94 个（RGB 60 个、YUV 34 个），`0x8C`、`0x8D`、`0x94`、`0x95` 等 packed 4:2:2/4:2:0 带 alpha 的组合保持保留。

头文件列出了常用常量：`QN_FMT_RGB24`/`QN_FMT_RGB`（0x03）、`QN_FMT_RGBA32`/`QN_FMT_RGBA`（0x04）、`QN_FMT_BGRA32`（0x02）、`QN_FMT_ARGB32`（0x05）、`QN_FMT_I444`（0xC0）、`QN_FMT_I422`（0xC8）、`QN_FMT_I420`（0xD0）、`QN_FMT_YUVA420`（0xD4）、`QN_FMT_NV12`（0xB0）、`QN_FMT_NV21`（0xB1）、`QN_FMT_NV16`（0xA8）、`QN_FMT_YUYV`（0x88）、`QN_FMT_UYVY`（0x89）、`QN_FMT_YVYU`（0x8A）、`QN_FMT_VYUY`（0x8B）、`QN_FMT_YUV444`（0x80）、`QN_FMT_YVU444`（0x81）、`QN_FMT_AYUV`（0x84）、`QN_FMT_AYVU`（0x85）。planar 格式的排列编号与 packed 相同，只是把 bit 6 置 1（例如 planar RGBA 为 0x44）。

| 布局 | planes 约定 | 行数 | 行字节数 |
|---|---|---|---|
| packed RGB/RGBA 或 packed 4:4:4 | `planes[0]`：像素交错（4:4:4 带 alpha 时为 AYUV/AYVU） | `height` | `width * (3 或 4)` |
| packed 4:2:2（YUYV/UYVY/YVYU/VYUY） | `planes[0]`：每 2 个像素 4 字节；宽度必须为偶数 | `height` | `width * 2` |
| packed 4:2:0（Y00 Y01 Y10 Y11 U V 或 V U） | `planes[0]`：每 2×2 像素 6 字节，组按行优先；宽高必须为偶数；`stride` 是相邻组行的字节距离 | `height / 2` | `(width / 2) * 6` |
| planar RGB | `planes[0..2]` 或 `planes[0..3]`，顺序由 format 的排列给出 | `height` | 各 `width` |
| planar YUV | `planes[0]=Y`，`planes[1..2]` 为 U/V（顺序由 order 决定），有 alpha 时 `planes[3]=A` | Y、A 为 `height`；色度为 `ceil(height / sy)` | Y、A 为 `width`；色度为 `ceil(width / sx)` |
| semi-planar YUV | `planes[0]=Y`，`planes[1]` 为 UV 或 VU 交错（2 字节/色度样本），有 alpha 时 `planes[2]=A` | 同上 | `planes[1]` 为 `2 * ceil(width / sx)` |

其中 `sx` 在 4:4:4 为 1、在 4:2:2 和 4:2:0 为 2；`sy` 在 4:4:4 和 4:2:2 为 1、在 4:2:0 为 2。所有平面都按自己的 `stride` 寻址，行末 padding 不进入码流。`capacity` 的检查口径见“调用约束”。

## 码流

### 头（32 字节）

| 偏移 | 大小 | 内容 |
|---|---|---|
| 0 | 4 | magic：ASCII `QNXT` |
| 4 | 1 | version = 1 |
| 5 | 1 | model：0 = RGB，1 = YUV |
| 6 | 1 | sampling：0 = 4:4:4，1 = 4:2:2，2 = 4:2:0（RGB 必须为 0） |
| 7 | 1 | alpha：0 或 1 |
| 8 | 4 | width，小端 u32 |
| 12 | 4 | height，小端 u32 |
| 16 | 4 | flags，小端 u32 |
| 20 | 1 | slice_rows：0 表示单 Slice，否则为每个 Slice 的亮度行数 |
| 21 | 3 | 保留，必须为 0 |
| 24 | 4 | total_tags，小端 u32；整个码流发出的标签字节总数 |
| 28 | 4 | 保留，必须为 0 |

flags 的位分配如下；未列出的位必须为 0。

| 位 | 含义 |
|---|---|
| 0–1 | dict：0 = none，1 = direct 64，2 = FIFO 64，3 保留 |
| 2 | diff2：1 启用 DIFF2，0 仅 DIFF4 |
| 3 | rgb_transform：1 启用 G、R−G、B−G 变换 |
| 4–6 | pred420：0 LEFT、1 UP、2 UP_LEFT、3 Gradient、4 Average、5 Paeth；6–7 保留 |
| 7 | long_match |
| 8–9 | tag_group：0 关，1 = 16，2 = 32，3 保留 |
| 10–31 | 必须为 0 |

解码器拒绝错误 magic（`QN_ERR_MAGIC`）、非 1 版本（`QN_ERR_VERSION`）、保留位非 0、模型/采样/alpha 越界、选项组合不一致（`QN_ERR_CORRUPT`）以及 0 或大于 65535 的宽高（`QN_ERR_DIMENSION`）。宽高上限 65535 是原型限制；规范草案本身没有该上限。

### 标签与载荷

每个完整分量块以一个标签字节开始；需要载荷的标签后面紧跟定长载荷。

| 标签 | 载荷 | 语义 |
|---|---|---|
| `0x00` RUN | 无 | 16 个样本全等于该分量当前左值 |
| `0x01` DIFF2 | 4 字节 | 16 个 2 bit 残差；byte i 的 bits 0–1、2–3、4–5、6–7 依次为样本 4i..4i+3 的补码残差低位 |
| `0x02` DIFF4 | 8 字节 | 16 个 4 bit 残差；byte i 的低半字节是样本 2i、高半字节是样本 2i+1 的补码残差低位 |
| `0x03` RAW | 16 字节 | 原值 |
| `0x04` TAIL | 1..15 字节 | 只在 tag_group > 0 时用于短尾块，载荷为该块有效长度的原值 |
| `0x05` LM | 1 字节 count | 只在 long_match = 1 且合法的组首出现；当前及后续共 count 个组复制各自左邻组（见“组级长匹配”） |
| `0x40`–`0x7F` INDEX | 无 | 低 6 位为槽号；槽必须已写入，否则 `QN_ERR_INDEX` |
| 其他 | 无 | 非法，返回 `QN_ERR_CORRUPT` |

符号扩展后的残差取值范围是 `[-128, 127]`；DIFF2 可表示 `[-2, 1]`，DIFF4 可表示 `[-8, 7]`，超出则使用 RAW。DIFF2 在 `diff2 = 0` 的码流中非法。完整块才可能带 RUN/INDEX/DIFF/RAW 标签；短尾块在 `tag_group = 0` 时不带标签，直接写有效长度原值，在 `tag_group = 16/32` 时带 TAIL 标签。`total_tags` 统计所有实际发出的标签字节（含 TAIL 与 LM，不含短尾在 `tag_group = 0` 时的原值）。

### Slice 目录

`slice_rows = 0` 时，头后直接是单个 Slice 的载荷。`slice_rows > 0` 时，头后紧跟目录：先是一个小端 u32 `slice_count = ceil(height / slice_rows)`，随后是 `slice_count` 个 `(u32 offset, u32 length)` 项。`offset` 从码流起点 0 开始计算，第一段的 offset 等于 `32 + 4 + 8 * slice_count`；各段载荷首尾相接、按顺序覆盖到 `src_size`。`qn_decode` 与 `qn_decode_slice` 都校验目录（计数、偏移单调连续、长度不越界）。

目录的额外字节数是 `4 + 8 * slice_count`，计入 `qn_encode_bound` 与实测码率。该目录是原型为支持独立 Slice 解码而内嵌的实验性容器；编码器在载荷写完后回填目录。最终格式可以把索引留给外层容器，避免核心回填头或目录。

## 扫描组与基线语义

扫描按组从左到右、组行从上到下进行。完整组的几何与块顺序如下（有 alpha 时在组尾按亮度网格顺序追加 A 块）。

| 模型 | 组覆盖 | 块顺序 |
|---|---|---|
| RGB | 16×1 像素 | R、G、B、A |
| 4:4:4 | 16×1 像素 | Y、U、V、A |
| 4:2:2 | 32×1 像素 | Y 左、Y 右、U、V、A 左、A 右 |
| 4:2:0 | 32×2 像素 | Y 上左、Y 上右、Y 下左、Y 下右、U、V、A 上左、A 上右、A 下左、A 下右 |
| RGB（rgb_transform = 1） | 16×1 像素 | G、R−G、B−G、A |

4:2:2 的 Y 左/右块各自覆盖 16 个亮度样本，色度块覆盖 16 个色度样本；4:2:0 的上/下 Y 块与色度块各自覆盖 16 个样本，`ch = ceil(height / 2)` 行色度行。最后一个组可能只包含部分块：有效长度由几何计算（`min(16, 剩余样本数)`），长度为 0 的块直接省略，剩余长度小于 16 的块是短尾。4:2:0 的高度为奇数时最后一组行没有下行的 Y 块与 A 下行块，色度行仍然存在。

左值（预测状态）按分量、按行维护，行首为 0；一行内跨块连续，块内使用前一个还原样本。4:2:0 的上行与下行 Y 分别维护左值（A 也分别维护），色度在色度行维护；4:2:2 的 Y 在同一行连续使用同一个左值。所有模式与短尾都把左值更新为还原后的最后一个样本。字典在整帧共享，只在 Slice 起点清空；行开始只清左值。

### 编码决策与字典

完整块的判断顺序固定为 RUN → INDEX → DIFF2 → DIFF4 → RAW。RUN 的条件是 16 个样本全部等于当前左值（4:2:0 下行 Y 使用 2D 预测器时，RUN 仍比较左值 L，而不是预测序列 P）；INDEX 的条件是字典中存在内容完全相同的 16 字节块；DIFF2 在 `diff2 = 1` 且所有残差落在 `[-2, 1]` 时选用；DIFF4 在所有残差落在 `[-8, 7]` 时选用；否则 RAW。短尾始终直接写原值，不查字典、不写字典。

字典有 64 槽、每槽 16 字节，并带有效位。哈希对 `16` 字节块按字节计算：`h = 1469598103934665603`，逐字节执行 `h ^= b[i]; h *= 1099511628211`（64 位无符号回绕），最后 `h ^= h >> 32`，槽号为 `h & 63`。

- `direct`：编码器把槽号直接定为哈希值；写入时覆盖旧内容。查询只检查该槽的有效位与完整 16 字节是否相等，碰撞不会被误命中。只有完整的 DIFF 与 RAW 块写入字典，RUN、INDEX、短尾不写。
- `FIFO`：解码器按写指针顺序写槽并递增（模 64）；编码器扫描 64 槽核对完整内容后给出 INDEX 槽号，未命中时写当前写指针处。其他写入规则与 direct 相同。
- `none`：不查也不写字典；任何 INDEX 都因槽未初始化而返回 `QN_ERR_INDEX`。

解码器处理 INDEX 时只校验目标槽的有效位，不重算哈希；INDEX 还原后更新左值，但不写字典。短尾与 RUN 也不写字典。

### RGB 跨通道变换

`rgb_transform = 1` 只对 RGB 模型合法。组内块顺序变为 G、R−G、B−G，A 不变；差值与字典都在变换域维护，短尾写入的也是变换域原值。解码按 `R = G + (R−G) mod 256`、`B = G + (B−G) mod 256` 还原。对 YUV 模型设置该位时，编码返回 `QN_ERR_OPTION`，解码头被判为 `QN_ERR_CORRUPT`。

### 4:2:0 下行 Y 的固定 2D 预测器

`pred420` 只对 YUV 4:2:0 的下行 Y 完整块生效；上行 Y、色度、alpha 以及其余模型仍使用 LEFT。对当前样本 X（列 x），记 L 为左值或块内前一个还原样本，U 为同一列的上行 Y 样本，UL 为左上样本；预测值 P 按所选预测器计算：LEFT 为 L；UP 为 U；UP_LEFT 为 UL；Gradient 为 `L + U − UL`（不截断）；Average 为 `(L + U) >> 1`；Paeth 先算 `g = L + U − UL`，再在 L、U、UL 中取与 g 距离最小者，平局按 L、U、UL 优先。

U 取自当前组已解码的上行块；UL 在组内取上行前一列，在组首取上一组上行末样本（`upper_last` 跨组保留）。x = 0 时没有 UL，需要 UL 的 UP_LEFT、Gradient、Paeth 回退 LEFT（P = L = 0）；UP 在 x = 0 使用 U；Average 在 x = 0 使用 `(0 + U) >> 1`。预测中间值为有符号 32 位；残差为 `(X − P) mod 256` 后解释为 `[-128, 127]`，解码为 `(P + 残差) mod 256`。

### RAW 跳步（仅编码器）

`raw_skip = r > 0` 时，仅完整块参与。连续 r 个被探测且选为 RAW 的完整块出现后，编码器跳过接下来的 2 个完整块的分类，直接发 RAW；随后恢复一次探测，若仍是 RAW 则跳过 4 个块，再探测；之后依次为 8、8、… 个块。跳过期间块照常写字典并更新左值；`skip_left > 0` 时不做长匹配检查。一次探测得到 RUN、INDEX、DIFF2 或 DIFF4 时，`raw_run` 与窗口档位归零；发射 LM 时也归零。短尾不计入该状态。`raw_skip` 只影响编码器的模式选择，不写入码流，解码器不需要知道。

### 组级长匹配（实验）

`long_match = 1` 时，编码器可以在“完整组”的组首发一个 LM 标签。合法条件：当前组所有块的长度都是 16（4:2:0 还要求该组行含下行 Y），`gx >= 1` 且 `gx < groups_x - 1`（排除行首与每行最后一个组）；当前组与左邻组的全部块在变换域逐字节相等。LM 的 count 表示从当前组开始连续复制左邻组的组数，取值为 `1..min(255, groups_x - 1 - gx)` 中满足上述相等条件的最大连续数；被覆盖的组必须是完整组且在同一组行内。

解码 LM 时按逻辑样本从刚解码的左邻组区域复制样本（每次复制到新的列区间），不改变左值、不写字典、不改变 `upper_last`。因为被复制组的内容与左邻组相同，末样本也相同，所以左值与 `upper_last` 在复制后保持不变；后续码字的状态与逐组编码一致。行首、末组、4:2:0 的奇数末行、跨 Slice 都不能使用 LM。LM 仅在 `long_match = 1` 时合法，其标签计入 `total_tags`，载荷为 1 字节 count。该机制尚未定稿。

### 局部 Tag 分组（实验）

`tag_group = 16` 或 `32` 时，每个 Slice 内把标签按 N 个一批写出：每批先写 1 字节本批标签数 `n`（1..N），再写 n 个标签字节，然后按标签顺序写各自载荷；批不跨 Slice，末批的 n 可以小于 N。tag_group = 0 时基线是标签后紧跟载荷的顺序。

分组模式下每个块都有标签：完整的 RUN/INDEX/DIFF/RAW 照常，短尾块发 TAIL 标签（0x04）加有效长度原值；因此 `total_tags` 包含短尾标签。LM 标签算一个标签项（载荷为 count 字节），它覆盖的组不再有标签。标签组边界不重置预测或字典状态；解码器按 `n` 与 `total_tags` 校验批次。该机制尚未定稿。

### Slice（实验）

`slice_rows > 0` 时，亮度行按 `[i * slice_rows, min(height, (i+1) * slice_rows))` 切成 Slice；4:2:0 要求 `slice_rows` 为偶数，末段可以是奇数高度。每个 Slice 独立从空状态开始：左值、`upper_last`、字典有效位与 FIFO 写指针都重置，4:2:0 的组行与色度行按对齐后的段边界取整。段边界不能跨组行，因此 4:2:0 的切片按偶数行对齐。

`qn_decode` 按目录顺序解码所有 Slice；`qn_decode_slice` 只解码指定 Slice 并写入整幅目标缓冲区的对应行。并行用法是让各线程用同一个完整 `dst` 描述符（planes 指向同一整幅缓冲区）调用 `qn_decode_slice`，不同 Slice 写入互不重叠的平面行区间，调用方负责线程间同步。原型不提供并行编码入口，也不提供单独的 Slice 编码接口。Slice 的目录字节开销与内嵌方式见“Slice 目录”。

### SWAR 解码路径（实验）

`swar = 1` 时，对使用 LEFT 预测的 DIFF2 与 DIFF4 完整块，解码器用 64 位字批量展开差分并计算按字节的包含式前缀和（`qn_swar_diff2`、`qn_swar_diff4`）；4:2:0 下行 Y 且 `pred420 != LEFT` 的块需要逐样本的 U/UL，继续走标量路径。RUN、INDEX、RAW、TAIL 只做复制或填充。`swar` 只改变解码实现，码流与 `swar = 0` 相同，且两条路径必须逐字节一致。

## 覆盖与未覆盖

覆盖：规范草案列出的全部 94 个合法 `format` 值（RGB 的 30 种排列各有 packed 与 planar；YUV 的 4:4:4/4:2:2/4:2:0 的 planar、semi-planar、packed 组合，含允许的 alpha 与 ABGR/AYUV 等排列）；奇数宽高（非打包格式）、非紧排 stride、alpha、短尾、所有开关及其组合；`qn_format_check` 对 0..255 穷举。

未覆盖或有意省略：块大小固定为 16（E5 的 8/32 块大小未实现；统计工作流可给出成本模型）；没有流式/增量 API，也不支持输入输出重叠；没有逐 Slice 的压缩视图或并行编码入口；没有校验和、加密或错误隐藏；没有 10/12 bit、P010、v210、硬件分块或 GPU 路径；没有 C++ 工程实现与 ARM/x86 内联代码。原型把头中的宽高限制为 65535。`qn_decode_info` 不校验 Slice 目录与载荷；`qn_decode_slice` 需要完整码流缓冲。

## 测试结果

环境：WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86-64；`gcc (GCC) 16.2.1 20260810`。

命令与结果：

```text
$ ./build.sh test
format table: 94 valid formats
basic roundtrips: 94 formats
layout matrix: 8 groups x 2 option sets, all formats compared
variants: 3792 roundtrip cases (24 option sets)
dict: none=644 direct=324 fifo=164 bytes (96x2 periodic)
37911 checks, 0 failures

$ ./build.sh san
37911 checks, 0 failures   （ASan+UBSan+LSan 退出码 0）
```

测试驱动 [test_proto.c](test_proto.c) 自带一套独立的格式位解析与布局读写，不调用实现内部的布局代码。覆盖分组：

- `format table`：0..255 穷举 256 个值，合法 94 个；大于 255 与保留组合被拒绝。
- `basic roundtrips`：94 种格式各自构建随机逻辑图，编码后解码（标量与 SWAR 两条路径），逐样本核对。
- `layout matrix`：8 个 model×sampling×alpha 组 × 2 套选项（默认、组合变体），组内所有格式的码流逐字节相等，并互相解码核对。
- `variants`：24 组选项 × 21 种格式 × 12 种尺寸，共 3792 个往返用例；每个覆盖 scalar 与 swar 解码、padding 哨兵与逐样本核对。
- `semantics`：RUN/短尾/RUN 尺寸断言、字典命中与碰撞覆盖、FIFO 包装、长匹配触发与边界、RAW 跳步、alpha 与变换生效、6 个 2D 预测器、SWAR 等价、Slice 目录与独立写入。
- `errors`：非法选项、非法 format、尺寸与打包约束、stride/capacity、空平面、所有前缀截断、尾字节、手改头保留位与标签、未初始化 INDEX、解码目标不匹配等。
- `crafted`：手写头与载荷的 RUN、DIFF2/DIFF4 补码与进位回归（含 SWAR 路径）、LM 复制、非法 LM count、Slice 目录损坏。

测试驱动中少量断言依赖具体码流尺寸（例如短尾与字典命中用例），用于确认相关路径确实被触发；这些尺寸只对应当前暂定语义。

## 行数统计与裁剪估计

统计口径按 PLAN：正常格式化的纯 C 源码，排除空行与纯注释；宏定义、辅助函数、常量表和必要的输入校验都计入。`count_lines.py` 用状态机剔除块注释与行注释（保留字符串/字符字面量），统计剩余非空行；仅大括号的行也计入，并另列 `brace_only` 供参考。

| 文件 | 总行 | 空行 | 纯注释行 | 非空非注释代码行 | 其中仅大括号 |
|---|---:|---:|---:|---:|---:|
| `qoi_next_proto.c` | 1601 | 87 | 7 | 1507 | 253 |
| `qoi_next_proto.h` | 179 | 23 | 38 | 118 | 1 |
| `test_proto.c`（不计入预算） | 1904 | 82 | 37 | 1785 | 229 |

实现 `.c` 与头文件合计 1625 行代码；原型不是最终参考实现：它包含完整的 94 格式布局矩阵、全部实验开关（SWAR、2D 预测器、长匹配、Tag 分组、Slice 目录、RAW 跳步、RGB 变换、FIFO 字典）以及测试/bench 用的上界与独立 Slice 入口，因此超过 PLAN 的 800 行预算。

下面按函数边界与功能使用点粗估裁到最终参考实现（仅标量、只保留选定布局与基线语法）后的规模；这是估算，不是对某个已存在版本的实测。

| 裁剪项 | 约可去行数 |
|---|---:|
| SWAR 辅助与调用点 | −75 |
| 4:2:0 的 2D 预测器与 upper 状态 | −80 |
| 组级长匹配 | −107 |
| 局部 Tag 分组（读/写/校验） | −90 |
| Slice 目录、`qn_decode_slice` 与编码目录回填 | −115 |
| RAW 跳步 | −17 |
| RGB 跨通道变换 | −26 |
| 布局矩阵收窄到 RGB/RGBA 紧排与标准平面/半平面 YUV | −116 |
| FIFO 与非必须字典模式 | −22 |
| 实验选项校验/头标志映射简化 | −32 |
| `qn_encode_bound` 等外围接口 | −42 |
| 合计（以 1507 为基数） | 约 −722，余约 785 |

再合并重复的边界校验、去掉部分通用分支后，估计最终参考实现约 700–800 行；这要求定稿时只保留少数实验项（例如不保留 2D 预测器、LM、Tag 分组与 Slice 目录的完整实现）。若保留任意一项，需按其贡献递增。该估计只覆盖 `.c`；头文件、测试与 bench 驱动不计入预算。

## 对接备注

- bench 与 arm64 只需编译链接 `qoi_next_proto.c`，不要修改头文件或依赖内部符号；API 版本为 1，结构体布局自首次发布后保持不变。
- 解码目标必须按目标 `format` 填好 planes/stride/capacity；`qn_encode_bound` 的上界不是紧界，编码成功后以实际 `out_size` 计字节。码率包含 32 字节头与（若有）Slice 目录。
- 线程契约：不同线程各自持有描述符与状态调用 `qn_encode` 或 `qn_decode` 是安全的；库不做堆分配，合法路径也不使用需要同步的可变全局状态。`qn_decode_slice` 可在多线程中对同一完整输出缓冲区的不同 Slice 行区间并发调用：各线程的 planes/stride 指向同一缓冲区，并各自使用 `qn_desc` 副本（或在并发前已填好 width/height 的共享只读描述符）。调用方负责同步与最终使用；不要在同一份 width/height 为 0 的共享描述符上并发调用，因为回填会写该结构。
