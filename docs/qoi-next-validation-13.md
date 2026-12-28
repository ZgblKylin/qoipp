# QOI Next 第十三轮验证：规范/flags修复、799行短RUN策略与标量性能基线

本轮按 `review-rate12` 将 **798 行 C99 参考确定为当前四布局正式基线**、稳定 QNC2 外壳、保持 Alpha 载荷为候选；只做规范与入口修复、799 行短 RUN 策略验证、标量性能测量和工程可行性评估，**不新增解码操作码、不引入新的压缩机制、不投入架构专用优化**。SIMD/CUDA 与产品替换继续暂缓。性能计时只由 perf13 执行并由 verify13 审计；其余工作流不自行宣称速度结论。

子报告：[规范 qnc2-spec12](../research/qoi-next/qnc2-spec12/REPORT.md) · [stream13](../research/qoi-next/stream13/REPORT.md) · [copy799](../research/qoi-next/copy799/REPORT.md) · [perf13](../research/qoi-next/perf13/REPORT.md) · [round13-newdata](../research/qoi-next/round13-newdata/REPORT.md) · [geom13](../research/qoi-next/geom13/REPORT.md) · [round13-verify](../research/qoi-next/round13-verify/REPORT.md)

## 0. 结论摘要

- **两页规范修复完成并在成品 PDF/渲染层验证**：吸收 `review-rate12/spec.patch`；Markdown、打印 HTML、构建器与用户审阅版逐字节同哈希，重建 PDF 为 **A4 两页、758,662 B、SHA-256 `5833859e…6bec`**（与审阅版仅 Chrome 时间戳不同，全文文本与逐页渲染相同）。Rice `u=(q<<k)|low` 与越界、REF17 槽高位/RGB/A、INDEX2 索引高位/查表/bucket 保留在成品中；头长 `L` 与高度分开、RUN 组末 `left`、完整最小流、构建器公式完整性负向检查均已落地。
- **正式 stream 入口 flags 分类统一**：`StreamDecoder` 256 枚举差异 4→0：`0x01/0x15` 解析，`0x00/0x24`→`ERR_UNSUPPORTED`，其余 252（含旧 `0x04/0x05/0x0D`）→`ERR_FLAGS`；`RowEncoder::plan/begin` OK 集合仅 `{0x01,0x15}`（其余 `ERR_ARG`，按 review patch 口径）。旧对照格式只在独立编译的 `QNC2_STREAM13_CONTROLS` 二进制；对照单测 2,594/0、正式单测 5,157/0。
- **P1 RGB/RGBA 流式原型与 I420 全量完成**：新增独立 `RgbRowEncoder/RgbStreamDecoder` 入口，不改变 P0 正式平面入口分类；RGB59/RGBA119/RGBA25/RGBA4/YUVA119/I420320（全 9 chunk×2 模式+负向/容量）实际全过（7,363/0），编码流逐字节等于 c99ref12；真实原型不集成正式 C99/C++库或规范，性能见 perf13。
- **799 行短 RUN→COPY_UP 策略通过正确性/兼容/预算**：只改编码选择与等价 flags 查找，**不改解码器、无新操作码**；148 项（旧144+新4）原 798 解码全部回 raw。旧144：38,929,148→**38,796,880 B，省 132,268 B**，137 小/7 平/0 大，对 QOI strict 胜率 **143/144**（r11a10 +37 B、r11a23 −11 B）；新4单列再省 995 B（106/127/410/352，4/0/0）。预算 **799/800 计行**、严格 C99 零告警。
- **标量性能基线建立（只测不优化）**：最终静默窗口 24 runs / 1,304 原始样本，pin CPU6，`-O2` 标量。798 无跨布局普遍回退；唯一需复核的潜在回退是 RGB24 编码（873 中位 91.91 vs 798 81.84 MB/s，配对 873/798=1.1223，CI 0.986–1.166，8/12 轮 873 快，约 10% 差异不能证实也不能排除）。gap8 估长单独使 YUVA 编码吞吐 −12.0%，完整 0x15 相对无估长 0x0D −17.5%；第二表/INDEX2/REF17 在本轮精度下未检出可分辨额外编码成本；copy799 省 0.3398% 字节，整策略配对中位 −2.4% 吞吐但 CI 触及 1，额外上一行比较探针无可测代价。798 标量约为 QOI 的 3.3–4.6×、QOY 的 2.2–9.2×、LZ4 Fast 的 8.5–51.7×更慢（按同 raw 字节吞吐；格式/分配口径不同）。
- **新增 Alpha 素材 1 项角色图集、几何预算评估完成**：新 Qt 原创卡通熊多姿势图集 `BearSheet.png`（1024×2048，`character_sheet`，不计单幅全身立绘）RGBA **287,187→245,266 B（胜，−14.5971%）**，YUVA **228,958→262,061 B（负，+14.4581%）**；单幅立绘、自然人物/场景、一般透明材质贴图仍为 0。4:2:2/4:4:4 原型在 800 行内可容纳但自然写法 803 超 3 行，压缩写法 799 仅余 1 行；本轮不扩预算、不冻结新布局或 Alpha。

## 1. P0：QNC2 两页规范修正与成品验证

用户指出 Markdown 表格中未转义的 `|` 被当列分隔符，导致打印 HTML/PDF 丢失三处公式；原稿 PDF SHA `e6168931…a16a` 实测在 Rice/REF17/INDEX2 三行分别截断于 `u=(q<<k)`、`slot=(b0&31)`、`idx=(b0&15)`。本轮把修正补丁合入正式 [QNC2-spec.md](../research/qoi-next/qnc2-spec12/QNC2-spec.md) 并重建产物：

| 项目 | 结果 |
|---|---|
| 成品文件 | [QNC2-spec.pdf](../research/qoi-next/qnc2-spec12/QNC2-spec.pdf) 758,662 B，SHA-256 `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec`；[QNC2-spec.print.html](../research/qoi-next/qnc2-spec12/QNC2-spec.print.html) 34,757 B；MD 24,962 B |
| 与审阅版一致性 | MD/HTML/builder 与审阅版逐字节同哈希（MD `fc2eb268…bf54`、HTML `be2a5fa7…46b0`、builder `43388c47…211e`）；重建 PDF 仅时间戳不同，`pdftotext -layout` 全文 15,610 字符与审阅版相同、PyMuPDF 两页文本相同、150 dpi 渲染两页 PNG 与审阅版逐字节相同 |
| 页面与公式 | **A4 两页**（594.96×841.92 pt；/Pages /Count、pypdf、PyMuPDF 三路一致）；成品 PDF 确有 Rice `u=(q<<k)|low`、`u>255→ERR_BITS`；REF17 `slot=(b0&31)|(hi<<5)`、`v=(color[slot].RGB, A)`；INDEX2 `idx=(b0&15)|(hi<<4)`、`v=tab2[idx]`、`idx==bucket(v)` 否则 `ERR_GRAMMAR`、未写非 0 槽被拒 |
| 其他修订 | 头长 `L=5+len(LEB W)+len(LEB H)` 与图像高 `H` 分开；RUN 段说明组末 `left` 照常更新；§6 新增完整最小流 `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E`；WORKED_EXAMPLES 表头竖线转义、头长记号 `L` 同步 |
| 构建器/自验 | `build_print.py` 对原稿触发 `Broken table code span`、修订版通过；`check_examples.py` 7 向量+负向/边界通过；`crosscheck_ref.py` 392 随机小流+5 捷径全过；verify13 独立复核：Markdown 198/198 行内代码片段均可从 PDF 文本找到、LibreOffice 独立逐页渲染无缺字/截断；原版 798 解 examples 7/7，自写规范 RGB/RGBA 解码器通过 5 样例+15 条实际 RGBA 流 |

**说明**：规范标题沿审阅版仍为“第十二轮收口草案”以保持用户审阅产物逐字节同哈希，不改变所载规则；如需改称第十三轮须重排并复核两页。正式规范本轮仍保持 **798 编码器规则**（§3.4 未改动）；copy799 的 §3.4 扩展仅为 [草案](../research/qoi-next/copy799/QNC2-spec-3.4-copy799.md)+[补丁](../research/qoi-next/copy799/spec_3_4_copy799.patch)，未写入两页正式规范，待是否采纳 copy799 决定。另将 [c99ref12/FORMAT.md](../research/qoi-next/c99ref12/FORMAT.md) 首行标题与 §7 行数由遗留的 c99ref11/873 同步为 798 计行/852 物理行；头文件未改。

## 2. P0 flags 修复与 P1 RGB/RGBA 流式、I420 全量

stream13 从 stream12 只读派生并吸收 `review-rate12/stream.patch`；旧 `0x05/0x0D` 对照解析只由独立编译宏 `QNC2_STREAM13_CONTROLS` 启用，禁止混入正式二进制。

| 检查 | 实测 |
|---|---|
| 正式 `StreamDecoder::feed` 空闲头枚举 256 flags | **差异 0**：2 `NEED_MORE`（0x01/0x15）、2 `ERR_UNSUPPORTED`（0x00/0x24）、252 `ERR_FLAGS`（含 0x04/0x05/0x0D）；全程未 commit |
| 正式 `RowEncoder::plan/begin` 256 flags | `OK` 恰为 `{0x01,0x15}`；其余均 `ERR_ARG`（与 review patch 一致） |
| 独立对照二进制 | 仅额外接受旧 `0x05/0x0D`；对照单测 **2,594/0**；正式单测 **5,157/0**；verify13 自编枚举同样通过 |
| P1 新独立入口 | `RgbStreamDecoder`: 0x00/0x24 解析、0x01/0x15→`ERR_UNSUPPORTED`、其余 252→`ERR_FLAGS`；`RgbRowEncoder::plan` OK 仅 `{0x00,0x24}`；不改变 P0 正式平面入口分类 |
| P1 实际 full 回归 | RGB59：59/59 项、1,121/0；RGBA119：119/119、2,188/0；RGBA25：25/25、455/0；RGBA4：4/4、79/0；YUVA119：119/119、2,905/0；**I420320：320/320、7,363/0**（全部 9 chunk×2 模式 + 负向/容量） |
| 编码对拍/内存 | 所有实际项编码流逐字节等于 c99ref12（I420/YUVA staged+replay；RGB/RGBA 单向行流式）；每项 9 chunk×2 输出模式解码、CRC/尾随/截断/padding/容量全过；`enc_external_reads==raw_bytes`；codec 区间 `new/new[]=0` |
| 显式 workspace 实测 | `RgbRowEncoder` 1,696 B、`RgbStreamDecoder` 1,664 B 等见 `stream13/results/workspace.csv`；无 STL 容器/异常/堆分配 |
| 独立复核覆盖 | verify13 自编 RGBA148 全量：编码两种输出缓冲均等于其自编 798 参考流，148×9×2=2,664 次解码全过、592 次负向全拒、0 失败；独立 I420 full 89/320 后因性能 GO 停止（89 项全模式+负向，0 失败）；RGB 独立 18/59 部分；其余由实现者全量 CSV/summary 审计（320 项 9 pattern/负向全量）。**不把部分独立覆盖说成全量独立** |

旧 0x04/0x0D 实际流未在正式入口重跑（仅独立对照单测）；未做 4:2:2/4:4:4、SIMD/CUDA、产品集成。正式 `StreamDecoder` 对 0x00/0x24 仍 `ERR_UNSUPPORTED`，RGB/RGBA 走独立新入口；是否合并入口留待后续。

## 3. P0：copy799 短 RUN 策略验证

候选 [copy799/qoi_next.h](../research/qoi-next/copy799/qoi_next.h) SHA-256 `5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94`，与用户 review 版逐字节一致；c99ref12+copy.patch 独立重放可复现。计行 **799**（预算 800 余 1）/854 物理行，模块 29/66/274/303/127；严格 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` 基线/候选/独立变体零告警。

- 策略：RGBA 每组先判上一行逐字节相等；挂起 RUN 段仅 **1–3 组且全部与上一行匹配（y>0、row≤49152）** 时，flush 改发 3/6/9 bit 的 COPY_UP（每个前缀 3 bit）而非 10 bit RUN；≥4 组或任一不匹配/首行/超行限保持 RUN，256 组上限仍先 flush RUN。**解码器未改、无新操作码**；被替换组像素均等于 `prev`，逐像素更新为 no-op，`color/prev/hint/tab2/left` 段末等价（独立 bit 级 oracle 148 流 0 策略违规）。
- 144 项实际完整流：

| 组 | 项 | QOI B | 798 基线 B | copy799 B | 节省 B | 小/平/大 | 对 QOI 胜 |
|---|---:|---:|---:|---:|---:|---|---:|
| 旧45 | 45 | 41,229,854 | 30,582,983 | 30,540,088 | 42,895 | 42/3/0 | 45/45 |
| 主61 | 61 | 9,683,346 | 7,640,489 | 7,560,182 | 80,307 | 60/1/0 | 61/61 |
| 补13 | 13 | 502,107 | 204,550 | 201,280 | 3,270 | 11/2/0 | 13/13 |
| 第十一轮25 | 25 | 810,122 | 501,126 | 495,330 | 5,796 | 24/1/0 | 24/25 |
| **合计** | **144** | **52,225,429** | **38,929,148** | **38,796,880** | **132,268** | **137/7/0** | **143/144** |

- 两个原失败项：r11a10 基线 1,672→1,625（QOI 1,588，差额 +37 B）；r11a23 798→690（QOI 701，差额 −11 B）；strict 胜率由 142/144 升至 143/144。**新4单列**：基线 1,456,066→1,455,071，省 995 B，4/0/0（r12n00 +106、r12n01 +127、r12n02 +410、r12n03 +352），QOI 2,343,840 B，候选 4/4 严格胜。
- 正确性与稳健性：原版 798 解码候选流 **148/148** 回 raw；候选自解、候选解基线流各 148/148；独立验证变体（809 计行，非候选）148/148 流 SHA 与候选一致；review `actual.csv` 144 行 9 字段 0 差异。独立 C 边界/差分 **25,023 用例 0 失败**（RGBA/RGB 宽 1..12296 覆盖、首行、L=1..6、256 组、49152/49156、部分回退、状态、fuzz、873/798/copy/indep 四实现对拍）；负向 **1,519/0**；failalloc 三实现 PASS；ASan/UBSan fast 271/0、negative 1,519/0、failalloc PASS。verify13 另做 694 合成/边界与 457 负向全过、148 流由原版 798 回 raw、actual 核心字段 148/148 一致。独立纯 Python bit 级 oracle 也完成 148 候选+148 基线流回 raw/CRC/padding 正确：143 项有替换、287,126 个 COPY_UP 组、64,013 段回退 RUN、违规 0；craft 首行 COPY_UP/49156 行 COPY_UP/非零 padding 四实现均正确拒绝。
- 风险/限制：本轮只验证正确性、兼容、预算与规范草案；候选是否纳入下一版及正式 §3.4/PDF 更新取决于性能与用户决定。统一性能测量显示该编码策略收益很小（见 §4 Q5），本轮不据此自动采纳或优化。

## 4. P0：标量性能基线（perf13，只测不优化）

**环境与方法**：WSL2 VM，Intel i9-9900K 8核16逻辑CPU（15 GiB），GCC/G++ 16.2.1，系统 liblz4 1.11.1；`-O2`，C99/C++14，未加 `-march=native`；WSL 无 cpufreq、未锁频。最终计时 **2026-12-28 04:56:01.59–05:06:10.56（Asia/Shanghai）**，单线程 `taskset -c 6` + `sched_setaffinity` pin logical CPU6（sibling14），24 runs、**1,304 个原始样本**（全部保留，不剔除离群）、609 秒；起止 loadavg 0.88/1.15，CPU6/14 0%，无其它重进程重叠。GO 前 04:55:04–04:55:45 的 copy799 ASan/cc1 任务已中断，与计时样本无重叠、不计入。Q1–Q6 主集/消融：12 samples、目标 400 ms、warmup 400 ms，每轮以固定 seed Fisher–Yates 随机交错；Q4 chunk 10 samples/300 ms，5 个单帧探针 9 samples/300 ms。主集均为既有设计/回归语料的小型分层样本（每布局 7–8 项，10.3–25.2 MB raw，非新留出）；Q1–Q3 的 full144/full119 只用于字节/SHA 全量审计，不用于时间外推。计时内无 I/O、无输出落盘，每次样本整 pass 计时；输出与 manifest 在计时外验证（所有最终 verify 行 own-decode 全过、13 个交叉解码 run 全过）。

### 4.1 Q1：798 行相对 873 行是否回退

| 布局 | 操作 | 798 中位 MB/s（p10–p90） | 873 中位 MB/s | 配对速度比 873/798（p10–p90；bootstrap CI） |
|---|---|---:|---:|---|
| RGB24 | encode | 81.84（74.22–95.58） | 91.91 | **1.1223**（0.951–1.179；0.986–1.166），8/12 轮 873 更快 |
| RGB24 | decode | 121.66（106.86–138.96） | 118.55 | 0.9586（0.841–1.041；0.888–1.003） |
| RGBA32 | encode | 312.88（299.77–319.14） | 309.96 | 0.9771（0.924–1.037；0.948–1.006） |
| RGBA32 | decode | 575.42（515.32–594.44） | 592.14 | 1.0514（0.974–1.120；0.984–1.093） |
| I420 | encode | 53.97（42.83–60.23） | 43.11 | **0.8249**（0.710–0.927；0.761–0.856） |
| I420 | decode | 66.70（59.88–73.93） | 58.53 | **0.9040**（0.813–0.961；0.858–0.938） |
| YUVA420P | encode | 254.00（206.63–265.06） | 252.85 | 0.9798（0.879–1.148；0.937–1.074） |
| YUVA420P | decode | 579.24（537.31–598.02） | 533.98 | **0.9460**（0.818–0.982；0.863–0.975） |

**回答**：未发现 798 跨四布局的普遍回退；798 在 I420 编/解与 YUVA 解码上中位更快（95% CI <1）。**唯一值得复核的潜在回退是 RGB24 编码**：873 点中位快 12.2%，8/12 轮更快，但 CI 0.986–1.166 含 1，既不能证实稳定回退，也不能排除约一成差异。RGBA/RGB 解码方向差异 CI 均跨 1。

### 4.2 Q2：第二颜色表（INDEX2）与 REF17 的编码成本

实际 full144 输出（正式 0x24 = 38,929,148 B）：禁 REF17 → 39,108,167 B（**+179,019 B，+0.46%**）；禁 INDEX2 发射（保留表维护）→ 41,073,500 B（**+2,144,352 B，+5.51%**）；移除第二表并禁 INDEX2 → 同 41,073,500 B；历史 0x04 RGBA10 同为 41,073,500 B（相对 0x04，正式 0x24 少 2,144,352 B＝少 5.22%）。

| 编码变体（rgba_main，10,335,248 B） | 中位 MB/s（p10–p90） | 对比（b/a 速度比，bootstrap CI） |
|---|---:|---|
| v11_formal 0x24 | 307.31（279.25–312.32） | 基准 |
| v11_noref | 305.89（249.44–313.13） | 禁 REF17/formal：0.9885（0.973–1.033），CI 跨 1 |
| v11_noindex2 | 298.03（280.49–308.15） | 仅禁 INDEX2 发射/formal：0.9809（0.920–1.012），CI 跨 1 |
| v11_notab2 | 291.04（275.67–302.25） | 仅移除表维护/noindex2：0.9912（0.953–1.016），CI 跨 1 |
| v10_rgba10 0x04 | 293.22（272.40–302.95） | 0x04/formal：0.9568（0.914–0.994），9/12 轮 0x24 更快 |
| v10_noref 0x04 | 296.97（282.40–308.50） | —（0x04 禁 REF17 反而增 243,121 B） |

**回答**：在本轮 7 项主集与精度下，**REF17 开关、仅禁 INDEX2 选择、仅移除第二表维护的配对 CI 均跨 1，没有检出可分辨的额外编码开销，也未能单独量出显著收益**；反而正式 0x24 比 0x04 RGBA10 中位快约 4.5%（0x04/0x24=0.9568，CI 0.914–0.994）且码流更小。移除第二表+INDEX2 的总变体点值较慢（formal/notab2 配对约 0.9467，CI 0.913–0.987），但不可简单归因于某一条指令或表查找；CI 偏宽且主集较小，本轮不下超出数据的强结论。**不能据此说扩大表或加码字有性能理由——正确性/压缩率已显示第二表+REF17 有价值，性能上未见其是主要成本。**

### 4.3 Q3：gap8 估长与实际发射对编码速度的影响

实际 full119 输出：正式 0x15（含 gap8 估长+发射）=21,851,087 B；无估长 0x0D=22,324,999 B（**多 473,912 B＝+2.1688%**）；est-only 0x0D 与 noest 输出逐字节相同（22,324,999 B）。编码时间（yuva_main，11,979,530 B）：

| 变体 | 中位 MB/s（p10–p90） | 配对速度比（bootstrap CI） | 含义 |
|---|---:|---|---|
| v0d_noest | 312.50（297.86–329.85） | 基准 | 无估长、无发射 |
| v0d_est（est-only） | 274.85（259.19–289.37） | est/noest **0.8800**（0.843–0.915），12/12 轮变慢 | 只增加估长使吞吐 **−12.0%** |
| v15_formal | 256.99（223.67–274.25） | formal/noest **0.8251**（0.759–0.845），12/12 轮变慢 | 完整 0x15 相对无估长 **−17.5%** |
| 比较 est→formal | — | formal/est **0.9143**（0.896–0.946），10/12 轮更慢 | 发射/选码/码流变化再 **−8.6%**（含选码与输出变化，非纯指令成本） |

**回答**：gap8 的估长是主要成本（单独约 −12.0% 编码吞吐），实际发射与选择在估长基础上再 −8.6%；换来的是 full119 上少 473,912 B（相对 0x15 的 0x0D 多 2.1688%）。est-only 探针有 volatile sink 观测开销，不能当作零观测成本纯函数；结论只对本机/本集合有效。

### 4.4 Q4：stream13 staged vs replay、WholeRaw vs RowSink 与 chunk

| 项目 | 布局 | 结果（12 samples；配对速度为 b/a，CI 见 perf 报告） |
|---|---|---|
| 编码 staged→replay | I420 | staged 57.41 → replay 59.16 MB/s；速度比 replay/staged **1.0365**（CI 1.012–1.064），replay 约 +3.7% |
| 编码 staged→replay | YUVA420P | staged 171.52 → replay 188.77 MB/s；比值 **1.1129**（CI 0.995–1.168），点值 +11.3%，CI 触及 1 |
| 解码 WholeRaw→RowSink | RGB / RGBA / I420 / YUVA | RowSink 相对 WholeRaw 配对中位 −5.7%…+2.6%（RGB 0.982、RGBA 0.943、I420 1.026、YUVA 0.974）；四项 CI 均跨 1；RowSink 回调含逐行拷入调用方缓冲 |
| 解码 feed chunk（WholeRaw，10 samples） | RGB | 整块 129.88；64 B 112.50（比值 0.8843，CI 0.850–0.953，−11.6%）；4 KiB 127.25（0.997）；64 KiB 134.90（1.021） |
| 解码 feed chunk（WholeRaw，10 samples） | YUVA420P | 整块 749.63；64 B 735.76（0.9657，CI 0.917–1.000，约 −3.4%）；4 KiB 768.52（1.002）；64 KiB 770.63（1.000） |

**回答**：四布局所有 staged/replay/WholeRaw/RowSink/chunk 输出与 798 逐字节相同且交叉解码通过。replay 省去 stage 复制，I420 点值/CI 显示约 3.7% 收益、YUVA 点值约 11.3% 但 CI 触及 1；RowSink 相对 WholeRaw 的影响小且不确定（−5.7%…+2.6%，CI 全跨 1），需按调用方是否已有行缓冲与拷贝成本权衡；64 B 小块 feed 在 RGB 上有清晰约 11.6% 代价，4/64 KiB 与整块无可分辨差异。未测 workspace/内存与 chunk 的 RowSink 组合。

### 4.5 Q5：copy799 的收益是否值得额外上一行访存

| 变体（rgba_main） | 中位 MB/s（p10–p90） | full144 字节 | 相对 798 配对速度比（CI） |
|---|---:|---:|---|
| qn798 | 293.01（282.44–305.92） | 38,929,148 | 基准 |
| earlycmp（798+每满组无条件上一行 memcmp 探针） | 294.58（289.91–301.82） | 38,929,148 | 1.0018（0.979–1.030），6/12 对 6/12；未检出额外比较代价 |
| copy799 | 292.62（273.31–300.03） | **38,796,880（−132,268 B）** | **0.9761**（0.960–1.004），3/12 轮 copy 更快，点值中位约 −2.4% 吞吐 |

**回答**：收益是真实的但很小：全144 省 132,268 B（0.3398%）、strict 胜率 +1 项（142→143/144）、新4 省 995 B（4/4）；额外 32 B 上一行比较的**独立探针未检出可测代价**，但完整 copy799 策略点中位约低 2.4% 吞吐、CI 触及 1，不能宣布“完全免费”，也无法排除数个百分点差异。是否采纳应结合用户对 0.34% 体积与编码复杂度的偏好；本轮只测不优化、未改正式基线。

### 4.6 Q6：当前标量实现距 QOI/QOY/LZ4 Fast 多远（同 raw 字节吞吐）

| 布局 | qn798 encode / decode 中位 MB/s | QOI 或 QOY 速度倍率（enc/dec，相对 798） | LZ4 Fast 1.11.1 倍率（enc/dec） | stream13 倍率（enc/dec） |
|---|---:|---:|---:|---:|
| RGB24 | 91.71 / 137.07 | QOI 4.59× / 4.64× | 12.23× / 28.77× | 0.977× / 0.943× |
| RGBA32 | 309.40 / 512.20 | QOI 3.29× / 3.71× | 8.47× / 15.50× | 0.748× / 1.283× |
| I420 | 58.37 / 70.63 | QOY4 8.73× / 9.22× | 13.67× / 51.70× | 0.928× / 1.406× |
| YUVA420P | 245.65 / 565.34 | QOY4 4.37× / 2.24× | 11.94× / 14.52× | 0.639× / 1.283× |

**回答**：在相同 raw 字节数、单线程标量 `-O2` 下，当前 qn798 距离原版 C QOI 在 RGB/RGBA 上约 **3.3–4.6×**，距原版 C QOY4 在 I420/YUVA 上约 **2.2–9.2×**，距 LZ4 Fast 约 **8.5–51.7×**（encode 8.5–13.7×，decode 14.5–51.7×）。不同格式的码流字节、解码输出布局与分配口径不同，QOI/QOY/LZ4 与 QN 的压缩率不可由本表比较；stream13 使用调用方预分配 workspace/输出（codec 内无 per-call 分配），QOI/QOY/LZ4 与 QN 整图 API 含每调用 malloc/free，倍率仅作成本对照。LZ4 为无 frame/checksum raw block `acceleration=1`，不是产品压缩率排名。

单帧探针（9 samples/300 ms，中位 us/frame；实际数据见 [perf13 REPORT](../research/qoi-next/perf13/REPORT.md) §9.2）：I420 auto 4K 3840×2160（12,441,600 B）：qn798 **266.5 ms encode / 210.7 ms decode**；QOY4 27.5 / 20.6 ms；LZ4 18.3 / 4.0 ms；stream13 275.8 / 152.5 ms。YUVA 系统 UI 2480×1200（7,440,000 B）：qn798 12.46 / 3.83 ms；QOY4 5.47 / 5.26 ms；LZ4 1.43 / 0.70 ms；stream13 29.94 / 3.08 ms。探针表明成本强依赖布局与内容（如该 YUVA 帧 QOY 解码反而慢于 qn798），不能只由主集中位数外推。

### 4.7 性能口径与边界

- 只适用于本机 WSL2/i9-9900K/GCC16.2.1/-O2 标量；未锁频、无 cpufreq、未做 -O3/LTO/PGO/-march=native/SIMD/CUDA/计数器，不是生产保证。
- 主集是预先固定的 7–8 项、10.3–25.2 MB 小型设计/回归集，非新留出；CV 约 2–13%、个别帧约 20%，已给 median/p10/p90/min/max/CV/MAD/配对比值与 10,000 次 bootstrap CI；所有样本保留，未剔除离群。
- Q1 行为等价来自 c99ref12 1,153 用例等独立验证，本轮只测主集时间；Q2/Q3 消融、Q5 earlycmp 是 bench-only 代码，只存在于 ignored build，不改正式 C99/C++/规范；volatile sink 等观测开销已披露。
- Q6 stream13 allocation 口径不同；QOY 原生块布局转换在计时外准备（主集全偶宽高使字节数相等）；`r12n00` 只用于补充输出哈希对账，不属任何计时集。所有最终输出/字节/SHA 审计与时间分离。

## 5. P1：新增 Alpha 素材与 4:2:2/4:4:4 几何预算评估

### 5.1 round13-newdata：1 项角色图集实际结果

在旧 148（旧45+第十轮74+第十一轮25+第十二轮4）与 round12 同族5之外，11 个来源池列出 197,153 张图片（含重复/重扫，非普查）、118,421 张 alpha-capable PNG，Pillow 实开 31,286（alpha 恒定 5,461、异常 4），alpha 变化且尺寸合格 25,821 条记录/12,714 唯一源 SHA。唯一合格新候选为 Qt 开源示例随附原创卡通熊多姿势角色图集 `BearSheet.png`（1024×2048，2,097,152 px，alpha zero 88.2607%/partial 1.0845%）：4 个逐字节同副本只计 1 项，同角色系列 16 个变体排除；源 SHA `7023f32c…`、路径/父目录/四布局 raw SHA 与旧148及round12同族禁配集交集均为 0；1,850,961 个 alpha=0 像素隐藏 RGB 全为 0（保持为 0，无预乘/去透明化）。

| 实际完整码流 | 上游 | c99ref12 候选 | 差值 | 结果 |
|---|---:|---:|---:|---|
| RGBA32 0x24（QOI RGBA vs RGBA11） | 287,187 B | **245,266 B** | **−41,921 B（−14.5971%）** | 1 胜 / 0 平 / 0 负 |
| YUVA420P 0x15（QOY4 vs YUVA11） | 228,958 B | **262,061 B** | **+33,103 B（+14.4581%）** | 0 胜 / 0 平 / 1 负 |

**分类口径**：该图按 lead 决定纳入 1 项新增素材、类别 `original_character_artwork`，但形式明确为 `character_sheet`（多姿势角色插画图集），**不拆姿势、不计为单幅全身立绘**；单幅独立全身立绘仍 **0**，自然人物/场景透明抠图新增 **0**，一般透明材质贴图新增 **0**（Qt3D 真实木/陶瓷等 25 个 PBR 纹理 alpha 恒 255，Android 实拍风景 WebP 不透明/非 PNG，其它为 3D 渲染帧表/矢量/UI 等负向证据）。来源 main.cpp 为 Qt Company BSD-3-Clause 示例，PNG 无单独 attribution；仅本地研究、不分发原始位图、tracked 不写本地绝对路径。该单件不是立绘/自然透明总体，RGBA 胜、YUVA 负均不可外推。

### 5.2 geom13：800 行预算能否覆盖 4:2:2/4:4:4

评估原型（未合入正式四布局规范/C99，不新增操作码/解码状态）：将原 flags 保留高位 bits6..7 作采样代码（0=4:2:0、1=4:2:2、2=4:4:4、3=保留），拟新精确 flags **I422 `0x41`、YUVA422P `0x55`、I444 `0x81`、YUVA444P `0x95`**；旧 `0x00/0x24/0x01/0x15` 不变，旧历史 flags 仍拒绝。几何 `cw=ceil(W/sx), ch=ceil(H/sy)`；alpha 始终全分辨率 `W×H` 最后平面（straight，不随色度降采样），无 alpha 复用 flags7，有 alpha 复用 ROW RUN+gap8。

| 项目 | 实测 |
|---|---|
| 计行（同 c99ref12 口径） | 基线 798 counted/852 physical；自然表驱动原型 **803（+5，超 800 三行）**/850 physical；最终表驱动+内联单用途反查原型 **799（+1，余 1 行）**/846 physical |
| 测试 | C 自测 **10,592 checks / 0 failures**；ASan+UBSan exit 0 无报告；65536×65536 raw 全 ERR_LIMIT；逐前缀截断/尾随/CRC/out_format/非法 flags 负向过 |
| 兼容/跨版本 | 旧四布局跨版本 **64/64**：编码流逐字节相同、基线解新流 64/64、新解基线流 64/64；新四布局回环 **64/64**；旧 798 对 64 条新流全部返回 `ERR_FLAGS` |
| flags 256 枚举 | 新解码精确接受 8 个值（原4+新4），旧解码精确接受原4并拒绝全部新4 |

**结论与建议**：800 行预算内**可以**接入全部 4 个新平面 profile，但只能用 799 计行表驱动+内联写法、仅余 1 行；自然写法 803 超 3 行。本轮未改预算，建议留待用户决定：若接受 799/800 即冻结“不再加 C99 功能”；若希望保留自然写法和后续修正余量，将 8-profile C99 参考预算小幅调至 **810 或 820**（RGB/RGBA ≤600 不变），不建议为凑 800 删除校验或改四布局语义。**新布局未合入当前两页规范/PDF，真实素材全量/性能与流式集成均未做**；新增规范页数仅估算约 +0.1–0.25 页，未排版实测，采纳前需重排验证是否仍两页。

## 6. 独立复核范围、未完成项与风险

- verify13 独立确认：规范成品/PDF公式/渲染/自写规范解码器；copy799 原版798回环、148全量、25,023边界、1,519负向、§3.4草案与状态等价；stream13 flags256 与对照隔离、RGBA148 独立全量、I42089/320 独立 full、RGB18/59 独立部分及实现者全量 CSV 审计；perf13 方法/原始样本复算/输出 dump 57/57/full144 base+copy 144/144 独立 SHA 审计通过（**未独立重测计时**）。
- 部分独立覆盖的诚实边界：I420 独立 full 89/320、RGB 独立 18/59 因性能静默窗口停止；剩余仅审计实现者 320 项 full 的 CSV/summary/7363 检查，不冒称独立跑完 320。规范渲染在 MuPDF 150dpi 与 LibreOffice 两套工具均完成；本机无 pdftoppm，未用 poppler 渲染（仅 xpdf pdftotext 提取）。
- 正式 C99 仍为 c99ref12 **798 行**，本轮未改头文件、未采纳 copy799；copy799 头文件/草案/补丁独立存放，§3.4 规则未同步进两页规范，待性能与用户决策后若接纳须改源文并重排 PDF/HTML、复核公式与两页版式。
- Alpha 载荷仍未冻结；未新增解码操作码/通用压缩机制；未实现正式 4:2:2/4:4:4/NV12/YUYV/packed/hybrid；未做正式库集成、SIMD/CUDA、产品替换、-O3 性能或内存/吞吐的生产级承诺。
- 所有新增/旧素材均为既有设计/回归语料或本地开源随附资源，本轮唯一新增角色图集不构成新自然透明总体留出；未有单幅独立全身立绘、自然人物/场景抠图或一般透明材质贴图。

## 7. 交付物、清理与暂存

主要交付：本报告、[规范 QNC2-spec.pdf](../research/qoi-next/qnc2-spec12/QNC2-spec.pdf) 与审阅对照记录、[stream13/REPORT.md](../research/qoi-next/stream13/REPORT.md)、[copy799/REPORT.md](../research/qoi-next/copy799/REPORT.md) 及 §3.4 草案/补丁、[perf13/REPORT.md](../research/qoi-next/perf13/REPORT.md) 与原始样本/统计、[round13-newdata/REPORT.md](../research/qoi-next/round13-newdata/REPORT.md)、[geom13/REPORT.md](../research/qoi-next/geom13/REPORT.md) 与原型、[round13-verify/REPORT.md](../research/qoi-next/round13-verify/REPORT.md) 与独立证据。

临时构建、原始流、独立验证运行目录与进度草稿按前轮口径清理；保留既有 raw/恢复的 round12 四素材输入、review 输入与旧构建，供后续复现。新增源码/规范/报告/匿名小结果纳入版本控制；原始大图/流/编译物仅在 ignored `bin/`，不提交。tracked 补丁为通过空白检查重新生成为 -U0 零上下文统一补丁（去掉空行上下文与尾随空白，内容/位置不变），并修正 §3.4 草案补丁为可实际应用的单 hunk；已用 WSL GNU patch 实测复现 copy799 SHA `5dbf37e7…`、indep 头逐字节、geom/natural 原型头 SHA，以及 §3.4 插入成功（WSL `git apply --check` 对相对基线的 copy/spec 补丁返回 0）；审阅原 `copy.patch` 的 SHA `56302de0…` 仍在 copy799 报告注明并保留在 ignored review 目录。

**Git 状态**：未执行 `git commit`；本轮变更共 **235 个文件、48,507 insertions / 102 deletions** 已暂存，`unstaged=0`、`untracked=0`、`git diff --cached --check` 通过（exit 0）。建议手动提交：
```text
docs: add thirteenth-round spec and flags fixes, copy799 validation and scalar performance baseline
```

**口径提醒**：本轮所有码流字节/差值/节省均来自实际完整 QNC2 流与回环（除明确标为估算的规范化页数估算）；性能只来自 perf13 最终静默计时，且只适用于本机 WSL2 标量 `-O2` 环境，不是生产保证，不据此自动改变正式 C99 或启动 SIMD/CUDA/产品替换。