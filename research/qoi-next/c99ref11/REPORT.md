# QOI Next 第十一轮：正式 C99 核心（c99ref11）— RGBA 第二表 0x24 与 YUVA ROWRUN+gap8 0x15

对应共享任务 **task-60**、timeline tree=tree-63731d7c648bbd7a，基线用户提交 `17a3a38`。本任务只写 `research/qoi-next/c99ref11/` 与 ignored 的 `bin/qoi-next-research/build-c99ref11/`；未修改 `c99ref10`、旧研究目录、其他 agent scope；未执行 `git add/commit/stage`。原始 raw、实际码流、编译物、临时文件均在 ignored build 目录；报告只用匿名 ID。旧 45 与第十轮 74 均为设计集，不是新留出。

## 0. 结论摘要

- **交付正式 C99 单头 [qoi_next.h](qoi_next.h)**：唯一容器 QNC2，仅接受最终四个 layoutflags：`0x00` RGB24、`0x01` I420（flags7 原义）、`0x24` RGBA32 第二表 b=8（64 槽原表 + 256 槽第二表 + 12-bit INDEX2）、`0x15` YUVA420P（ROW RUN 行包络 + 四平面 gap8）。旧 `0x04/0x05/0x0D` 以及候选 `0x1C/0x2C` 在正式核心中一律 `ERR_FLAGS`；历史语义由旧目录/旧工具保留，不要求正式 C99 兼容。
- **行数 873 计行 / 923 物理行，超 800 预算 73 行（余量 −73）**。没有删必要校验、没有压排版/多语句塞行。分节见 §3。873 **不含**固定历史/原位行编解码 API：该接口**未集成、未计入、未实测于正式 C99**，不得说已满足。
- C99 严格编译零告警：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror qnref.c -o .../qnref`。
- **最终 summary `failures=0`**（[results/summary.json](results/summary.json)）：
  - 合成 470/470：回环通过且与只读参考逐字节/逐载荷相等（RGB 118、RGBA 118、I420 118、YUVA 116）。
  - **RGBA 最终 0x24 实际 119/119**：C99 编码流与 rgba11 实际流逐字节相等、C99 解码=raw、rgba11 解码 C99 流=raw；总计 **38,428,022 B**。
  - **YUVA 最终 0x15 实际 119/119**：同三向通过，实际流 SHA/raw SHA 全匹配；总计 **21,851,087 B**，其中实际流 gap8 块 454,439（UP 273,172 / LEFT 181,267；full 452,065 / tail 2,374）。
  - 旧 RGB 回归（抽样）5/5、旧 I420 flags7 主表分层样本 31/31、round9 新视频 14/14 全部通过；未跑未抽样的长全量。
  - 负向/边界：139/139 严格截断前缀被拒；旧 magic→LEGACY 7/7；非最终 flags 252/252→FLAGS；ULEB 10、CRC 5、trailing 10、padding 19、out_format 4、手工构造正例 9 个通过、负例 30 个被拒（含 INDEX2 未命中/错 bucket 2 与非法字面量 14）、header API 15/15。

## 1. 交付物与复跑

| 路径 | 内容 |
|---|---|
| [qoi_next.h](qoi_next.h) | 正式 C99 单头参考核心；**873 计行 / 923 物理** |
| [qnref.c](qnref.c) | 可选整图 CLI（不计核心预算，117 计行 / 120 物理） |
| [FORMAT.md](FORMAT.md) | 最终 QNC2 外壳、四布局、RGBA INDEX2、YUVA gap8、校验/错误语义 |
| [count_lines.py](count_lines.py) | 去注释/空行计行、模块/函数分解 |
| [tests/run_tests.py](tests/run_tests.py) | 合成、实际流、旧格式回归、负向/构造测试与 summary 生成 |
| [tools/rewrap.py](tools/rewrap.py) | 工具层旧流重封（只改外层 QNC2；不计核心） |
| [tools/make_variants.py](tools/make_variants.py) | 可选的 b6/b10 工具层适配头生成器（仅写入 ignored build，不是正式核心；最终未完成 b6/b10 全量，见 §5） |
| [run_all.sh](run_all.sh) | 构建严格 C99 CLI、只读参考工具并运行默认最终验证 |
| [results/summary.json](results/summary.json) | 最终机器可读结果（`failures=0`，含模块计行分解） |
| [results/line_count.txt](results/line_count.txt) | 最终计行/模块/函数输出 |
| [results/rgba11_actual.csv](results/rgba11_actual.csv) / [results/yuva11_actual.csv](results/yuva11_actual.csv) | 最终 RGBA 0x24 / YUVA 0x15 逐项匿名 ID、几何、字节、SHA、三向判定 |
| [results/rgb8_holdout.csv](results/rgb8_holdout.csv) / [results/i420_actual.csv](results/i420_actual.csv) / [results/i420_newvideo.csv](results/i420_newvideo.csv) | 旧 RGB/I420 回归逐项对照 |
| [results/test_stdout.txt](results/test_stdout.txt) | 必需非实际流段（合成、旧回归、负向等）的 stdout（实际流段见 summary.json 与两个 actual CSV） |

复跑（WSL）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/c99ref11/run_all.sh
```

`run_all.sh` 默认 `QN_RGB_SAMPLE=5`（59 条中最小的 5 条）与 `QN_I420_STRIDE=10`（306 条每 10 条取 1，共 31 条）；设 `QN_RGB_SAMPLE=0 QN_I420_STRIDE=0` 可跑未抽样的长全量（本轮没有跑完未抽样全量）。运行实际 RGBA/YUVA 对照需 rgba11/yuva11 的 ignored 流仍在 `bin/qoi-next-research/build-rgba11/streams/{b6,b8,b10}` 与 `bin/qoi-next-research/build-yuva11/streams/`。本次两段运行：实际流段先跑并落盘，WSL 恢复后跑其余段；两段使用同一最终 873 行头，均 `failures=0`，合并记录见 summary.json 的 `merge_note`。

## 2. 正式核心实现（最终语义见 FORMAT.md）

### 2.1 QNC2 容器（不变外壳）

`QNC2`(4B) + layoutflags(1B) + 最短 ULEB128 w/h(各 1..3B) + LSB-first payload + CRC32/ISO-HDLC 4B 小端（覆盖 `[0,total−4)`）。宽高 1..65536；raw 字节 u64 推导且 ≤0xFFFFFFFF；解码顺序 magic→flags→ULEB/尺寸→payload 语法→长度（少=TRUNCATED，多=TRAILING）→末字节未用高位零（PADDING）→CRC→成功。头长 7..11B，尾 4B。旧 magic 7 种→LEGACY，未知→MAGIC。

### 2.2 RGBA32：0x24（RGBA10 + 第二表 b=8）

- 原 `color[64]`、`hint[64]`、`prev` 与 17-bit REF17、8-bit INDEX、DIFF、LUMA、RGB/RGBA literal 语义全部保留。
- 新增零初始化 `tab2[256]`；`bucket(v) = (uint32)(v * 2654435761u) >> 24`，v=完整 `R<<24|G<<16|B<<8|A`。
- INDEX2：首 8 bit=`0xE0 | (idx & 15)`，随后 4 bit=`idx>>4`，总 **12 bit**；仅在 v!=prev 且旧最佳价严格 >12 时选（旧 INDEX8/DIFF8 优先；REF17/LUMA16/RGB32/RGBA40 可被替代；并列不用）。查找先于写入。
- 编码器每遇 v!=prev 的像素（含 GW8/COPY_UP 扫描、MASK、短尾、旧 INDEX/REF17）统一提交 `color/hint/tab2/prev`；解码器对所有模式按重建像素维护 `color/tab2/prev`：普通像素 v!=prev 时写 color/tab2/prev；显式旧码字/REF17 仍无条件 color/prev，tab2 仅 v!=旧 prev 时写；RUN 与 v==prev 不改。
- INDEX2 解码读满 12 bit 后取 `v=tab2[idx]`，校验 `idx == (uint32)(v*2654435761u)>>24`，否则 `ERR_GRAMMAR`；因此零初始化槽 0 命中 v=0（bucket(0)=0）合法，未写非 0 槽非法。`0xF0..0xFD` 仍非法→`ERR_GRAMMAR`；`0xFE/0xFF` 原义。

### 2.3 YUVA420P：0x15（ROW RUN + gap8）

- 0x15=LAYOUT1|ALPHA|SYNTAX2，四平面固定 Y→U→V→A；Y/A 为 W×H、U/V 为 ceil(W/2)×ceil(H/2)，直通 alpha。
- 行包络与 0x0D ROWRUN 相同：`0`=CODED_ROW；`10`+gamma(n)=REPEAT_RUN（仅 y>0）；`11`+8bit v+gamma(n)=CONST_RUN。gamma(n)：k=floor(log2 n) 个 0 后接 n 的 k+1 位 MSB-first，总 2k+1；跨平面重置；解码 k>16→`ERR_RUN`，n 越剩余行→`ERR_RUN`，y=0 REPEAT→`ERR_PREFIX`。编码策略保留原优先级：整行常量→CONST、否则 y>0 且整行等上行→REPEAT，否则 CODED_ROW，相邻同 kind/同值合并。
- CODED_ROW 内原 flags7 完整块/短尾/zero-RUN/RUN token/GH/Rice tag8..13/tag14 截断 Rice/LEFT/UP 全部保留；**仅 0x15** 增加 gap8 候选：块前缀 `tag15(1111) + ext1 + inner15(1111) + pred`，合计 **10 bit**；pred 0=LEFT、1=UP（y=0 也写 pred，1→`ERR_PREFIX`）。先识别 gap8 再做旧首行 UP 检查。
- gap8 body：n=16 完整块或 n=1..15 短尾；按 pred 计算 `u[i]=zigzag((int8)(sample-pred))`；从左向右每个零残差段 g 写 gamma(g+1)，若未到块末尾再写一个 8-bit 非零 u；末尾零段用 gamma(g+1) 结束，末尾非零无结束符。解码 `g−1 > 剩余`→`ERR_RUN`；gamma 后的 8-bit u==0→`ERR_GRAMMAR`；位不足→`ERR_TRUNCATED`。零残差样本必须实际写回预测值：LEFT 写上一重建样本（块首 x=0 为 0），UP 写上行同列。
- 编码选择：完整 16 样本全零 LEFT 块仍走原 zero-RUN（不比较 gap8）；其余（含短尾）原 GH/Rice/tag14/旧 UP 候选全不变，计算 `H_old=min(H_LEFT, y>0?5+H_UP_legacy:∞)` 与 `G=10+min(gap8_LEFT,gap8_UP)`；仅 `G < H_old` 才选 gap8；gap8 内 LEFT≤UP 取 LEFT。非最短合法表示解码接受（不强制最小码长）。

### 2.4 I420：0x01（flags7 原义不变）

I420 与 YUVA 共用 Y/U/V 平面遍历、行/块解码与 GH/Rice 代码，但 **I420 只有 flags7 baseline**：y>0 行首 1-bit COPY_ROW、无 ROW RUN 行包络、**无 gap8**（块内 tag15/ext1/inner15 在 I420 仍为 `ERR_GRAMMAR`，旧头行 UP 规则不变）。本轮修复时曾误把 gap8 放到共享块路径、误删 baseline 分支，均在实际参考对拍中暴露并修正；最终合成 I420 118/118 及实际回归全等。

### 2.5 公开 API 与 CLI

- `qoi_next_parse_header`：只解头；`h->format` 为原生格式，`h->flags=QOI_NEXT_ROW_RUN(1)` 仅对 0x15，否则 0。
- `qoi_next_encode(pixels,d,out,size)`：`d->format∈{0..3}`；RGB→0x00，RGBA→0x24，I420→0x01，YUVA420P→0x15。**YUVA 必须 `d->flags=QOI_NEXT_ROW_RUN`**，其它格式必须 flags=0，否则 `ERR_FLAGS`；旧 0x05 baseline 已无编码入口。输出 malloc 的完整 QNC2。
- `qoi_next_decode(stream,size,d,out_format,out)`：`out_format=KEEP` 或流原生格式（否则 `ERR_ARG`）；全部语法/长度/补零/CRC 通过后才给出 malloc raw；失败释放输出，`*d` 清零、`*out=0`。
- 状态码同 c99ref10：`OK=0, ERR_ARG=1, ERR_MAGIC=2, ERR_LEGACY=3, ERR_FLAGS=4, ERR_UNSUPPORTED=5, ERR_GRAMMAR=6, ERR_LIMIT=7, ERR_DIMENSIONS=8, ERR_TRUNCATED=9, ERR_TRAILING=10, ERR_PADDING=11, ERR_CRC=12, ERR_BITS=13, ERR_PREFIX=14, ERR_RUN=15, ERR_CAPACITY=16`。
- 可选 CLI `qnref encode <fmt> <w> <h> <raw-in> <stream-out>`：`fmt∈rgb|rgba|i420|yuva|yuvar`（`yuva`/`yuvar` 均最终 0x15 且自动 flags=1）；`decode <stream> <raw-out> [fmt]`；`roundtrip`；`header`。失败退出 4，stderr `encode status=N`/`decode status=N`。

## 3. 行数（诚实口径与更正）

口径同前：逐字符去 `//` 与 `/* */` 注释（保留字符串/字面量），剩余任一非空白字符的物理行计 1；空行/纯注释不计；`#include`、宏、声明、常量表与所有校验均计。**没有压排版、没有删必要校验、没有把正式语法/校验移到工具层**。

| 模块（源文件标记切分） | 基线 795 | 最终 873 | 归因 |
|---|---:|---:|---|
| api_declarations | 29 | 29 | — |
| bit_crc_buffers | 85 | 85 | — |
| color_rgb_rgba | 303 | 320 | **RGBA 第二表/INDEX2 含 bucket 校验 +17** |
| planar_flags7_rowrun | 246 | 308 | **gap8 + 0x15 门控 +62**（含 I420 保持原 flags7 的门控形参/判断） |
| qnc2_container_api | 132 | 131 | **减法 −1**（只删 `if (d->flags==ROW_RUN) lf=0x0D` 覆写行；YUVA 0x05 入口经映射/encode 条件退出，但共享 I420 baseline 分支必须保留，不能算节省） |
| **合计** | **795** | **873** | −1 +17 +62 = +78；物理 837→923；超 800 预算 **73** 行 |

- **实际测量**：基线 795/837；修正后的减法快照（ignored `build-c99ref11/qoi_sub/`，从 c99ref10 只改减法项）**794/836**；最终 **873/923**。第二表 +17 与 gap8 +62 来自最终逐模块计行差（RGBA 只改 color 模块、gap8 只改 planar 模块；`811` 为 794+17 的模块归因中间值，不是另行编译的交付物）。
- **更正记录**：首轮减法误删 I420 仍需的 baseline 分支得到 779、首版 gap8 未门控 I420 得到 848/857——这些中间数**作废，不是合法节省/最终计行**。恢复 I420 分支并严格门控 0x15 后最终 873。曾经为省行删共享分支/或让 I420 使用 gap8 都会改变 I420 语义，已被合成 I420 参考对拍与负向构造暴露并修正。
- 可选 CLI `qnref.c` 117/120 行，不计核心。测试脚本、计行、迁移/变体工具、只读参考工具不计核心。**固定历史/原位行接口未集成，故 0 行进入 873；若未来集成必定进一步增加行数，不能把本 873 说成已满足固定历史预算。**

## 4. 实测验证（实际与估算严格分开）

### 4.1 合成与参考对拍（`synthetic`，实际运行）

| 格式 | 例数（含奇宽/奇高/短尾/行复制/常量/随机/小调色板/平滑及 hist 边界 12288/12289、16384/16385、65536） | 回环 | 与参考 |
|---|---:|---:|---|
| RGB24 | 118 | 118/118 | 118/118 载荷逐字节相等 vs rgb8_cli（QNRG 旧封装） |
| RGBA32 0x24 | 118 | 118/118 | 118/118 完整 QNC2 流逐字节相等 vs rgba11_tool_ref b8 |
| I420 0x01 | 118 | 118/118 | 118/118 载荷逐字节相等 vs yuv9_tool flags7（QNY9 旧封装） |
| YUVA 0x15 | 116 | 116/116 | 116/116 完整 QNC2 流逐字节相等 vs yuva11_tool_ref gap8 |
| **合计** | **470** | **470/470** | **470/470**；合成流总计 551,514 B |

参考统计（由只读参考编码器输出，用于证明合成覆盖到哪些机制；**不是 C99 性能/压缩率结论**）：RGBA 118 例中 `qoi_index2=29,271`、`qoi_ref17=111`、`qoi_index=574`、`qoi_rgba=1,309`、`gw8_groups=2,772`、`mask_groups=3,741`、`copy_up_groups=1,702`、`run_groups=6,539`；YUVA 116 例中 gap8 块=0（一般合成模式未触发 gap8，故另加下面 focused 用例与实际流）。

- `rgba_palette` 附加：6 个 256 色/重复行/RGBA 调色板用例，C99 完整流与 rgba11_tool_ref b8 **6/6 逐字节相等**，回环 6/6；参考统计 `qoi_index2=2,015`、`qoi_index=1,495`、`mask_groups=709`、`gw8_groups=178`，证明第二表在多模式/GW8/MASK 下被实际使用。
- `gap8_extras` 附加：10 个稀疏大残差对抗用例（32×3..512×3/128×16）C99 与 yuva11_tool_ref gap8 **10/10 逐字节相等**，回环 10/10；参考统计 gap8 块=840（full 832/ tail 8，LEFT 438/UP 402，非零样本 1,454），证明 gap8 编码选择（含 UP/LEFT/短尾）实际发生。

### 4.2 新 RGBA 最终 0x24 全量实际流（119/119）

实际流来自 `bin/qoi-next-research/build-rgba11/streams/b8/<id>.qnc2`（rgba11 只读产物）；raw 旧 45 取 `alpha9/items_alpha9.tsv` 的 rgba32 列，新 74 取 `build-round10-newdata/raw/<id>/rgba32.raw`。

| 指标 | 结果 |
|---|---:|
| 流数/测试数 | 119 / 119 |
| C99 编码逐字节相等 rgba11 实际流 | **119/119** |
| C99 解码实际流=raw | **119/119** |
| rgba11_tool_ref 解码 C99 流=raw | **119/119** |
| 总字节 | **38,428,022 B**（与 rgba11 报告一致；实际值，不是 rate 估算） |
| 实际流使用的机制统计（rgba11 CSV/同一逐字节相等码流） | payload_bits 307,412,083；INDEX2 1,158,197 次；REF17 118,547；INDEX 4,727,484；RGBA literal 253,409；GW8 1,754,610 组；MASK 2,457,363 组；RUN 4,940,632 |

逐项 ID/几何/字节/SHA/三向判定见 [results/rgba11_actual.csv](results/rgba11_actual.csv)。旧 45 与新 74 都是设计集，不是新留出；这里只声明在全部现有实际设计流上的逐字节一致性，不声明泛化或新留出胜率。

### 4.3 新 YUVA 最终 0x15 全量实际流（119/119）

实际流来自 `bin/qoi-next-research/build-yuva11/streams/<id>.qnc2` 与 `research/qoi-next/yuva11/results/comparison.csv`；同 raw 映射。

| 指标 | 结果 |
|---|---:|
| 流数/测试数 | 119 / 119 |
| C99 编码逐字节相等 yuva11 实际流 | **119/119** |
| C99 解码实际流=raw | **119/119** |
| yuva11_tool_ref 解码 C99 流=raw | **119/119** |
| 实际流 SHA / raw SHA 与 yuva11 CSV 匹配 | **119/119 / 119/119** |
| 总字节 | **21,851,087 B**（实际值；与 yuva11 报告/rate all_gap8 一致） |
| 实际 gap8 覆盖（yuva11 CSV，逐字节相同码流） | gap8 blocks **454,439**（full 452,065 / tail 2,374；LEFT 181,267 / UP 273,172；非零样本 1,822,857） |

逐项见 [results/yuva11_actual.csv](results/yuva11_actual.csv)。**实际 gap8 UP/LEFT 均有大量使用**，不是仅合成小数覆盖；总字节数与旧方案比较属其他任务范围，本报告只记录 C99 实际编码等于实现者实际码流。

### 4.4 旧 RGB/I420 回归保留（实际运行）

| 段 | 范围 | 结果 | 字节（旧流→QNC2 重封，仅容器差） |
|---|---|---|---:|
| RGB24 0x00 | `QN_RGB_SAMPLE=5`：59 条中取 raw 最小 5 条（**抽样，不是全量**） | decode=raw 5/5、C99 编码=旧载荷 QNC2 重封 5/5、旧 RGB8 解码 C99 载荷 5/5、旧 CSV SHA/位/bits 5/5 | 4,480,297 → 4,480,202 B（payload_bits 35,841,079） |
| I420 0x01 主表 | `QN_I420_STRIDE=10`：306 条每 10 取 1，**31/306 抽样** | C99 编码=旧 yuv9 flags7 载荷 QNC2 重封 31/31、C99 解码 31/31、旧 YUV9 解码 C99 载荷 31/31、CSV 期望字节 31/31 | 63,773,451 → 63,772,862 B（payload_bits 510,179,549） |
| round9 新视频 I420 | 14/14（该表全量） | 同上全部 14/14 | 18,207,831 → 18,207,565 B（payload_bits 145,659,020） |

这些回归只改 QNC2 外壳（payload 与旧 flags7/RGB8 载荷逐字节相等），QNC2 头 7..11B+尾4B 相对旧 32B 封装节省；**不是本轮新的压缩收益**。未跑未抽样全量 RGB 59 或 I420 306，不能把抽样结果说成全量。

### 4.5 负向/边界/构造（实际运行，全部通过）

- 严格截断：5 条有效流（rgb 3×2、rgba 8×2、i420 3×2、yuva 2×3、yuva 257×3）所有前缀 cut=0..len−1 共 **139/139 非 OK**。
- 旧 magic：QNC1/QNRG/QNRY/QNY8/QNY9/QNA9/QNXT → `ERR_LEGACY` **7/7**；未知 XXXX→MAGIC；短/空→TRUNCATED。
- layoutflags：枚举 0x00..0xFF 共 256；仅 QOI_NEXT_KEEP 外 4 个允许值 `{0x00,0x24,0x01,0x15}` 头解析 OK 且 format/flags 正确（4/4），其余 **252/252 →ERR_FLAGS**；其中显式验证 `0x04/0x05/0x0D/0x1C/0x2C`→ERR_FLAGS（旧 0x04/0x05/0x0D 语义不再由正式核心解释；0x1C/0x2C 非最终配置亦不收）。
- ULEB/头：非最短 2 例→GRAMMAR，w/h=0 两例→DIMENSIONS，w>65536→LIMIT，4 字节 varint→LIMIT，截断 varint→TRUNCATED，未终止 3 字节 varint→LIMIT，RGBA/YUVA raw>4GiB 两例→LIMIT，共 10；头长 6 个边界 1/127/128/255/65536 全部匹配预期（7/7/8/9/9/11 B）。
- CRC：5 条有效流末字节翻转→CRC（5/5）；尾随额外 `0x00`/`0xFF` 各 5→TRAILING（10/10）；末 payload 字节未用高位逐位翻转并重算 CRC，被识别为 PADDING **19 次**（其余高位为实际使用位，翻转后仍可合法解析/或走其它语法错误，不谎称全部 padding；baseline 同口径）。
- out_format 不匹配 4 例→ARG；header API 自有流与尺寸解析 15/15。
- 手工构造正例 9 个均通过：RGBA ref17 零槽→(0,0,0,0x80)；RGBA INDEX2 零初始化槽 0→(0,0,0,0)；RGBA 字面量写入后下一行 INDEX2 同 bucket 命中→重复 v；I420 全零 flags7；0x15 四个 CONST_RUN；0x15 coded-zero+REPEAT_RUN；gap8 LEFT 1×1 正例；gap8 LEFT 尾零重建；gap8 UP 零残差复制上一行不同值（4×2 四平面）。
- 手工负例 30 个均被拒：I420 首行 UP→PREFIX、tag14 u<4→GRAMMAR、I420 内层 tag15/gap8 扩展→GRAMMAR（I420 不得接受 gap8）；RGBA RUN 超行→RUN、首行 COPY_UP→PREFIX、INDEX2 未写非零槽→GRAMMAR、INDEX2 已占错 bucket→GRAMMAR、0xF0..0xFD 共 14 个→GRAMMAR；0x15 REPEAT y0→PREFIX、CONST 越行→RUN、gamma k>16→RUN；gap8 首行 pred1→PREFIX、零段跨块→RUN、u==0→GRAMMAR、gap8 gamma k>16→RUN、0x15 内旧 UP 首行→PREFIX、ext0 RUN 短尾→RUN 等。

### 4.6 最终 summary

`results/summary.json`：`failures=0`、`failure_detail=[]`；`synthetic.cases=470`、`roundtrip_ok=470`、`ref_payload_equal=470`；`real_rgba_b8`：tested/encode_equal/decode_ok/ref_decode_c99_ok 均 119；`real_yuva`：tested/encode_equal/decode_ok/ref_decode_c99_ok/sha_ok/raw_sha_ok 均 119；`real_rgb` 5/5；`real_i420` 31/31；`real_video` 14/14；`rgba_palette` 6/6；`gap8_extras` 10/10；`negative` 全数通过。

## 5. 可选 b6/b10 与固定历史 API（不冒充已完成）

- **b6/b10 非正式核心范围**：按 lead 指示正式仅 0x24/0x15；`0x1C/0x2C` 正式核心拒绝。为可能的额外对照，工具层写了 `tools/make_variants.py`，把常量 b/shift/hi-bit/flag 代入 ignored build 副本并编出 `qnref_b6`/`qnref_b10`（严格编译通过）；但长测在 b10 大图处耗时过长，按 lead 紧急要求终止（未完成全量、也没有可交付的汇总结果）。**本报告/final summary 不包含 b6/b10 全量结果，也不从这些变体给正式核心做任何行数/正确性结论。**
- **固定历史/原位行接口未集成**：正式 C99 仍是整图接口（整块输入、malloc 输出），没有流式 `feed/finish`、没有显式固定历史/原位行 API、没有零堆模式。按与 prefix11 协调：其交付为 **C++17 原型** `DeferredRowEncoder::begin/push_row/finish`（仅 encoder，固定历史重建变体与 ≤4,608B staged 前缀变体；未实现/验证固定历史 decoder；`prefix11_codec.hpp` 整体 633 非空非注释 C++ 行，其中新增 deferred 逻辑 407 行；ROW RUN-only 两变体≈290、仅 staged≈244、仅 hist≈164 行，均为 C++ 口径，需重新用 C99 实现/计行，不能 1:1 套用）。本轮不在正式头集成（C++ 原型不能直接进 C99；完整集成约≥164~290 C++ 行且当前已超 800 73 行；lead 要求收尾不再扩功能）。因此：**固定历史接口净增行数未计入 873，集成状态=未集成，未在正式 C99 实测；不得将 prefix11 的测试/内存结果当作正式 C99 的结果。** 若需完整能力，需后续轮次按 C99 重算并另立预算。

## 6. 限制与声明边界

- 只对现有设计集（旧 45 + 第十轮 74；以及旧 RGB/I420 回归集）做了实际流逐字节验证；旧 45 与新 74 是此前用于方案选择的设计集，**不是新留出**，不能据此声称泛化/留出胜率。
- 没有写性能、SIMD、CUDA 结论；没有做吞吐/内存实测（除只读 prefix11 报告的其 C++ 原型结果，且明确未集成到本 C99 核心，不能当作本核心实测）。
- RGB 5/59、I420 31/306 为时间预算抽样（非全量），round9 新视频 14/14；合成 470 例为完整运行。
- 本报告的“实际”只指上述已运行并落盘的实际流/实际回环/实际字节数；“估算/复用”只出现在引用 rate/队友 C++ 结果的说明中，未混入本 C99 实测指标。
