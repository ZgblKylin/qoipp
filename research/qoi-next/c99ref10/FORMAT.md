# QOI Next 第十轮正式 C99 参考核格式与接口说明（c99ref10）

本文定义 `research/qoi-next/c99ref10/qoi_next.h` 的正式参考核：单一外层容器 **QNC2**，四种逻辑布局（RGB24、RGBA32、I420、YUVA420P），以及 YUVA420P 的可选 ROWRUN 行段 profile。它由 `research/qoi-next/c99ref/` 的第九轮实验参考派生，但**不**保留旧实验容器、历史 flags 组合或旧 Rice k=6 / 原始字节短尾双态。外层 QNC2 包络以 `research/qoi-next/container10/FORMAT.md` §1–§5 为准，YUVA ROWRUN 以同文件 §6 为准；载荷逐位语义的只读上游是 `rgb8/FORMAT.md`、`rgba10/FORMAT.md`、`yuv9/FORMAT.md`、`yuva10/FORMAT.md`。实现以本仓库源代码为最终依据，三者不一致时以实际流对拍暴露的问题为准并同步文档。

## 1. 文件、接口与范围

| 文件 | 作用 | 是否计入核心 |
|---|---|---:|
| `qoi_next.h` | 单头 C99 正式参考（`#define QOI_NEXT_IMPLEMENTATION` 后包含） | **是** |
| `qnref.c` | 可选整图 CLI（encode/decode/roundtrip/header） | 否 |
| `count_lines.py` | 非空非纯注释计行、模块/函数分解 | 否 |
| `tests/run_tests.py` | 合成、真实流对拍、负向与构造语义验证 | 否 |
| `run_all.sh` | 构建只读 C++ 参考工具、C99 严格编译、计行、全量验证 | 否 |

```c
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"

enum { QOI_NEXT_RGB=0, QOI_NEXT_RGBA=1, QOI_NEXT_I420=2, QOI_NEXT_YUVA420P=3 };
enum { /* 见 §4 状态码 */ };
#define QOI_NEXT_KEEP    0xFFFFFFFFu
#define QOI_NEXT_ROW_RUN 1u

typedef struct qoi_next_desc { uint32_t width, height, format, colorspace, flags; } qoi_next_desc;
typedef struct qoi_next_header { uint32_t width, height, format, flags; size_t header_size; } qoi_next_header;

int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h);
int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size);
int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);
```

- 三者均返回状态码（`QOI_NEXT_OK=0`）。`encode` 成功时返回 malloc 的 QNC2 流，`decode` 成功时返回 malloc 的原始字节；调用方 `free`。失败时输出指针为 NULL/未设置、`decode` 的 `*d` 清零；**输出只在载荷语法、长度、补零、CRC 全部通过后交付**。
- `encode` 的 `format` 取上表四值；`flags=0` 为基线，`format=QOI_NEXT_YUVA420P` 时 `flags=QOI_NEXT_ROW_RUN(1)` 选择 layoutflags `0x0D` ROWRUN。其他格式的非零 flags 或 flags>1 返回 `ERR_FLAGS`。`colorspace` 未使用；`d->flags` 是唯一 profile 选择入口。
- `decode` 的 `out_format` 为 `QOI_NEXT_KEEP` 或流原生格式（`0x0D` 的原生格式仍是 `QOI_NEXT_YUVA420P`）；不匹配返回 `ERR_ARG`，不做跨布局转换。`*d` 返回 width/height/format，`d->flags` 对 `0x0D` 为 1，其余为 0。
- **只提供整图内存接口**：输入/输出均为紧排原始字节；`encode` 一次可读整幅输入（含上一行），`decode` 先分配整幅输出并写入 tentative 字节，校验通过才返回。没有流式 `feed/finish`、没有显式零堆/固定工作区入口、没有增量提交回调、没有文件封装（CLI 仅便利工具）。位写缓冲使用 `realloc` 增长，解码先前置校验后才分配 raw 缓冲。该限制不影响 §2–§7 的位级格式。

## 2. QNC2 外层容器

```
字节 0..3   magic = "QNC2" = 51 4E 43 32
字节 4      layoutflags
字节 5..    width  ULEB128（最短，1..3 B）
            height ULEB128（最短，1..3 B）
            载荷（LSB-first 位流，语法自定界）
末 4 字节   CRC32 u32 LE = CRC-32/ISO-HDLC(字节 0 .. total-5)
```

- 头长 `H = 4 + 1 + len(width) + len(height)`，范围 7..11 B。无 version、无 header_bytes、无 raw_size、无 header CRC、无 payload_bits、无显式 total_length；版本由 magic 末字节 2 固定表达，换不兼容格式必须换 magic。
- **layoutflags**（bit0..1 LAYOUT，bit2 ALPHA，bits3..5 SYNTAX，bits6..7 保留必须 0）：

| layoutflags | LAYOUT / ALPHA / SYNTAX | 逻辑布局 | 载荷 |
|---:|---|---|---|
| `0x00` | 0 / 0 / 0 | RGB24 | RGB8（四模式 8 像素组） |
| `0x04` | 0 / 1 / 0 | RGBA32 | RGBA10（含 17-bit 颜色引用与 hint） |
| `0x01` | 1 / 0 / 0 | I420 | YUV9 flags7 三平面 |
| `0x05` | 1 / 1 / 0 | YUVA420P | YUVA10 flags7 四平面 |
| `0x0D` | 1 / 1 / 1 | YUVA420P | ROWRUN 四平面（§7） |

其它值或布局/SYNTAX 不匹配组合一律 `ERR_FLAGS`；QNC2 不携带旧 flags 的独立短尾/标签14/行 COPY 开关，基线 profile 固定为各自 flags7 语义。旧 magic（`QNC1,QNRG,QNRY,QNY8,QNY9,QNA9,QNXT`）返回 `ERR_LEGACY`，其它 → `ERR_MAGIC`。

- **ULEB128**：低 7 bit 为数据（小端组），最高位=1 表示续字节；只允许 1..3 字节，多字节最后字节不得为 `0x00`。`width/height == 0` → `ERR_DIMENSIONS`；>65536 或需要第 4 字节/3 字节后仍续 → `ERR_LIMIT`；非最短 → `ERR_GRAMMAR`；字节不足 → `ERR_TRUNCATED`。`width,height ∈ [1,65536]`。
- **原始字节数与上限**：RGB24=`3wh`，RGBA32=`4wh`，I420=`wh+2cwch`，YUVA420P=`2wh+2cwch`，`cw=ceil(w/2)`，`ch=ceil(h/2)`。`raw>0xFFFFFFFF` → `ERR_LIMIT`。
- **载荷位流**：字段值 bit0 先写，字节内低位先填，写满 8 bit 输出一字节；所有平面/行连续拼接，**只在整帧末尾补零一次**。解析完几何后消耗位数 p，则 `payload_bytes=ceil(p/8)`；总长必须恰为 `H+payload_bytes+4`，多 → `ERR_TRAILING`，少 → `ERR_TRUNCATED`；最后载荷字节未用高位必须为 0，否则 `ERR_PADDING`。
- **CRC**：CRC-32/ISO-HDLC（反射多项式 `0xEDB88320`，初值全 1，结果异或全 1，等价 `zlib.crc32`），覆盖 `[0,total-4)`（全部头字节 + 全部载荷整字节，含补零位）；尾 4 B 按小端存储且不参与自身校验。实现使用逐位算法（不建表），结果相同。
- **校验顺序（全量一次性解码）**：magic → layoutflags → ULEB128/宽高 → raw 上限 → 载荷语法（位不足 → `ERR_TRUNCATED`，语义错误按 §5–§7）→ 长度（先 `TRAILING`/`TRUNCATED`）→ 补零 → CRC → 返回成功。失败释放缓冲，不交付部分结果。

## 3. RGB24 / RGBA32 共享颜色状态

RGB24 与 RGBA32 共用 64 槽颜色表、`prev`、打包/哈希、QOI 像素码字编解码与 GW8/RUN/MASK/COPY_UP 八像素组骨架（`QnState`、`qn_code`、`qn_gpix`、`qn_rgb_put/get`）。`prev` 初值：RGB24 为 0（黑），RGBA32 为 `0x000000FF`（R=G=B=0,A=255）。RGB24 颜色槽初值 `0xFFFFFFFF`（未初始化槽不可被 INDEX 引用）；RGBA32 槽初值全 0（透明黑为合法初值）。

每行按 8 像素完整组 + 行末 0..7 短尾扫描：
- 组前缀 `0`=GW8，`10`=RUN，`110`=MASK+QOI，`111`=COPY_UP（LSB-first 逐位读取）。GW8：宽度码 3 bit/通道，0=0 bit，1..7=2..8 bit；域值 `(R-G,G,B-G[,A])`，ZigZag 残差；**每像素内按 R-G,G,B-G[,A] 顺序写该像素各通道值（像素交错，不是通道优先）**。RUN：8-bit `count-1`，仅整组等于当前 `prev`，不得跨行。MASK：8-bit mask + 逐变化像素的 QOI 码字。COPY_UP：仅 y>0 且行字节数（RGB 3W / RGBA 4W）≤49152；解码按普通像素更新状态。
- 模式选择：全等于 prev → RUN；否则若可 COPY_UP 且与上一行同组 → COPY_UP；否则比较 `cost_gw = 组头(10/13) + 8*Σ宽度` 与 `cost_mask = 组头(11) + 码字位数和`，`cost_gw ≤ cost_mask` 取 GW8。RGB24 短尾写 3 个原始字节/像素；RGBA32 短尾每像素 1 bit `same`（1=prev），0 后接一个 QOI RGBA 码字。
- QOI 码字首字节：`0x00..0x3F` INDEX；`0x40..0x7F` DIFF；`0x80..0xBF` LUMA(+1B)；`0xFE` RGB(+3B，保留 A)；`0xFF` RGBA(+4B，仅 RGBA32)；`0xC0..0xDF` 仅 RGBA32 是 REF17（见 §3.1）；其余非法 → `ERR_GRAMMAR`。INDEX 引用未初始化 RGB24 槽 → `ERR_GRAMMAR`；RGBA32 零槽合法（RGB=0）。
- 状态更新：普通像素（GW8/COPY_UP/短尾 same）仅当 `v != prev` 更新 `color[hash(v)]=v` 与 `prev`（RGBA 还更新 hint）；QOI 码字（MASK/短尾 same=0）解码后**总是**赋值 `color[slot(v)]=v`、`prev=v`。编码器仅对 `v != prev` 的像素生成码字并更新 color/prev/hint；组最终选 GW8/COPY_UP 也照样更新状态。

### 3.1 RGBA10 17-bit 单次 hint 颜色引用

- RGBA32 另有 64 字节 `hint`（编码端零初始化，解码端不需要 hint）。`rgbkey=(3R+5G+7B)&63`，`k=(rgbkey+11A)&63`。每个 `v != prev` 的像素在更新前先查 INDEX（`color[k]==v`）；否则若 `A != prev.A`，取 `slot=hint[rgbkey]` 并用**更新前**的 `color[slot].RGB` 与 `v.RGB` 比较，相等则写 REF17，否则回退 `0xFF+RGBA` 40-bit literal；`A==prev.A` 的 DIFF/LUMA/RGB 优先级不变。随后写 `color[k]=v`、`prev=v`，最后 `hint[rgbkey]=k`（先取旧 hint 再写）。
- REF17 位序：先 8 bit `0xC0|(slot&31)`，再 1 bit `slot>>5`，再 8 bit 新 A（共 17 bit，不按字节对齐）。解码取旧 `color[slot]` 的 RGB + 新 A 组成 v（零初始化槽 RGB=0 合法，不拒绝），再按完整 v 更新 `color[slot(v)]=v`、`prev=v`。
- 与 RGBA10 上游 FORMAT 的 GW8 文字关系：实现按实际流与旧 alpha9 参考的像素交错顺序；以 `rgba10/FORMAT.md` 修订后文字与实际 45 流为准（本核已逐字节对拍）。

## 4. I420 / YUVA420P flags7 统一平面载荷（§5–§6）

I420 与 YUVA420P 共用**同一套**平面编解码函数：`qn_row_put`/`qn_row_get` 编解码一行，`qn_yuv_put/get` 遍历平面。I420 三平面 `Y(W×H),U(cw×ch),V(cw×ch)`；YUVA 四平面 `Y,U,V,A`，A 位于 V 后、全分辨率 `W×H`、straight alpha，顺序固定。每平面独立重置 LEFT 首样本 0 与上一行状态。每平面 y>0 行首写 1 bit COPY_ROW：1=整行逐字节复制上一行（无块数据）；0=按块编码。y=0 不写此位。

每行从 x=0 起按 16 样本完整块、行末 `n=1..15` 短尾：
- 对每块计算左残差 `uL[i]=zigzag(cur[x+i]-prev)`（块首 prev=x==0?0:cur[x-1]），若 n=16 且 16 个 uL 全零 → 暂记 zero RUN（不立即写，不比较 UP）。遇到非零块、短尾或行末先 flush：每 256 块写 `1111 0 8bit(255)`；余数 r≥4 写 `1111 0 8bit(r-1)`；r=1..3 写 r 个独立 4-bit `0000`；RUN 不跨行、不覆盖短尾、每平面行内。
- 非零块/短尾：计算 LEFT GH 计划；若 y>0 计算 UP 残差 `uU[i]=zigzag(cur[x+i]-up[x+i])` 与 UP 计划；仅当 `H_U+5 < H_L` 严格更小时写 5-bit 前缀 `1111 1` + 嵌套 GH 块，否则写 LEFT GH 块。
- GH 块（n=1..16）：4-bit 标签 0..7 = 定宽 `{0,2,3,4,5,6,7,8}` bit/样本（w=0 无数据位）；8..13 = Rice k=0..5（每样本 q 个 0 + 1 bit + k 位余数，q>255 或还原值>255 → `ERR_BITS`）；14 = 截断 Rice：u<4 写 u 个 0 + 1 bit；u≥4 写 4 个 0 + 8-bit u；解码转义后 u<4 → `ERR_GRAMMAR`。**没有 k=6 普通 Rice、没有原始字节短尾路径**。候选并列取定宽→较小 k→tag14（仅严格更小才替换）。15 仅作外层前缀，嵌套 body=15 → `ERR_GRAMMAR`；y=0 的 UP → `ERR_PREFIX`；RUN 超行/尾 → `ERR_RUN`。
- 短尾 n<16 一律用 GH_n（不并入 RUN，左残差全零也写标签 0000）；y>0 可与 UP 比较。整帧最后一次性补零。

## 5. YUVA420P ROWRUN（0x0D，SYNTAX=1）

仅 `layoutflags=0x0D`（LAYOUT=1, ALPHA=1, SYNTAX=1），几何/四平面顺序/A 全分辨率/原始布局与 YUVA 基线相同。复用 flags7 行内块体（LEFT/UP、zero RUN、短尾 GH、tag14），但**删除每行 COPY_ROW 位**，改为每个平面每行开始的前缀码：

| 前缀（先写位） | 名称 | 后续 | 含义 |
|---|---|---|---|
| `0` | CODED_ROW | 该行 YUVA10 块体（无 per-row COPY 位） | y=0 也写这个 0；完成后 y+=1 |
| `10` | REPEAT_RUN | Elias gamma(n) | 仅 y>0；接下来 n 行 = 上一行（y-1）原样；y==0 → `ERR_PREFIX` |
| `11` | CONST_RUN | 8-bit 样本值 v + gamma(n) | 接下来 n 行全为 v；任意 y（含 0） |

- `n∈[1, ph-y]`；超过当前平面剩余行 → `ERR_RUN`；run 不跨平面（每平面重置行状态，y=0 无上一行）；不逐行/逐平面对齐；整帧末补零一次。
- Elias gamma：`k=floor(log2 n)`；写 k 个 `0` 后再写 n 的 k+1 位二进制（最高位先，先 1 后 k 个低位从高到低）；总长 `2k+1`。解码先数零直到第一个 1（`k>16` → `ERR_RUN`），再读 k 位（先读为高位）得 `r`，`n=(1<<k)|r`；`n>ph-y` → `ERR_RUN`。
- 编码器规范策略（解码器不依赖）：逐平面 y 递增，单次读行；整行同值 → CONST_RUN(v)（优先于 REPEAT），否则 y>0 且整行等于上一行 → REPEAT_RUN，否则 flush 待定 run 后写 `0`+CODED_ROW；相邻同 kind/同值 CONST 合并计数；行结束 prev=cur；遇首个异值/非重复行先 flush；平面结束 flush。只保存当前行、上一行与待定 run 的 (kind,value,count)。实现中 `qn_yuv_put(...,rowrun=1)` 采用该策略，`qn_yuv_get(...,rowrun=1)` 接受任何符合 §5 前缀的合法流。
- ROW_RUN 固定使用全部 flags7 行内语义（无其他开关、无常量颜色码、无针对两种纯色的特码）。错误：y=0 REPEAT → `ERR_PREFIX`；k>16 或 n 超限 → `ERR_RUN`；行体错误沿用 §4。

## 6. 状态码

`OK=0, ERR_ARG=1, ERR_MAGIC=2, ERR_LEGACY=3, ERR_FLAGS=4, ERR_UNSUPPORTED=5, ERR_GRAMMAR=6, ERR_LIMIT=7, ERR_DIMENSIONS=8, ERR_TRUNCATED=9, ERR_TRAILING=10, ERR_PADDING=11, ERR_CRC=12, ERR_BITS=13, ERR_PREFIX=14, ERR_RUN=15, ERR_CAPACITY=16`。

- 容器层：旧 magic → `ERR_LEGACY`；未知 magic → `ERR_MAGIC`；layoutflags 非法组合 → `ERR_FLAGS`；ULEB128 非最短 → `ERR_GRAMMAR`，零宽高 → `ERR_DIMENSIONS`，超限/raw 超限 → `ERR_LIMIT`；长度/补零/CRC 按 §2 顺序。
- 载荷层：位流提前耗尽 → `ERR_TRUNCATED`；QOI 非法码/未初始化 RGB INDEX/嵌套 tag15/tag14 非规范 → `ERR_GRAMMAR`；y=0 UP/COPY_UP → `ERR_PREFIX`；RUN 越行/尾/欠量 → `ERR_RUN`；Rice 超界 → `ERR_BITS`；其他 → `ERR_BITS`。`ERR_UNSUPPORTED` 保留给未来合法但未实现的 profile（当前五个 layoutflags 均已实现，不会被返回）；分配失败 → `ERR_CAPACITY`。
- 失败顺序固定按 §2；任何严格前缀（截断）、尾随、CRC/头字段损坏、补零位非零、非法标志、不匹配 `out_format` 均不得返回 `OK`。`ERR_DIMENSIONS` 在 `parse_header` 阶段返回，不需要分配输出。

## 7. 共享与行数归属

`count_lines.py` 口径：逐字符去掉 `//` 与 `/* */` 注释（保留字符串/字符字面量），剩余任一非空白字符的行计 1；空行与纯注释行（含块注释续行）不计；`#include`、宏、枚举/类型、常量表、声明、全部校验均计入。`count_lines.py --functions` 输出去注释后的函数级与模块级计行。

| 模块（起点至下个起点） | 计行 | 说明 |
|---|---:|---|
| api_declarations | 29 | 公开枚举、描述符、原型、注释以外的声明 |
| bit_crc_buffers | 85 | 小端读写、CRC、可增长写缓冲、LSB 位读写器 |
| color_rgb_rgba | 303 | 共享样本变换/颜色状态、QOI 码字与 REF17、RGB/RGBA 编解码 |
| planar_flags7_rowrun | 246 | 共享平面行函数、GH/RUN/UP、flags7 I420/YUVA、ROW_RUN 行包络 |
| qnc2_container_api | 132 | QNC2 头/ULEB128/长度/补零/CRC 校验、encode/decode/parse_header |
| **合计** | **795** | **物理 837 行**（差额 42 为纯注释/空行）；目标 ≤800，余 5 行 |

可选 CLI `qnref.c` 去注释空行 117 行、物理 120 行，不计核心预算。测试脚本与只读 C++ 参考工具不计。ROW_RUN 与基线共用行循环/容器层；纳入 ROW_RUN 前（尚无 0x0D、未合并平面循环）首版 C99 计行 726；加入 ROW_RUN 未做结构调整时 835；把基线/RUN 的行循环合并、映射表简化后为 **795**。不能把容器写成工具层规避预算：QNC2 的 132 行已在合计内。

## 8. 与旧实验流的关系与迁移边界

- 正式核心只接受 magic `QNC2`；旧 `QNA9 v1/v2`、`QNY9`、`QNRG`、`QNC1` 等一律 `ERR_LEGACY`。不静默按旧格式或旧 flags 解析。
- 旧流迁移只在工具层（本目录测试脚本中的解析/重封函数）：`QNA9 v2 layout0/flags1` 与 `QNRG v1`、`QNY9 v2 flags7`、`QNA9 v2 layout1/flags7` 分别抽取 payload 位串、校验旧头尾/补零/CRC 后，仅重算 QNC2 头/CRC 封装；payload 位串不变。正式核不包含旧格式解码/迁移代码，也不接受 QNC1。实验矩阵 flags 0..6、旧 QNA9 v1 flags4、legacy Rice k=6 与原始短尾全部留在只读研究目录/实验工具中，不进入正式核。
- 未实现：流式 `feed/finish`/`committed` 回调（仅整图，且返回前不交付）；显式零堆/固定工作区版（encode 位缓冲 `realloc`，decode 先 malloc raw 后校验）；SIMD/CUDA/性能（本参考不做性能结论）；跨布局转换、NV12/NV21 等其它布局；文件封装（CLI 为整图文件读写便利）。
- 正式核之外的上游/并发任务文档与结果各自只读；本目录未修改既有文档、review-rate9、旧研究目录或其他 agent 的 scope。
