# QOI Next 第九轮：最小 C99 参考实现与首次行数预算核算

对应共享任务 **task-47**、timeline `tree-7174d07c5379306a`（任务 c99ref）。工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL 同路径 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。本轮只写 `research/qoi-next/c99ref/` 与 ignored 的 `bin/qoi-next-research/build-c99ref/`，未修改其他 codec 目录，未执行 git add/commit/stage。

## 0. 结论摘要

- 交付一个纯 C99 单头文件整图参考实现 [qoi_next.h](qoi_next.h)（`#define QOI_NEXT_IMPLEMENTATION` 后包含），`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` 零告警通过。覆盖 4 个布局、3 个实验容器：

  | 布局 | 容器（magic/version/layout/flags） | 语法 |
  |---|---|---|
  | RGB24（紧排 R,G,B） | QNRG v1 / layout 0 / flags 1 | 8 像素完整组四模式：GW8（R−G,G,B−G）、长 RUN、MASK+QOI 像素码字、COPY_UP；行尾原始 24-bit/像素短尾 |
  | RGBA32（紧排 R,G,B,A） | QNA9 v1 / layout 0 / flags 1 | 与 RGB24 同构的四通道 GW8_4（R−G,G,B−G,A）、RUN、MASK+QOI RGBA 码字（INDEX/DIFF/LUMA/RGB/RGBA）、COPY_UP；**修订后短尾**：每像素 1 bit same，0 后接一个 QOI RGBA 码字 |
  | I420（Y｜U｜V） | QNY9 v2 / layout 0 / flags 0..7 | 16 样本 GH 块（定宽/Rice k=0..6）、行内零残差 RUN、块级 LEFT/UP；bit0=短尾 GH、bit1=tag14 截断 Rice、bit2=平面内行 COPY；flags=7 为 final tag set |
  | YUVA420P（Y｜U｜V｜A，A 全分辨率在 V 后） | QNA9 v1 / layout 1 / flags 1 | Y/U/V/A 四个独立平面，GH16 + 行内零 RUN + 块级 LEFT/UP，每平面 y>0 每行先 1 bit COPY_ROW；尾部原始 8-bit |

- 所有最终测试通过（timebox profile，`failures: 0`）：
  - **合成矩阵 2,534 例**：C99 编码与 C++ 参考逐字节相等 2,534/2,534；C99 解码 C++ 流还原 raw 2,534/2,534；C++ 解码 C99 流还原 raw 2,534/2,534。其中 I420 flags 0..7 各 232 例（1,856 例），RGB24/RGBA32 各 227 例，YUVA420P 224 例。
  - **真实 RGB24**：round8 留出 59 条**官方实际流**全部 C99 解码逐字节等于 raw、C99 编码逐字节等于实际流、SHA-256 与记录一致（59/59/59）；主集抽 5/105 条（按 raw 最小）C99 编码与 rgb8_cli 一致且 C99 解码无损（5/5）。
  - **真实 I420**：抽 12/234 条留出样本 flags=7，C99 编码=yuv9_tool 逐字节（12/12）、C99 解码 C++ 流无损（12/12）、C++ 解码 C99 流无损（12/12）；另 2 张真实图 × flags 0..7 共 16 例全部编码逐字节一致且 C99 解码无损（16/16）。
  - **真实 alpha**：alpha9 round3 的 15 项（RGBA32+YUVA420P）再取 round9 新真透明前 6 项（共 21 项、42 条流）与 alpha9 C++ 参考双向核验：编码逐字节 42/42、C99 解码 C++ 42/42、C++ 解码 C99 42/42。
  - **负向与构造语义**：637 个非法/截断/尾随/位翻转/语义非法输入全部被拒（637/637），12 个手写合法控制流全部解码正确（12/12）。
  - 详细数字见 [results/summary.json](results/summary.json)，stdout 见 [results/test_stdout.txt](results/test_stdout.txt)。

- **首次行数预算核算**：`qoi_next.h` 非空非注释 **923 行**（物理 976 行，空行/纯注释不计；含 `#include`、宏、类型、表、声明、校验）。RGB/RGBA 子预算 `shared_core 135 + rgb_rgba 381 = 516` 行（再加公共 API 25 行为 541）**≤600 通过**；加入 YUV 后累计 **923 > 800，超 123 行（+15.4%）**，**P1“含 YUV ≤800”目标本轮未通过**。超支来源与可删减优先级见 §3。

## 1. 交付文件与复跑

| 文件 | 说明 |
|---|---|
| [qoi_next.h](qoi_next.h) | 单头文件 C99 参考实现（整图 encode/decode，4 布局 3 容器）；预算只计此文件 |
| [qnref.c](qnref.c) | 可选整图文件 CLI（encode/decode/roundtrip）；129 行非空非注释，**不计入**头文件预算 |
| [count_lines.py](count_lines.py) | 准确行数统计脚本：去 `//` 与 `/* */` 后仍有代码的物理行；`--functions` 按函数列出；自动输出分节/子预算与总数 |
| [tests/run_tests.py](tests/run_tests.py) | 验证主程序：合成矩阵、真实集、alpha 交叉、负向构造；写 results/summary.json |
| [tests/alpha9_crosscheck.cpp](tests/alpha9_crosscheck.cpp) | 只读 include alpha9 的 QNA9 C++ 头做桥接（round3/round9 alpha 对照用） |
| [run_all.sh](run_all.sh) | WSL/Linux 一键编译 C99（严格告警）+ 四个参考工具 + 行数 + 全测试；`QN_C99REF_TIMEBOX=1` 为时间盒档 |
| [results/line_count.txt](results/line_count.txt) | 行数分节、逐函数与合计（脚本实际输出） |
| [results/summary.json](results/summary.json) / [results/test_stdout.txt](results/test_stdout.txt) | 最终验证数字与运行日志 |

复跑（WSL）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
QN_C99REF_TIMEBOX=1 bash research/qoi-next/c99ref/run_all.sh   # 本轮最终数字；约 2.5 分钟
bash research/qoi-next/c99ref/run_all.sh                        # 不做真实集抽样的完整脚本（真实集全部 105/234/42 项，较慢）
```

环境：WSL2 Linux x86-64，gcc/g++ 16.2.1（`gcc -std=c99` 严格告警编译 `qnref.c`；C++ 参考以 `-std=c++17` 或 `-std=c++20` 编译）。参考源只读复用：`rgb8/rgb8_cli.cpp`（round8 C++）、`yuv9/src/yuv9_tool.cpp`（round9 C++）、`alpha9/alpha9_buffers.hpp`（alpha9 C++ 头，含最终修订短尾）。构建物只落 `bin/qoi-next-research/build-c99ref/`。

API 口径（详见头文件顶部注释）：

```c
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_next.h"
/* desc: width,height,format,colorspace,flags
   format: QOI_NEXT_RGB / QOI_NEXT_RGBA / QOI_NEXT_I420 / QOI_NEXT_YUVA420P
   I420 encode 时 flags 取 0..7（1 短尾GH，2 截断Rice tag14，4 行COPY）；最终推荐 7。
   其他布局忽略 flags。*/
uint8_t *qoi_next_encode(const void *pixels, const qoi_next_desc *d, size_t *out_size);
void    *qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format);
```

- 仅**整图内存接口**：返回 `malloc` 缓冲由调用方 `free`；失败返回 `NULL`（`decode` 同时清零 `*d`）；无错误码枚举、无文件封装、无流式 API。
- 输入/输出按流原生布局紧排；`decode` 的 `out_format` 只接受 `QOI_NEXT_KEEP` 或流自身格式，不做跨布局转换。
- 编码器直接读整幅输入（前一行从输入取得）；解码器把已解码的上一行（在输出缓冲中）作为 UP/COPY_UP 的历史，不另分配行缓冲。这是“整图接口可读取已有输入行和已重建输出行”的最小实现，不是流式/固定内存核心。
- 编码位写使用可增长缓冲（`realloc`），不预设最坏上界；解码先按头/尾几何校验长度、CRC 与补零，再解码。

## 2. 验证覆盖与证据

### 2.1 合成矩阵（2,534 例，全部双向逐字节）

图案：`gradient`、`random`、`rowrepeat`（奇数行复制上一行，触发 COPY_UP/行 COPY）、`runs`（长同值段）；宽高覆盖 1/2/3/4/5/7/8/9/15/16/17/18/19?...具体宽度集见脚本。

| 布局 | 宽度/高度覆盖 | 例数 | 编码逐字节 | C99 解码 C++ | C++ 解码 C99 |
|---|---|---:|---:|---:|---:|
| RGB24（QNRG） | 宽 {1,2,3,4,5,7,8,9,15,16,17,31,32,33} × 高 {1,2,3,5} × 4 图案；另 COPY_UP 预算边界宽 16384/16385/16387（row=49152/49155/49161 B） | 227 | 227 | 227 | 227 |
| RGBA32（QNA9 layout0） | 同上；另 4W 预算边界宽 12288/12289/12291 | 227 | 227 | 227 | 227 |
| YUVA420P（QNA9 layout1） | 宽 {1,2,3,4,7,8,9,15,16,17,18,31,32,33} × 高 {1,2,3,5} × 4 图案 | 224 | 224 | 224 | 224 |
| I420（QNY9）flags 0..7 | 宽 {1,2,3,4,5,7,8,9,15,16,17,18,31,33,34,49,63,65,129} × 高 {1,2,3,5} × 图案（`runs` 仅 4 个代表宽高）；每 flag 232 例 | 1,856 | 1,856 | 1,856 | 1,856 |

I420 每 flag 的细分全部 232/232（见 summary.json 的 `synthetic_i420.by_flag`）。短尾余数 1..15 与奇宽/奇高色度网格（cw/ch）在宽度/高度集合内全覆盖；QNY9 的 tag14 截断 Rice、legacy Rice k=6、短尾 GH、UP 短尾、行 COPY、行内 RUN 长段均由 C++ 对拍覆盖。

### 2.2 真实数据（timebox；未做全量见 §4）

| 集合 | 采用样本 | 编码逐字节等于 C++/官方流 | C99 解码 C++ 流=raw | C++ 解码 C99 流=raw |
|---|---|---:|---:|---:|
| RGB24 round8 留出（官方实际流 59 条） | **59/59** | 59/59（SHA-256 亦 59/59） | 59/59 | —（官方流+双向编码一致） |
| RGB24 主集 | 抽 raw 最小的 5/105 条 | 5/5（与 rgb8_cli） | 5/5（C++ 编码流） | — |
| I420 flags=7 | 抽 12/234 条留出（含奇宽/奇高，总流 12,159,358 B） | 12/12（与 yuv9_tool） | 12/12 | 12/12 |
| I420 flags=0..7 | 2 张真实图（`r8photo03` 1024×768、`r8win00` 1282×721）× 8 flags | 16/16 | 16/16 | — |
| RGBA32/YUVA420P | alpha9 round3 15 项（15 项旧重建语料）+ round9 前 6 项（真实新透明，共 21 项 42 条流） | 42/42（与 alpha9 C++） | 42/42 | 42/42 |

行数/往返说明：RGBA32/YUVA420P 的 round3 15 项全部为真实旧透明语料 + round9 真实新透明；alpha9 最终修订（RGBA 短尾 1-bit same + QOI RGBA 码字）已纳入 C99 并重新对拍通过。官方 RGB8 留出流位于 `bin/qoi-next-research/data/round8/actual_rgb8/streams/`，raw 为 `round8/raw/*/{id}_rgb24.raw`；I420 raw 按 id 取自 round6/7/8 raw（`{id}_i420.raw`）；alpha round9 raw 为 `data/round9/alpha/r9a*`。

### 2.3 负向、截断与构造语义（637 个非法输入 + 12 个合法控制流）

- **截断/尾随**：对 4 种容器各取 13×3 梯度小流，所有严格前缀（长度 0..L-1，共 561 例）全部被拒；追加 1/2/3/7 字节全部被拒。
- **头/尾/位翻转**（修复头部 CRC 或尾部 CRC 后仍应被语义层拒绝）：magic、version、layout、flags/未知 flags（QNY9 0x08、0x40；QNRG/QNA9 flags=3）、header_bytes、header_crc、reserved、width/height=0、raw_size、total_bytes、payload_bits±1、payload 翻转、尾 CRC、补零位非零（CRC 重签后仍拒绝）。
- **手写语义负例**：QNRG COPY_UP 出现在首行、RUN 越行、MASK INDEX 引用未初始化槽（RGB24 是 -1 哨兵；RGBA32 的零初始化槽为合法，另作正控制流）；RGB24 中 QOI_OP_RGBA 0xFF 被拒；QNA9 非法 QOI 首字节 0xFD；QNY9 首行 UP、UP 内嵌 tag15、RUN 越行、tag14 转义后 u<4 非规范、短尾首行 UP、行 COPY 标志 0 后缺载荷；QNA9 YUVA 首行 UP；QNA9 YUVA layout 被改成 0。
- **合法正控制流 12/12**：手写 8×1 全黑 10-bit RUN、3×1 raw 尾、QNA9 INDEX slot0/slot63（RGBA 零初始化槽合法）、RGBA 0xFF/QOI RGB 保 alpha、QNY9 行 COPY、短尾 GH 全零 3×1/18×1、tag14 规范 u=4、flags=0 时 tag14 为 legacy Rice k=6、YUVA 行 COPY（含 A 平面）等。
- **out_format 不匹配**：RGB 流按 RGBA/I420 解码、RGBA 按 RGB、YUVA 按 I420、I420 按 RGB，共 5 例全部被拒。
- 解码器对畸形输入不越界写（几何推导的长度/行/块循环均以头字段校验后的 w/h 为界；全部负例无崩溃）。

## 3. 行数预算核算与超支分析（首次核算）

统计脚本：[count_lines.py](count_lines.py)。口径：逐字符去掉 `//` 与 `/* */` 注释（保留字符串字面量），剩余任一非空白字符的行计 1；空行与纯注释行（含块注释续行）不计；`#include`、`#define`、枚举/类型、常量表、宏、声明、校验全部计入；`qnref.c`（CLI）与 tests 不计入预算。以上是“正常格式化”的完整单头实现（不是压缩写法）。

| 分节 | 行数 | 主要内容 |
|---|---:|---|
| shared_core | 135 | 小端读写、CRC-32 表生成/更新、可增长缓冲、LSB-first 写位器（`qn_put/qn_put_zero/qn_bw_finish`）、带位上限的读位器 `qn_get` |
| rgb_rgba | 381 | ZigZag/宽表/打包/槽哈希/note、QNRG+QNA9 layout0 编码（`qn_rgbx_encode` 169）、QOI 像素码字解码（`qn_qoi` 68）、解码（`qn_rgbx_decode` 138）、RUN 器 |
| yuv_qny9_yuva | 382 | GH 计划 `qn_plan` 32、写 GH `qn_gh_put` 22、读 GH `qn_gh_get` 55、零 RUN 9、编码 `qn_yuvx_encode` 130、解码 `qn_yuvx_decode` 133 |
| public_api | 25 | 枚举/描述符/分发 encode/decode |
| **合计** | **923** | 物理 976 行（差额 = 空行+纯注释） |

预算对照：

| 口径 | 预算 | 实际 | 结论 |
|---|---:|---:|---|
| RGB/RGBA：`shared_core + rgb_rgba` | ≤600 | **516** | 通过（余 84） |
| RGB/RGBA 含公共 API 25 行 | ≤600 | **541** | 通过（余 59） |
| 含 YUV（+yuv_qny9_yuva 382）总计 | ≤800 | **923** | **超出 123 行（15.4%）未通过** |

**超支来自哪部分**（相对“约 450 shared / 约 150 RGB / 约 200 YUV”的建议分配，仅作定位，不是硬分项预算）：

1. **YUV 节 382 行** vs 建议 ~200：同时容纳 I420（QNY9）与 YUVA420P（QNA9 layout1）、8 个 flags 组合及 tag14 两种语义（截断 Rice 与 legacy Rice k=6），并各含完整 encode+decode + 边界校验；其中 `qn_gh_get` 55 行和 `qn_yuvx_decode` 133 行为重复度较高的手写分支。
2. **RGB/RGBA 节 381 行**：RGBA32 不是单独加几十行，而是用通用 3/4 通道重写 QNRG，把 alpha 的 QOI RGBA 码字（5B）、零初始化槽语义以及 alpha9 修订后的**逐像素短尾**（1bit same + QOI 码字）全部并入，较纯 RGB 版本增加约 100 行（alpha 尾修改一项约 +44 行）。
3. **shared_core 135 行**：CRC 表运行时生成、位读写、字节读写都按“最小可读”展开；这一项与建议 450 相比反而很省，但合计仍被 YUV 拉过线。
4. 额外 **公共 API 25 行** 与常量/枚举（含在分节）也计入；可选 CLI 129 行、测试约 990 行**未计入**。

**可删减优先级建议**（若要把含 YUV 压回 ≤800；数字为按函数/分支的估算，非实测裁剪后计数）：

- **P0 保留**：final tag set 的 flags=7（短尾 GH + 截断 Rice tag14 + 行 COPY）、RGBA32（alpha9 定稿短尾）、YUVA420P、必要校验、整图 encode/decode；这是当前 alpha/color 需求的交付物。
- **建议先删的兼容面（预计可省 ~60–100 行）**：
  1. 只保留 QNY9 flags=7 的 encode/decode（以及 flags 校验），删除 flags 0..6 / 不完整组合的编码支持与旧 Rice k=6 的 tag14 双语义分支（`flags & TAG14` 两态分支、`qn_plan/qn_gh_put/qn_gh_get` 的 legacy 路径、短尾关闭路径）。这些对本轮“最终标记集”不是必需，但会削弱与历史实验流/消融流对照的互操作性（本轮对拍依赖它们；定稿参考可不要）。
  2. 合并 YUVA 与 I420 的重复尾处理、把 `qn_gh_get` 的 fixed/Rice/truncated 三个 per-sample 赋值段合并成一个 `putSample` 式辅助；删除 `QOI_NEXT_KEEP`/仅 native 的冗余参数与 flags 通用分发（预计再省 ~20–40 行）。
  3. 若还需再省：将 RGBA32 或 YUVA420P 拆为可选编译单元/独立 alpha 头（不进 800 核心），但会与“单头、RGB/RGBA≤600 + YUV≤800”原目标冲突，应作为预算口径重新决策而非隐藏删功能。
- **不建议为了 800 行**：用压缩排版/多语句一行掩盖超支；删除边界校验或 CRC/补零校验（安全保障）；删除 alpha 的直通/透明无损语义（P0 保留项）。

**统一容器（QNC1）另列，不挤入 800 行核心**：按 container9 草案，QNRG/QNY8/QNY9/QNA9 的旧 magic 在统一解码器一律 ERR_LEGACY，迁移只经显式适配器重写头尾并重算 CRC，payload 位流不变。container9 的原型 `qnc_container.hpp` 282 行 + `qnc_legacy.hpp` 135 行 = 417 行（其口径去注释空行；流式状态机 `qnc_stream.hpp` 571 行不计）；对最小 C99 的估计为头尾/CRC/校验约 170–200 行 + 四旧流适配约 100–135 行。**该层不在上述 923 行内**；若并入同一头文件会到约 1,100–1,250 行，因此建议单列为可选容器层预算（与 container9 口径一致），由 lead 决定是否接受 800 行核心的超支/裁剪。当前 C99 单头**未实现 QNC1 读入口/迁移**，这是本轮明确的缺口（见 §4）。

## 4. 缺口、局限与未完成项

- **全覆盖真实集未完成（时间盒）**：最终 timebox 运行只做了 §2.2 的抽样真实集（RGB 留出 59/59 为全量官方实际流；RGB 主集 5/105；I420 12/234 + 2×8 flags；alpha round3 15/15 + round9 6/27）。全量 `rgb8_streams.csv` 105 条主集、I420 234 条（及 yuv9-codec 的 306 条官方流）、alpha round9 其余 21 项未在最终脚本跑完（此前手工探针曾验证过 r8photo03/r8win00 全 flags，不构成全量证据）。因此不宣称“全 164/234/45 项已逐流对账”，只按上表计数。
- **QNC1 统一容器/旧流迁移未实现**于 C99 头（独立容器层由 container9 负责，见 §3）。当前按旧实验 magic QNRG/QNA9/QNY9 直接解析；没有统一 layout/flags 枚举与迁移函数。
- **布局范围有限**：只实现紧排 RGB24/RGBA32、I420、YUVA420P。NV12/NV21/NV12A、I422/I444、YUV packed、BGRA/ARGB 等排列及跨布局转换不在本参考实现内。
- **接口范围**：整图内存接口 + malloc 输出；无流式、无固定工作区/堆零分配核心、无文件读写封装（CLI 在 qnref.c，可选不计）。编码需要整幅输入可读（含上一行）；解码依赖整幅输出缓冲作上一行历史，不能按“只写流式解码器”直接复用；没有增量 CRC/尾部前验证。没有性能/耗时测量。
- **校验粒度**：解码失败仅返回 NULL，不区分错误码；严格按尾部 `payload_bits`/长度匹配的快速路径，没有 C++ 的“以文法定界再区分 truncated/trailing”的兜底路径（但测试中所有截断/尾随均被拒）。YUV/YUVA 解码额外有 256 MiB raw 上限、I420 维度 65536 上限（C++ 一致）；RGBA/QNA9 维度上限 2^24，大尺寸 malloc 失败返回 NULL。
- **alpha 语义/版本**：RGBA32/YUVA420P 使用 alpha9 的 QNA9 v1（不是 QNRG 的 alpha flag）；RGBA32 短尾按 alpha9 最终修订（1bit same + QOI RGBA 码字）。若未来统一容器或 alpha 语法再修订，本头需同步改。
- **数据/构建**：原始数据、流、编译物只在 ignored 的 `bin/qoi-next-research/` 下（匿名 ID）；`results/summary.json` 的 build_dir 记录为 WSL 绝对路径。行数裁剪建议未实际生成裁剪版本（923 为当前完整实现实测）。
- 测试环境为 WSL2 x86-64 gcc 16.2.1；未做跨平台/32 位/大端/ASan/UBSan/模糊测试（C99 代码对无符号转换与位域有意保持明确；大端未验证，按字节序写包按 LE 显式实现）。

## 5. 复跑与对应关系

- 一键：`bash research/qoi-next/c99ref/run_all.sh`（完整 profile，真实集全量，较慢）或 `QN_C99REF_TIMEBOX=1 bash research/qoi-next/c99ref/run_all.sh`（本轮最终数字，约 2.5 分钟）。
- 单独计数：`python3 research/qoi-next/c99ref/count_lines.py --functions`；输出已存 [results/line_count.txt](results/line_count.txt)。
- 参考源：round8 [rgb8/FORMAT.md](../rgb8/FORMAT.md)、round9 [yuv9/FORMAT.md](../yuv9/FORMAT.md)、alpha9 [alpha9/FORMAT.md](../alpha9/FORMAT.md)。本实现与三者最终文字/代码逐字节对拍；yuv9 FORMAT 口径（magic QNY9、version 2、flags bit0/1/2、UP 5bit、短尾 GH、tag14 非规范 u<4 拒绝、行 COPY）与 alpha9 FORMAT 最终修订均已纳入。
- 任务归属：task-47（c99ref）。未修改任何其他 codec 目录；未 git add/commit/stage。