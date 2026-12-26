# QOI Next 第十轮：正式 C99 参考核心简化、QNC2+ROW_RUN 集成与行数复算（c99ref10）

对应共享任务 **task-53**、timeline tree=tree-c5b3dc507eab6ee3。工作目录 `feat-qoi-next`（基线 `ac9996f`）。本任务只写 `research/qoi-next/c99ref10/` 与 ignored 的 `bin/qoi-next-research/build-c99ref10/`；未修改 review-rate9、用户已提交文档、旧研究目录或其他 agent scope；未执行 `git add/commit/stage`。原始 raw、实际码流、编译物、临时文件均在 ignored build 目录；报告只用匿名 ID，不含用户源路径。

## 0. 结论摘要

- 交付正式 C99 单头 [qoi_next.h](qoi_next.h)：**唯一外层容器 QNC2**，覆盖 `layoutflags` `0x00` RGB24、`0x04` RGBA32（RGBA10，17-bit 单次 hint 引用）、`0x01` I420、`0x05` YUVA420P baseline，以及 lead 本轮纳入正式核心候选的 **`0x0D` YUVA420P ROWRUN**。YUV 与 YUVA 共用同一套 flags7 平面函数；RGB 与 RGBA 共用颜色状态/码字处理；历史 flags 开关、旧 Rice k=6 双态/原始短尾、旧 `QNA9 v1` 语法不进正式核心；旧流重封只在工具层。
- C99 严格编译通过：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror research/qoi-next/c99ref10/qnref.c -o .../qnref` 零告警。
- **行数达标**：`qoi_next.h` **795 非空非纯注释行 / 837 物理行**，目标 `≤800`，**余 5 行**（计数口径与分节见 §3 与 [results/line_count.txt](results/line_count.txt)）。这 795 行**已包含** QNC2 头/ULEB128/长度/补零/CRC 校验与 ROWRUN 行包络/编解码/校验；没有把容器成本移到工具层。可选 CLI `qnref.c` 117 行另计、不计核心。相对第九轮 923/976 行减少 128 行。
- **实际对拍（最终 summary：0 failures）**：
  - 合成编码→解码回环 **470/470**（rgb 118、rgba 118、i420 118、yuva 116；含奇宽/奇高/短尾/行复制/常量/随机），且与只读 C++ 参考编码器的载荷逐字节相等 **470/470**。
  - 合成 ROWRUN/base **108/108**：三方向均通过——C99 回环、与 container10 `qnc2_tool` 实际流逐字节相等（baseline 与 rowrun 各 108）、`qnc2_tool` 解 C99 流回 raw 各 108。
  - 透明图回归集 45 项：**RGBA 45/45**、**YUVA baseline 45/45** 的 C99 decode=raw、C99 encode=QNC2 重封流；**QNC2 base 45/45 与 rowrun 45/45** 均与 container10 实际 QNC2 流逐字节相等且双向解码通过。全部匿名 ID、字节与 SHA 口径见 [results/alpha_actual.csv](results/alpha_actual.csv)、[results/qnc2_alpha_actual.csv](results/qnc2_alpha_actual.csv)。
  - I420 flags7：**306 项主表按每 10 项取 1 的分层样本 31/31 通过**（按时间预算抽样，**不是 306 全量**）；**round9 新视频 14/14 全量通过**。两者均 C99 编码载荷=yuv9_tool flags7 参考、双向解码回 raw、与独立 CSV 字节对账。抽样说明见 §4.5。
  - RGB24：留出集 59 条中按 raw 最小抽 **5/59** 通过（按 lead 时间安排不跑长全量实时 RGB）；合成 118 例覆盖四模式/GW8/RUN/MASK/COPY_UP/短尾并与 rgb8_cli 载荷逐字节。
  - 负向/边界：113 个严格截断前缀全部非 OK；旧 magic→LEGACY 6/6、非法 flags 15/15→FLAGS、ULEB 9 例、CRC 5、尾随 10、补零 17、`out_format` 4 例、手工正/负构造 4/8 例、parse_header 12 项；**0 failures**。明细见 `results/summary.json` 的 `negative`。
- **QNC2 实际总字节（含头+尾，C99 实际编码）**：

| 集合（45 项） | QNA9 v2 旧总字节 | QNC2 baseline | QNC2 ROWRUN | QNC2 相对 v2 |
|---|---:|---:|---:|---:|
| RGBA32 45 | 30,727,781 | **30,726,901**（0x04） | — | −880 |
| YUVA420P 45 | 14,344,293 | **14,343,413**（0x05） | **14,340,714**（0x0D） | −880 / −3,579 |

  QNC2 ROWRUN 比 QNC2 baseline 少 **2,699 B**，比旧 QNA9 v2 少 **3,579 B**；与 container10 的实际 `qnc2-base`/`qnc2-rowrun` 流及 comparison.csv 45/45 全字节一致。自造两个 256×256 四平面常量 YUVA 样本（全平面常量值 0 与 137）实测：**ROW_RUN 均 26 B**（baseline 分别 115 B、131 B），达到 review9 纯色 ≤33 B 目标；这是 ROWRUN 语法结果，不代表 baseline 或任意输入都 ≤33 B。
- **没有隐藏的能力声明**：本核是**整图接口**（输入/输出整块可读、malloc 输出），未实现流式 `feed/finish/committed` API、显式零堆/固定 64 KiB 历史/原位输出 API；见 §6。不做性能/SIMD/CUDA 结论。45 项透明图是回归集，不是新留出，不能据此宣称泛化；见 §5。

## 1. 交付物与复跑

| 路径 | 内容 |
|---|---|
| [qoi_next.h](qoi_next.h) | 正式 C99 参考核心（单头；`QOI_NEXT_IMPLEMENTATION` 后包含）；**计行 795 / 物理 837** |
| [qnref.c](qnref.c) | 可选整图 CLI：`encode/decode/roundtrip/header`；**不计核心**（117 计行/120 物理） |
| [FORMAT.md](FORMAT.md) | 正式格式与 API 规范：QNC2 包络、四布局/ROW_RUN 位级语义、状态码、校验顺序、行数归属 |
| [count_lines.py](count_lines.py) | 复算脚本：去注释/空行计行、模块分解、`--functions` 函数分解 |
| [tests/run_tests.py](tests/run_tests.py) | 全量/分层验证驱动程序（合成、真实流、负向/构造、summary 生成） |
| [tools/rewrap.py](tools/rewrap.py) | 工具层旧流重封（只改外层 QNC2，payload 位串不变；见 §2.5） |
| [run_all.sh](run_all.sh) | 构建正式头/只读参考工具、计行、运行验证；默认时间受限口径 |
| [results/summary.json](results/summary.json) | 最终机器可读结果（含 `core_lines` 模块分解） |
| [results/line_count.txt](results/line_count.txt) / [results/test_stdout.txt](results/test_stdout.txt) | 计行输出、最终验证 stdout（0 failures） |
| [results/alpha_actual.csv](results/alpha_actual.csv) / [results/qnc2_alpha_actual.csv](results/qnc2_alpha_actual.csv) / [results/rgb8_holdout.csv](results/rgb8_holdout.csv) / [results/i420_actual.csv](results/i420_actual.csv) / [results/i420_newvideo.csv](results/i420_newvideo.csv) | 逐项匿名 ID、几何、载荷位/字节、旧/新字节与判定 |

最终验证运行（timebox profile；0 failures；约 2 分钟）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next   # WSL
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror research/qoi-next/c99ref10/qnref.c \
    -o bin/qoi-next-research/build-c99ref10/qnref
QN_RGB_SAMPLE=5 QN_I420_STRIDE=10 python3 research/qoi-next/c99ref10/tests/run_tests.py
python3 research/qoi-next/c99ref10/count_lines.py --functions
```

`bash research/qoi-next/c99ref10/run_all.sh` 会重新编译 qnref 及只用只读源码构建的 C++ 参考工具（rgb8_cli、yuv9_tool、qnc2_tool、rgba10_tool、yuva10_tool 副本到本任务 ignored build 目录），再计行与验证。默认即上述 timebox 抽样（`QN_RGB_SAMPLE=5`、`QN_I420_STRIDE=10`）；设 `QN_RGB_SAMPLE=0 QN_I420_STRIDE=0` 可跑未抽样的长全量（本轮没有跑完未抽样全量）。CLI/API 的实际调用方式见 §2.6，已同步给 newdata10/verify10。

## 2. 正式核心的设计与简化

### 2.1 唯一容器 QNC2（已计入核心 132 行）

```
"QNC2" 4B | layoutflags 1B | width ULEB128(1..3B) | height ULEB128(1..3B)
| LSB-first payload（各 profile 自定界）| CRC32 u32LE(覆盖 [0,total-4))
```

- 头长 7..11 B，尾 4 B，无 version/header CRC/raw_size/payload_bits/total_length。合法 layoutflags：`0x00,0x04,0x01,0x05,0x0D`；其它值/组合→`ERR_FLAGS`。旧 magic（QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT）→`ERR_LEGACY`，未知→`ERR_MAGIC`。
- ULEB128 必须 1..3 B 且最短（多字节末字节不得 0x00）；宽高 1..65536；0→`ERR_DIMENSIONS`，超限/续字节过多→`ERR_LIMIT`，非最短→`ERR_GRAMMAR`，字节不足→`ERR_TRUNCATED`；原始字节数用 u64 推导，`>0xFFFFFFFF`→`ERR_LIMIT`。
- 全量解码顺序：magic→layoutflags→ULEB/宽高/raw 上限→载荷语法→长度（多=ERR_TRAILING/少=ERR_TRUNCATED）→末尾补零（ERR_PADDING）→CRC（ERR_CRC）→成功。任一失败释放输出，**返回的指针只在全部检查通过后给出**。
- 容器必要读写/校验（magic、flags 表、LEB128 编解码、头解析、 encode 头与尾 CRC、decode 长度/补零/CRC、状态码）全部在正式头 `qnc2_container_api` 的 132 行内。

### 2.2 YUV/YUVA 统一 flags7 平面函数（删历史 flags 与旧 Rice 双态）

- I420 与 YUVA 共用 `qn_row_put/qn_row_get`（一行的块编解码）与 `qn_yuv_put/qn_yuv_get`（平面遍历）；没有独立的旧 YUVA flags4 路径，没有 flags 0..7 的逐位开关分支。正式核只实现 flags7 单一语义：y>0 行首 1-bit COPY_ROW（仅 baseline）、16 样本完整块、短尾 n=1..15 GH、zero-RUN、LEFT/UP（`H_U+5<H_L` 严格）、GH 标签 0..7 定宽 `{0,2,3,4,5,6,7,8}`、8..13 Rice k=0..5、14 截断 Rice（u<4→u 个0+1；u≥4→4个0+8bit u；**无 k=6 普通 Rice**，解码 u<4→ERR_GRAMMAR）。短尾全用 GH，不再有原始字节短尾路径。
- YUVA 四平面固定 Y→U→V→A，A 全分辨率在 V 后（straight alpha），各平面 Y/A=W×H、U/V=ceil(W/2)×ceil(H/2)；独立重置 LEFT/上一行。I420 为 Y,U,V 三平面。
- 状态/错误：UP 首行→ERR_PREFIX；嵌套 body tag15→ERR_GRAMMAR；RUN 越行/短尾欠量→ERR_RUN；Rice q>255 或 u>255→ERR_BITS；位耗尽→ERR_TRUNCATED。

### 2.3 RGB/RGBA 共享颜色状态与 RGBA10 版本化 17-bit 引用

- RGB24 与 RGBA32 共用 `QnState`（64 槽颜色表、prev、64B hint）、`qn_pack/qn_hash/qn_slot/qn_init/qn_note`、`qn_code/qn_gpix`、`qn_rgb_put/qn_rgb_get` 与 RUN/GW8/MASK/COPY_UP 组骨架；RGBA 仅增加 17-bit 引用与 hint 规则。GW8 实现按实际流为**像素交错**（另见 §2.4 的 FORMAT 笔误核对）。
- RGBA10 仅替换原本要写 `0xFF+RGBA` 40-bit literal 的情形：首字节 `0xC0..0xDF` 低 5 bit + 1 bit 高 slot + 8 bit 新 A（17 bit）；`0xE0..0xFD` 非法→ERR_GRAMMAR；`0xFE` RGB / `0xFF` RGBA 保留；INDEX/DIFF/LUMA/RGB 优先级与 COPY_UP `4W≤49152` 不变。hint zero-init；`rgbkey=(3R+5G+7B)&63`、`k=(rgbkey+11A)&63`；先取旧 hint 比对更新前 `color[slot].RGB`，命中才写 17-bit，否则 literal；随后 `color[k]=v`、`prev=v`、`hint[rgbkey]=k`。GW8/COPY_UP/INDEX/MASK/短尾扫描中 `v!=prev` 都更新状态；QOI 码字解码后总是赋值 color/prev。零初始化槽指向 RGB=0 合法（不拒绝）。旧 QNA9 v1 的 0xC0..0xFD 旧释义不进入本核。
- 透明短尾（RGBA）：每像素 1-bit same，0 后接一个 RGBA10 码字（可 17-bit 引用）。

### 2.4 与 FORMAT 文字/旧流的核对

- verify10 指出旧 alpha9/rgba10 FORMAT 的 GW8 文字曾写为 channel-major；实际旧 alpha9 与 rgba10 实际流均为 **pixel-interleaved**（每像素依次 R-G,G,B-G,A）。本 C99 实现按实际流像素交错（`qn_rgb_put`/`qn_rgb_get`），并已用 RGBA 全部 45 条实际流编码逐字节相等校验；未修改 rgba10 目录（由 rgba10 修 FORMAT 文字）。若按错误文字实现，本报告的实际流对拍会暴露不一致。
- 旧实验格式（QNA9 v1 layout0/1, flags4, 旧 QNA9 v2、QNY9 其它 flags、QNC1）均不被正式核静默解释；只接受 QNC2。工具层 [tools/rewrap.py](tools/rewrap.py) 仅在旧头尾/长度/CRC/补零校验通过、且 payload 语义等于正式 baseline 时重封：QNRG v1→0x00；QNA9 v2 layout0 flags1→0x04；QNA9 v2 layout1 flags7→0x05；QNY9 v2 flags7→0x01。QNA9 v1（flags4 旧语义）、其它 flags、QNC1 拒绝；0x0D 因改动载荷不提供重封（由正式编码器实际生成）。
- 旧容器总字节 vs QNC2：旧头+尾固定 32 B（QNY9/QNA9 v2）；QNC2 为头 7..11 B + 尾 4 B。RGBA 45 项头字节和 380（平均 8.44 B），总省 880 B；YUVA 同；这是容器包络节省，不改变载荷压缩算法。

### 2.5 ROWRUN（0x0D）纳入正式核心

- 仅 `layoutflags=0x0D`（LAYOUT=1, ALPHA=1, SYNTAX=1），几何/四平面顺序同 YUVA10，复用 flags7 行内块体，删除 per-row COPY 位；每平面行前缀：`0`=CODED_ROW（y=0 也写 0），`10`=REPEAT_RUN+gamma(n)（仅 y>0；复制上一行到接下来 n 行），`11`=CONST_RUN+8-bit v+gamma(n)（任意 y）。gamma 编 n（不是 n−1）：k=floor(log2 n) 个 0 后接 k+1 位 MSB-first；n∈[1, ph−y]；跨平面重置；仅帧末补零一次。
- 编码器按 container10 §6.3 规范策略：整行常量→CONST（优先于 repeat）；否则 y>0 且整行=上一行→REPEAT；否则 flush 后 CODED_ROW；相邻同 kind/同值合并；平面末 flush；只保存当前行、上一行与待定 run。解码器接受任何合法前缀，校验 y=0 REPEAT→ERR_PREFIX、k>16 或 n 超剩余行→ERR_RUN、行体错误按 §2.2。
- 实现：`qn_gamma_put/qn_gamma_get`、`qn_rowrun_flush` 及 `qn_yuv_put/get` 中的 `rowrun` 分支；全部计入 `planar_flags7_rowrun` 的 246 行。无针对常量颜色的特码，无其它 flags 复活。
- 行数：baseline-only 首版 726 计行；直接加 ROWRUN 未合并时为 835（超 35）；合并基线/RUN 的行循环（`qn_yuv_put/get`）、共享几何遍历、映射表改查表后为 **795**。合并是正常的共享平面循环，未删校验、未压行/未多语句塞行。

### 2.6 公开 API 与 CLI

- 头文件 API：
  - `int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h)`：只解析头，返回状态；`h` 得 width/height/format/flags/header_size（flags=1 表示 0x0D）。
  - `int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size)`：`d.format∈{0..3}`，`d.flags=0` 或 `QOI_NEXT_YUVA420P + QOI_NEXT_ROW_RUN(1)`；成功返回 malloc 的 QNC2 流。
  - `int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels)`：`out_format=KEEP` 或流原生 format；全部检查通过才返回 malloc raw；失败 `*d` 清零且输出为 NULL。
  - 状态码：`OK=0, ERR_ARG=1, ERR_MAGIC=2, ERR_LEGACY=3, ERR_FLAGS=4, ERR_UNSUPPORTED=5, ERR_GRAMMAR=6, ERR_LIMIT=7, ERR_DIMENSIONS=8, ERR_TRUNCATED=9, ERR_TRAILING=10, ERR_PADDING=11, ERR_CRC=12, ERR_BITS=13, ERR_PREFIX=14, ERR_RUN=15, ERR_CAPACITY=16`（`ERR_UNSUPPORTED` 保留；当前五种合法 layoutflags 均已实现）。
- 可选 CLI `bin/qoi-next-research/build-c99ref10/qnref`（源码 [qnref.c](qnref.c)，不计核心）：
  - `qnref encode <fmt> <w> <h> <raw-in> <stream-out>`，`fmt ∈ rgb|rgba|i420|yuva|yuvar`；`yuva`=0x05 baseline，`yuvar`=0x0D ROWRUN。
  - `qnref decode <stream-in> <raw-out> [expected-fmt]`；`qnref roundtrip <fmt> <w> <h> <raw-in> <stream-out>`；`qnref header <stream>` 打印 `status/width/height/format/flags/header_size`。
  - encode/decode 失败退出码 4，stderr 为 `encode status=N`/`decode status=N`；成功 stdout 以 `OK` 开头。用法已直接消息给 newdata10/verify10/lead，供独立端实际调用。
  - `tools/rewrap.py <legacy-in> <qnc2-out>` 是独立迁移工具，不属于核心 API。

## 3. 行数复算（诚实口径）

口径与第九轮一致（[count_lines.py](count_lines.py)）：逐字符去掉 `//` 与 `/* */` 注释（保留字符串/字符字面量），剩余任一非空白字符的物理行计 1；空行与纯注释行（含块注释续行）不计；`#include`、宏、typedef/枚举/常量表、所有声明与校验均计入。没有压缩排版、没有把多语句塞一行、不删校验、不把正式容器/ROW_RUN 藏到工具层。

| 模块（按源文件标记切分） | 计行 | 主要内容 |
|---|---:|---|
| api_declarations | 29 | 公开枚举、状态码、描述符/头结构、三个 API 原型、行运行标志 |
| bit_crc_buffers | 85 | 小端 32 位读写、逐位 CRC-32、增长写缓冲、LSB 写位器（put/zero/putv/finish）、带上限读位器 |
| color_rgb_rgba | 303 | qn_zz/宽度表、QnState、颜色表/prev/hint 状态、QOI 码字编/解（含 REF17）、RGB/RGBA 四模式编码器与解码器 |
| planar_flags7_rowrun | 246 | GH 计划/写/读、zero-RUN、块/行编解码、gamma 编解码、ROW_RUN 行 flush、统一 `qn_yuv_put/get`（baseline 与 ROWRUN） |
| qnc2_container_api | 132 | QNC2 格式/映射表、raw 大小、ULEB128 编/解、头解析、encode 头/尾 CRC、decode 长度/补零/CRC 与交付 |
| **合计** | **795** | **物理 837 行**；空行/纯注释=42 行；**目标 ≤800，达标，余 5 行** |

- 可选 CLI `qnref.c`：去注释空行 117 行、物理 120 行，**不计核心预算**；测试脚本、工具层 `rewrap.py`、只读 C++ 参考工具均不计。
- 演进（均为实测）：第九轮旧头 `c99ref/qoi_next.h` **923 计行 / 976 物理**（旧 REPORT）；本轮去 ROWRUN 首版 **726 / 764**（原 923−197；删除历史 flags/Rice 双态/旧 magic 容器、统一平面循环、共享颜色后）；纳入 ROWRUN 未做结构合并 **835 / 877**；合并 `qn_planar_put/qn_rowrun_put` 为 `qn_yuv_put`、`qn_planar_get/qn_rowrun_get` 为 `qn_yuv_get` 并简化映射表后 **795 / 837**。相对 923 减少 **128 行**（−13.9%）。
- 函数级计行（去注释后）见 `results/line_count.txt`（`count_lines.py --functions`）。最大的函数：`qn_rgb_get` 104、`qn_rgb_put` 66、`qn_gpix` 59、`qn_code` 42、`qn_yuv_get` 42、`qoi_next_decode` 34、`qoi_next_encode` 32、`qn_gh_get` 31、`qn_yuv_put` 31、`qn_row_get` 30；ROW_RUN 专属 `qn_gamma_put` 6 + `qn_gamma_get` 15 + `qn_rowrun_flush` 6 = 27 行，其余 ROWRUN 行包络在 `qn_yuv_put/get` 的共享循环分支内。
- 完整函数级表见 [results/line_count.txt](results/line_count.txt)。

## 4. 验证覆盖与证据

环境：WSL2 Linux x86-64，gcc/g++ 16.2.1。所有临时 raw/streams/out 均在 ignored `bin/qoi-next-research/build-c99ref10/tmp`。最终结果：[results/summary.json](results/summary.json)，stdout：[results/test_stdout.txt](results/test_stdout.txt)（0 failures，退出码 0）。

### 4.1 合成矩阵（470 例，全通过）

- 尺寸（19 组）：`1×1,2×3,3×2,4×4,7×5,8×8,9×7,15×9,16×16,17×5,18×3,31×17,33×4,63×3,127×5,128×3,129×2,256×2,257×1`；图案 6 种：gradient、random、constant、rowrepeat（触发行 COPY/RUN/UP）、sparse（0/255/1/254 等）、smooth（相邻行小差分，触发 UP）。另加 COPY_UP 门限边界：rgb `16384×2/16385×2`、rgba `12288×2/12289×2`（row=49152 的开关边界）、i420 `65536×1/65536×2`、yuva `65536×1`（各 2 图案）。
- 每例：`qnref roundtrip`（C99 encode→decode 逐字节=raw）通过 **470/470**；C99 编码载荷与独立 C++ 参考（rgb8_cli / rgba10_tool / yuv9_tool flags7 / yuva10_tool）逐字节相等 **470/470**（rgb 118、rgba 118、i420 118、yuva 116）。总 C99 QNC2 字节 560,507（仅这些样本）。
- 合成覆盖了奇数/极小/阈值宽度、所有短尾长度、常量零残差、COPY_UP、MASK/GW8/RUN、以及 YUVA 第四平面 A；C++ 参考只读复用，不修改其目录。

### 4.2 ROWRUN / baseline 合成（108 例，全通过）

- 18 尺寸 ×6 图案（含 `1×1,2×3,7×5,15×9,17×5,33×4,127×5,128×3,257×3,65536×2` 等）×108：C99 `yuvar` roundtrip=raw 108/108；C99 编码 `0x0D` 流与 container10 `qnc2_tool encode --mode rowrun` 逐字节相等 108/108；C99 编码 baseline `0x05` 与 `qnc2_tool --mode base` 逐字节相等 108/108；`qnc2_tool decode` 解 C99 的 rowrun/base 流回 raw 各 108/108。覆盖了长 CONST_RUN（gamma 到 n=65536）、REPEAT_RUN、编码器常量优先于 repeat、跨平面重置、奇宽短尾与 UP。

### 4.3 透明图回归集 45 项（RGBA/YUVA 实际流）

45 个匿名 ID 来自 `review-rate9/alpha.csv`（15 个 legacy + r8game09/r8game11/r8win00 + 27 个 r9a00..r9a26）。这是**已用过的回归集**，不算新留出。

| 集合 | 旧流条目/字节 | 新 QNC2 | 判定 |
|---|---:|---:|---|
| RGBA32（QNA9 v2 layout0 flags1，45 条实际流） | 45 / 30,727,781 B | 45 / **30,726,901 B**（0x04） | 旧头尾/CRC/补零校验 45/45；C99 decode=raw 45/45；C99 encode 与同 payload 重封的 QNC2 全字节相等 45/45；与 rgba10 comparison.csv 45/45 元数据一致 |
| YUVA420P（QNA9 v2 layout1 flags7，45 条实际流） | 45 / 14,344,293 B | 45 / **14,343,413 B**（0x05） | C99 decode=raw 45/45；C99 encode=重封流 45/45；与 yuva10 comparison.csv 45/45 元数据一致 |
| YUVA420P container10 实际 QNC2 base 流 | — | 45 / 14,343,413 B | C99 encode 逐字节=实际 base 流 45/45；C99 decode=raw 45/45；qnc2_tool 解 C99 流=raw 45/45；CSV 字节 45/45 |
| YUVA420P container10 实际 QNC2 ROWRUN 流（0x0D） | — | 45 / **14,340,714 B** | C99 encode 逐字节=实际 rowrun 流 45/45；C99 decode=raw 45/45；qnc2_tool 解 C99 流=raw 45/45；CSV 字节 45/45 |

- RGBA 45 载荷位数合计 245,810,591 bit；YUVA baseline 45 载荷位数合计 114,742,626 bit。QNC2 头字节和 380 B（45 项）。RGBA 总字节相对 QNA9 v2 省 880 B，YUVA baseline 省 880 B，ROW_RUN 相对 v2 省 3,579 B。
- 逐项哈希与参考 comparison.csv 核对（rgba10 的 rgba10_sha256、payload_bits；yuva10 的 v2_sha256、v2_payload_bits/v2_bytes；container10 的 qnc2_base/rowrun bytes）均在 [real_alpha/real_qnc2 逻辑] 中验证；失败为 0。明细 CSV 见 §1。

### 4.4 纯色 256×256

- 本任务自造两个四平面全常量 raw（256×256 YUVA，平面字节恒定值 v=0 与 v=137）：`yuvar` roundtrip 均 OK，QNC2 总长均 **26 B**；同 raw 的 `yuva` baseline 分别为 **115 B / 131 B**。ROW_RUN 编码器按规范每个平面写 1 个 CONST_RUN（Y/A gamma(256)=17 bit、U/V gamma(128)=15 bit），共 104 bit=13 B，加 9 B 头（w/h=256 各 2 B）+4 B CRC=26 B；与 container10 §6.5 的 26 B 预期一致。baseline 存在逐行/零块开销，不在 33 B 内；这是语法固有结果，不是本核取巧。

### 4.5 I420 flags7 与 RGB24 的真实流覆盖（按时间预算，非全量）

- **I420 主表** `review-rate8/i420.csv` 306 条中，按原表顺序每 10 条取 1 条得到 **31 条分层样本**（索引 0,10,…,300；含 4K auto_cam 帧、各种分辨率/奇数宽高与 round8/UI 组）。31/31：C99 encode（QNC2 0x01）载荷=yuv9_tool flags7 参考流（去旧容器重封后逐字节相等）；C99 decode 重封流=raw；yuv9_tool 解 C99 载荷重新封回 QNY9=raw；实际 QNC2 总字节与 `tailTagRow` CSV 期望 31/31 相符。31 条旧总字节 63,773,451→QNC2 63,772,862（省 589 B）；载荷位数合计 510,179,549 bit。**未跑 306 全量**：其余 275 条未在本轮最终结果中测试（lead 要求不再跑长时间全量；时间预算内仅此分层样本；不得把上表当全量）。
- **round9 新视频 I420**：14/14 全量通过同一组双向/字节检查；旧 18,207,831 B→QNC2 18,207,565 B（省 266 B）；载荷位数 145,659,020 bit。与 306 表分开统计，未混入。
- **RGB24**：round8 实际留出 59 条中取 raw 最小的 **5 条**（按 lead“不再跑很久的全量实时 RGB”要求）：decode=raw 5/5、encode=QNC2 0x00 与 QNRG 实际流重封逐字节相等 5/5、rgb8_cli 解 C99 载荷回 raw 5/5，旧 4,480,297→QNC2 4,480,202（省 95 B）。其余 54 条未在最终抽样中跑；合成 118 例 RGB 与 rgb8_cli 载荷逐字节相等，覆盖 RGB 四模式语法。
- 覆盖坦率口径：本轮不是“45 外全部真实流全量”；I420 为 31/306 分层样本 +14/14 视频；RGB 为 5/59 最小样本；RGBA/YUVA 与 QNC2 base/rowrun 是 45/45 全量。

### 4.6 负向、截断、CRC、补零、构造语义（0 failures）

- 严格前缀：对 rgb 3×2、rgba 1×1、i420 1×1、yuva 2×3、yuvar 257×3（常量）五条合法流的所有严格前缀 **113/113 全被拒**（非 OK）。
- 旧 magic 6/6（`QNC1,QNRG,QNY8,QNY9,QNA9,QNXT`）→ERR_LEGACY；未知 magic→ERR_MAGIC；长度<4→ERR_TRUNCATED。
- layoutflags 非法 15 例→ERR_FLAGS（`0x02,0x03,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0E,0x0F,0x10,0x40,0x80,0xFF`）；`0x0D` 头部解析 OK 且 flags=1、format=3。
- ULEB128 9 例：宽/高非最短→ERR_GRAMMAR；宽或高 0→ERR_DIMENSIONS；>65536→ERR_LIMIT；第 4 字节/3 字节后续→ERR_LIMIT；截断 varint→ERR_TRUNCATED；`4wh>0xFFFFFFFF`（65536×65536 RGBA）→ERR_LIMIT；头长/宽度解析 6 组（1,127,128,255,65536 宽；7..11 B 头）与 5 种真实流的 header_size/format/flags 均正确。
- CRC 翻转 5/5→ERR_CRC；尾随 0x00/0xFF 各 5/5→ERR_TRAILING；补零位翻转（重算 CRC 后）共 17 例→ERR_PADDING；`out_format` 不匹配 4/4→ERR_ARG。
- 手工合法控制流 4 例（RGBA 17-bit 引用指向零初始化槽 RGB=0、A=0x80；I420 1×1 全零 tag；ROW_RUN 四平面 CONST_RUN；ROW_RUN coded row + REPEAT_RUN）都解码为预期 raw；手工非法 8 例（RGBA 0xE0、I420 首行 UP、tag14 非规范 u<4、RGBA RUN 越行、RGBA 首行 COPY_UP、ROW_RUN y=0 REPEAT、CONST n 超剩余、gamma k>16）全部被拒且分类码为 ERR_GRAMMAR/ERR_BITS/ERR_RUN/ERR_PREFIX 中对应值。合计拒绝类负例 188 个（严格前缀 113 + 旧 magic 6 + 未知 magic 1 + flags 15 + ULEB 9 + CRC 5 + 尾随 10 + 补零 17 + 手工非法构造 8 + out_format 4 = 188；不含 4 个合法构造与 12 项 parse_header 检查）。
- 说明：负向是构造/定向测试，不是穷举所有语法分支或 fuzzing；已覆盖本轮要求列出的截断/CRC/补零/尾随/非法标志/错误码主类。未做 ASan/UBSan/大端/32 位专门测试（代码显式按字节组装，未声称跨平台验证）。

## 5. 泛化边界（必须与回归结果分开）

- 上述 45 项透明图是**第九轮已用过的回归集**（review-rate9 已明确“不可冒充新留出”）；45/45 只说明本轮简化/新容器/新 hint 没破坏已知回归，不代表新数据泛化。
- 据 lead 通报的新留出 74 项结果（由 newdata10 实测，本任务未重测、本报告不制造数字）：RGBA10 主组 61 项仅 36 胜 25 负、总节省约 0.94%；YUVA10 主组 61 项 8 胜 53 负、总字节反增约 2.98%。因此 RGBA/GW8/REF17 与 YUVA flags7 在回归集上的全胜**不能外推**。ROW_RUN 对 baseline 的 −2,699 B 也只是这 45 项回归的结果；container10 对普通流的评估与 lead 的取舍以他们报告为准。
- QNC2 容器的 880/880/3,579 B 节省是头尾封装开销差异（固定 32 B → 7..11+4 B），不是压缩算法或泛化收益；不改变逐图比较的输赢（除临界余量外应逐项减去相同或近似相同头尾差；不应把总字节节省当算法改进）。本任务没有宣称总体对 QOI/QOY 的胜负结论。

## 6. 未实现、缺口与诚实说明

1. **流式 API 不存在**：没有 `feed/finish/committed` 状态机；`qoi_next_decode` 是整图调用，先 malloc 整幅 raw 并写入内部 tentative，全部语法/长度/补零/CRC 通过后才返回指针，失败释放且不暴露输出。没有分片校验/逐行回调/增量输出。流式语义由 container10 C++ 原型演示（其 794 行含流式框架）。
2. **显式零堆/固定工作区未实现**：encode 的位缓冲用 `malloc/realloc` 增长（不预知上界），decode 先 malloc raw；没有调用方提供输出/位缓冲、没有 64 KiB 固定历史、没有 in-place 行解码、没有严格单遍/逐行 API。整图编解码只需输入/输出整幅缓冲即可工作、无额外行历史，但这不等于零堆。固定内存原型归 mem10；本 C99 参考没有集成。
3. **覆盖非全量**：真实 I420 主表仅 31/306 分层样本（+14/14 新视频全量）；RGB 仅 5/59 最小样本；其余未跑。合成矩阵只代表给定图案/尺寸；不保证穷尽所有输入。
4. **旧格式迁移范围有限**：正式核只读 QNC2、拒绝全部旧 magic；`tools/rewrap.py` 仅做外层重封且限于 QNRG v1、QNA9 v2 RGBA layout0 flags1、QNA9 v2 YUVA layout1 flags7、QNY9 v2 flags7；**不支持** QNA9 v1/QNY9 其它 flags/QNC1 转码、也不把旧载荷转成 ROWRUN。没有旧格式解码器或消融矩阵（保留在只读研究目录，不计正式核心）。
5. **状态/API 局限**：`qoi_next_header` 提供 width/height/format/flags/header_size，未单列 raw_bytes（可由几何推导）；`decode` 输出固定 malloc（无调用方缓冲/容量查询）；没有可配置的低于 4 GiB 的资源上限（仅规范 raw≤0xFFFFFFFF，malloc 失败→ERR_CAPACITY）；无错误消息字符串/位置诊断，只有状态码。`ERR_UNSUPPORTED` 已定义但当前五个合法 profile 都已实现，暂不会返回。
6. **未测量**：不做性能、吞吐、SIMD、CUDA、延迟结论；仅做标量 C99 正确性/字节对拍。未做 ASan/UBSan/跨平台/32 位/大端专门验证、未做系统 fuzz。
7. 没有修改 review-rate9/用户文档/其他 agent 目录；没有 git add/commit/stage。旧 raw、实际流、编译物与测试临时文件都在 ignored build 目录中，不在 tracked。仓库中并行 agent 的目录/结果只读引用，不属本任务交付。

## 7. 关键结论对照 review9 的逐项回应

| review9 要求 | 本轮正式 C99 落实 |
|---|---|
| YUV/YUVA 统一 flags7 唯一主候选、每平面首行外一位相等才复制 | 同一 `qn_row_put/get`+`qn_yuv_put/get`；I420 三平面 / YUVA 四平面 Y,U,V,A；仅 flags7 语义，无 flags 矩阵；ROW_RUN 用行前缀取代 COPY 位 |
| 删除旧 flags/Rice k=6 双态，旧格式迁移留工具层 | 正式核无旧分支/旧 magic；`rewrap.py` 仅工具层外包装迁移；旧 v1/flags 不静默解释 |
| RGB/RGBA 共享颜色状态与码字；RGBA 17-bit 单次 hint | 共用 `QnState`/`qn_code`/`qn_gpix`/组框架；REF17+hint 按 rgba10 实际流全字节对拍 45/45 |
| 统一正式容器、必要读写/校验计入核心 | QNC2 132 行（含头/ULEB/长度/补零/CRC/错误码）计入 795；容器10 实际流 45 base+45 rowrun 全字节相等 |
| 重新统计 ≤800、诚实报告 | **795/837，达标余 5**；旧 923→新 795；ROW_RUN 全功能计入；未为行数删校验或压排版 |
| 旧格式不得静默改义、旧流迁移工具层 | 只接受 QNC2；旧 magic→ERR_LEGACY；迁移只重封且逐项校验 |
| 不冒充新留出、估算/实测分开 | 45 为回归集；§5 引用 lead 新留出反向结果；本文所有字节/行数均为实际生成/实测，未把估算当实测 |
| 流式/显式零堆等未实现如实说 | §6 明确整图 only、非零堆、无固定历史、无流式；由 mem10/container10 负责其它原型 |
| 纯色 256×256 ≤33 B（review9 的建议目标） | ROW_RUN 实测 26 B（两个自造全常量样本）；baseline 不是；已在 §4.4 说明只对 ROWRUN 成立 |
