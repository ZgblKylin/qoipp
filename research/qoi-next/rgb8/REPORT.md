# QOI Next 第八轮：RGB24 四模式（maskUp）完整无损码流实测报告

日期：2026-12-26。工作树：E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL 路径 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next）。环境：WSL2 Linux，g++ (GCC) 16.2.1，-O2 -std=c++17，标量 C++；本任务未做 git add/commit/stage，所有提交用源码/结果只在 research/qoi-next/rgb8/ 与 ignored bin/qoi-next-research/build-rgb8/ 内，未修改分配范围外目录。

结论先行：本次实现的是**可实际解码回环的完整无损位流**，不是估算器。严格按 review-rate7 的 maskUp 方案（GW8、长 RUN、MASK+QOI、上一行整组 COPY_UP，逐完整 8 像素组选最短）实现了编码器与解码器，并在同一批 105 条 RGB24 流上逐条实际编码、解码、CRC 校验、逐字节比对：

| 语料 | 流数 | 实际字节 = maskUp | 对 QOI 严格更小 | 回环 exact | 实际总字节 | QOI ref 总字节 | 节省 | 最差相对余量 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| review-rate7 主集（round6+7，48 main+57 holdout） | 105 | 105/105 | 105/105 | 105/105 | 556,877,414 | 654,652,821 | 97,775,407 B = 14.935460% | hgame12 1.938254% |
| round8 新留出集（59 项：photo24/game16/screen16/window3） | 59 | 59/59 | 59/59 | 59/59 | 373,124,116 | 445,288,855 | 72,164,739 B = 16.206276% | r8game14 4.617499% |

主集没有任何逐流差异：105 条的实际完整字节均等于 rgb.csv 的 maskUp，最差为 hgame12（9,648,110 vs ref 9,830,653，余量 1.938254%），与 review-rate7 的结论一致。实际 payload_bits 为 4,454,992,051 bit，与独立转写 rgb.ps1 的估算器 105/105 逐位相等（不只是字节四舍五入相等）。round8 留出集同样 59/59 与 rgb_maskUp 字节相等、位长相等，无差异需要解释。

## 1. 交付物与路径

源码（均在 research/qoi-next/rgb8/）：

- [qn_rgb8.hpp](qn_rgb8.hpp)：QNRG v1 标量参考编解码器；流式 Encoder + 自洽校验 decoder + Stats + CRC。
- [rgb8_test.cpp](rgb8_test.cpp)：手工样例、RUN/COPY_UP 边界、49152 B 预算边界、流式覆盖、错误路径与 320 例确定性 fuzz；O2 与 ASan/UBSan 均 3105 checks / 0 failures。
- [rgb8_cli.cpp](rgb8_cli.cpp)：encode（逐行流式读 raw）、decode、roundtrip、info。
- [rgb8_measure.cpp](rgb8_measure.cpp)：全语料实际编码/解码/CRC/回环/模式统计/简单计时，输出每流 CSV（带 stream_sha256）。
- [rgb8_ref.cpp](rgb8_ref.cpp)：独立转写 review-rate7/rgb.ps1 的 maskUp 估算器，只输出位长与预测模式计数，不产生字节流。
- [rgb8_corpus.hpp](rgb8_corpus.hpp)、[sha256_min.hpp](sha256_min.hpp)、[rgb8_dump.cpp](rgb8_dump.cpp)：元数据/原始语料发现、SHA-256、码流物化。
- [summarize.py](summarize.py)、[summarize_round8.py](summarize_round8.py)、[prepare_round8.py](prepare_round8.py)、[make_stream_manifest.py](make_stream_manifest.py)、[make_examples.py](make_examples.py)、[build.sh](build.sh)、[run_all.sh](run_all.sh)。

结果（均在 research/qoi-next/rgb8/results/；中文汇总）：

- [summary.json](results/summary.json)、[summary_tables.md](results/summary_tables.md)、[verification.json](results/verification.json)（主集）。
- [rgb8_streams.csv](results/rgb8_streams.csv)：105 行最终逐流表，列含 actual_bytes、ref_bytes、maskup_bytes、delta_vs_ref、ratio、margin、win、maskup_equal、estimate bits、payload_bits、payload_bytes、pad_bits、roundtrip、stats_match、mode_bits_match、CRC32、各模式组数/位数与 QOI 子码计数、encode/decode 微秒。
- [rgb8_round8_holdout_streams.csv](results/rgb8_round8_holdout_streams.csv)、[round8_holdout_summary.json](results/round8_holdout_summary.json)、[round8_holdout_tables.md](results/round8_holdout_tables.md)、[round8_holdout_verification.json](results/round8_holdout_verification.json)：round8 新留出集 59 行官方结果，带每流 stream_sha256。

原始数据/中间文件（只在 ignored bin/）：

- 主集原始码流物化：bin/qoi-next-research/build-rgb8/streams_rgb24/（105 个 <id>.rgb8，flat 目录），manifest.csv（id、family、actual_bytes、maskup_bytes、sha256、relative_path）、sha256sums.txt（已用 sha256sum -c 全部 OK）。总字节 556,877,414；105 个文件名即 <id>.rgb8。
- 测量原始输出/logs：bin/qoi-next-research/build-rgb8/rgb8_measure_raw.csv、rgb8_measure.log、rgb8_ref_raw.csv、rgb8_ref.log、rgb8_test.log、rgb8_test_asan.log、rgb8_round8_*.csv/log、round8_inputs/ 等。
- round6/round7/round8 raw 仍仅在 bin/qoi-next-research/data/ 下。

## 2. 格式与实现要点（位精确规范见 FORMAT.md）

[FORMAT.md](FORMAT.md) 给出完整位级约定、字段表、四模式语法、状态规则、解码错误码与十六进制手工样例。要点：

- 32 B 固定开销拆为 20 B header + 12 B tail：header 含 magic QNRG、version=1、layout=0 RGB24、flags=1、header_bytes=20、width/height u32 LE 及 header_crc32；tail 含 payload_bits u64 LE 与 payload_crc32。总字节恒为 20 + ceil(payload_bits/8) + 12 = 32 + ceil(payload_bits/8)。
- 位流从偏移 20 连续 LSB-first 传输，跨组/跨行不补对齐，帧末高位补零一次。前缀按传输先后：0=GW8、10=RUN、110=MASK+QOI、111=COPY_UP。
- 完整组固定 8 个 RGB 像素；行尾 width%8 的短尾像素写 24 bit/px 原始值，无前缀。行内完整组 floor(width/8) 个。
- GW8：三个分量 R-G mod256、G、B-G mod256；每行左预测归零、行内跨所有模式延续；组内按像素交织三通道 ZigZag 残差，3-bit 位宽码 0/2..8（1+9+8×位宽和 bit）。解码逆变换并更新 left/QOI 状态。
- 长 RUN：前缀 10 + 8-bit 组数减一，覆盖 1–256 个完整组（8n 像素）全等于当前 prev；不能跨行，行末断开，连续 RUN 每 256 组切段；全同前像素组强制 RUN。RUN 头 10 bit，行尾/短尾/非 RUN 组前立即结束 pending RUN，无回填。
- MASK+QOI：前缀 110 + 8-bit 变化掩码；bit=0 复制当前 prev，bit=1 读一个 QOI 像素码字（INDEX/DIFF/LUMA/RGB，按原版 QOI 字节值，但作为连续 8-bit 字段 LSB-first 写入位流）；INDEX 优先、DIFF、LUMA、RGB 的判定与 rgb.ps1 的字节数口径逐项一致。非法 RGBA/保留首字节与未初始化 INDEX 槽报 ERR_QOI_CODE。
- COPY_UP：前缀 111，无载荷；只允许 y>0、width*3<=49152 且当前完整组 24 B 与正上方同位置 24 B 完全相同；仅完整组。上一行历史缓冲恰为 49152 B，宽度*3 超预算时完全禁用，解码器报 ERR_PREFIX。
- 逐组选择：changes==0 强制 RUN；changes>0 时若允许 COPY_UP 取 3 bit；否则 cost_gw=1+9+8×(wR+wG+wB) 与 cost_mask=3+8+pxbits 比较，短者胜；同长确定性偏好 GW8，仅对非 COPY_UP 的变化组实际按 GW8 破同长（独立估算记录的 cost_gw==cost_mask 变化组为 43,964,214 个，其中可 COPY_UP 者仍由 3 bit 的 COPY_UP 胜出；偏好不改变总位数）。无论选择何模式，GW8 left 与 QOI 64 槽/prev 都按每个变化像素更新，尤其 GW8/COPY_UP/RUN/短尾还原时也同步更新槽，保证后续 MASK 的 INDEX 命中与 rgb.ps1 一致。短尾像素同样按变化更新槽/prev。
- CRC 为 CRC-32/ISO-HDLC（zlib.crc32 同值）；header CRC 覆盖前 16 B，payload CRC 覆盖全部 payload 字节（含末字节补零位）。

## 3. 严格单遍、固定内存、无整图预扫描/无回填

- Encoder::begin(Sink, width, height) 只写 20 B header（header CRC 仅依赖 header 自身）；push_row(row, width*3) 一次只接收一行，组内只读本行指针；finish() 结束 pending RUN、写最后补零字节并写 12 B tail（payload_bits 与增量 CRC 已累计）。没有任何头部或较早字节需要回填；tail 放末尾使 header+tail=32 B 的方案成立。
- Encoder 对象为固定大小：x86-64 g++ 下 sizeof(Encoder)=53,776 B（其中 history[49152] 上一行缓冲、4096 B 输出暂存、64×int32 颜色槽、prev、left、pending RUN、CRC/计数等）。无不透明堆分配、无整图 raw 缓冲；QOI 状态仅 64 槽 + prev。输出经 Sink 回调边生成边写（每 4096 B 或 finish 刷新）。
- 当 width*3<=49152 时，push_row 在本行全部处理完后才把当前行复制入 history；调用者在 push_row 返回后可立即覆盖该行。测试 test_streaming_and_sink 用 0xAA 毒化复用的行缓冲后重编码，结果与参考流逐字节相同。
- CLI encode 从文件逐行 fread 后 push_row，不加载整张 raw。语料 measure 为了跑 105/59 条方便把每条 raw 读入内存并保存输出流用于独立比对，但编码器自身仍按行 push；不是靠整图缓冲实现单遍。
- 解码器提供完整校验：magic/header CRC/版本/布局/标志/维度、长度精确（截断/尾随）、payload CRC、补零位零、payload_bits 与解码消费位数一致；容量不足返回 ERR_CAPACITY 并给出所需 raw 大小（raw=nullptr 可查询）；RUN 越行报 ERR_RUN、COPY_UP 越预算/首行报 ERR_PREFIX、非法 QOI 码字/空 INDEX 槽报 ERR_QOI_CODE、位流越界报 ERR_BITS/截断、尾部 u64 溢出报 ERR_OVERFLOW。头部任何字段的损坏都由 header CRC 拒绝；payload 任何位翻转由 payload CRC 优先拒绝。

## 4. 主集 105 条结果

- 105/105 实际字节 = rgb.csv maskUp；105/105 严格小于上游 QOI ref（胜 105 / 平 0 / 负 0）。
- actual 总字节 556,877,414；ref 654,652,821；节省 97,775,407 B（14.935460%）；最长/最差见下。payload 总位数 4,454,992,051，padding 计入末字节后总 actual=32×105+ceil bits/8 汇总一致。
- 独立 maskUp 估算器（rgb8_ref，逐行转写 rgb.ps1 的 upOnly）对 105 条：字节 105/105 等于 rgb.csv maskUp，bits_sum_ok=105/105，总 bits=4,454,992,051，总 bytes=556,877,414，与实测逐位/逐字节完全一致。编码器/解码器模式统计一致 105/105；实际模式位数/QOI 子码计数与估算器 105/105 一致。
- 主集按 family（完整表见 [results/summary_tables.md](results/summary_tables.md)）：

| family | 流数 | 对 ref 胜 | ref 字节 | actual 字节 | 节省字节 | 节省% | 最差余量% | 最差 id |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| win | 16 | 16 | 12,427,715 | 9,689,719 | 2,737,996 | 22.0314% | 10.3787% | win10 |
| game | 16 | 16 | 100,043,474 | 90,278,600 | 9,764,874 | 9.7606% | 5.2098% | game15 |
| photo | 16 | 16 | 162,549,034 | 134,482,650 | 28,066,384 | 17.2664% | 13.8762% | photo12 |
| hwin | 1 | 1 | 1,571,764 | 1,212,634 | 359,130 | 22.8488% | 22.8488% | hwin00 |
| hscreen | 16 | 16 | 46,167,344 | 38,493,562 | 7,673,782 | 16.6217% | 4.4479% | hscreen02 |
| hgame | 16 | 16 | 98,481,650 | 89,694,311 | 8,787,339 | 8.9228% | 1.9383% | hgame12 |
| hphoto | 24 | 24 | 233,411,840 | 193,025,938 | 40,385,902 | 17.3024% | 3.0102% | hphoto20 |

- 按 split：main 48 条 actual 234,450,969 / ref 275,020,223（节省 14.7514%，最差 game15 5.2098%）；原 holdout 57 条 actual 322,426,445 / ref 379,632,598（节省 15.0688%，最差 hgame12 1.9383%）。
- 余量最小 5 条：hgame12 1.9383%、hphoto20 3.0102%、hscreen02 4.4479%、hgame14 4.8940%、game15 5.2098%。最大节省量 hphoto05 3,078,013 B；最小绝对节省 win09 8,639 B（仍严格胜出）。
- 模式分布（105 条合计）：完整组 69,328,613；GW8 43,585,928（62.869%）；RUN 10,770,768（15.536%，RUN 码字 1,411,150 个）；MASK+QOI 13,097,836（18.892%）；COPY_UP 1,874,081（2.703%）；原始短尾像素 118,706；变化像素（含所有模式/短尾的状态更新）383,910,316。MASK 内 QOI 子码：INDEX 25,130,734、DIFF 23,771,639、LUMA 9,048,746、RGB 2,053,442。位数构成：GW8 3,686,624,104 + RUN 14,111,500 + MASK 745,785,260 + COPY_UP 5,622,243 + 短尾 2,848,944 = 4,454,992,051 bit。

## 5. 校验与测试证据

- 单测 rgb8_test：3105 checks / 0 failures（g++ -O2 与 ASan+UBSan 两遍均 PASS，sizeof(Encoder)=53,776 B）。覆盖：手工 3×1 全短尾与 8×1 全黑 RUN 位字节检查；GW8/COPY_UP/短尾与 QOI 状态同步；RUN 256 组切段/600 组三段/行末断开；width*3=49152 允许 COPY_UP 与 16389 宽超预算禁用；流式行缓冲毒化；Sink 失败 ERR_IO；容量查询；magic/header CRC/version/header_bytes/layout/flags/dimensions；所有截断长度；尾部加字节 ERR_TRAILING；payload/tail CRC 错；非零 padding ERR_PADDING；ERR_BITS（过短/多余位）；ERR_RUN；ERR_PREFIX 首行与超预算；ERR_QOI_CODE（0xFF RGBA、0xC0 保留、空 INDEX 槽）；ERR_OVERFLOW；320 例确定性 fuzz（1–40 或 8 倍数宽、1–7 高、随机/小差分/纯色块/重复行/稀疏色/小调色板 INDEX/梯度/DIFF-LUMA 混合）逐例比对独立 maskUp 位长、往返、编码/解码统计一致。
- 全量 measure：105 行 missing=0，win_vs_ref=105，maskup_equal=105，roundtrip_exact=105，stats_match=105，mode_bits_match=105；总字节 556,877,414，总 payload bits 4,454,992,051，最差 margin 1.938254%（hgame12）。参见 bin/qoi-next-research/build-rgb8/rgb8_measure.log 与 results/verification.json（failures=[]）。
- 码流物化与 SHA-256：105 个 <id>.rgb8 均逐一通过 size==maskUp 检查，sha256sum -c sha256sums.txt 全 OK；manifest.csv 105 行，总 actual_bytes 556,877,414。round8 官方 CSV 的 59 个 stream_sha256 由同一 C++ SHA-256 实现（已用主集 win02 与该文件 sha256sum 交叉校验一致）。
- round8 原始 SHA 证据：prepare_round8.py 读取 dataset_items.csv 的 rgb24_sha256，对 59 个 raw 逐一 sha256 校验，59/59 通过；size==3*width*height==rgb24_bytes 全部通过。

## 6. round8 新留出集（59 条 RGB24）实测

这是 lead 新增的独立留出集，与主集 105 条不混合。数据证据来自 research/qoi-next/round8-holdout/results/dataset_items.csv、upstream_baseline.csv、est_review_rate7.csv；raw 只读自 ignored bin/qoi-next-research/data/round8/raw（59 个 *_rgb24.raw）。prepare_round8.py 校验 59 条 raw 的大小与 SHA-256 后生成合成清单；measure 与 ref 分别实际编码/解码和独立复算，汇总在 results/ 的 round8 文件。

| 指标 | 数值 |
|---|---:|
| 流数 / 像素 / raw 字节 | 59 / 387,102,382 / 1,161,307,146 B |
| 实际字节 = 估算 rgb_maskUp | 59/59，actual 总 373,124,116 B |
| 对上游 QOI（upstream_baseline.csv rgb24 bytes） | 59/59 严格小；ref 445,288,855 B；节省 72,164,739 B = 16.206276% |
| 实际 payload bits = 独立估算器 | 59/59；实际 bits 2,984,977,607 = est 2,984,977,607 |
| 解码逐字节回环 exact | 59/59 |
| 编码/解码模式统计一致；模式位数与估算器一致 | 59/59；59/59 |
| 每流 stream_sha256 | 59/59 有 64 位 hex（内存中对实际完整码流计算） |
| 最差相对余量 | r8game14 4.617499%（ref 10,652,454 -> actual 10,160,577，省 491,877 B） |

round8 按 family：

| family | 流数 | 对 ref 胜 | ref 字节 | actual 字节 | 节省% | 最差余量% | 最差 id |
|---|---:|---:|---:|---:|---:|---:|---|
| r8win | 3 | 3 | 3,654,839 | 2,796,023 | 23.4981% | 11.3161% | r8win00 |
| r8screen | 16 | 16 | 45,639,946 | 39,137,374 | 14.2475% | 7.3973% | r8screen02 |
| r8game | 16 | 16 | 115,651,227 | 104,159,675 | 9.9364% | 4.6175% | r8game14 |
| r8photo | 24 | 24 | 280,342,843 | 227,031,044 | 19.0166% | 14.6743% | r8photo03 |

round8 模式分布（59 条合计）：完整组 48,378,234；GW8 30,304,173（62.640%）；RUN 8,691,974（17.967%，RUN 码字 780,284 个）；MASK+QOI 8,323,221（17.204%）；COPY_UP 1,058,866（2.189%）；原始短尾 76,510 像素；变化像素 263,619,373；MASK 内 INDEX 18,932,655、DIFF 13,526,182、LUMA 5,497,953、RGB 1,603,632；位数 2,984,977,607。完整表格见 results/round8_holdout_tables.md。该结果已提供给 round8-holdout 做其 results/actual_rgb8.csv 的来源对账（其独立 CLI roundtrip 的 SHA 若与官方 stream_sha256 不一致会另行反馈；本报告以官方 CSV 为准）。

## 7. 速度仅简单标量基线（未做 SIMD/纯性能优化）

按用户 review-rate7 要求，本轮先做压缩率专项实测，暂缓 AVX2/NEON/CUDA 与纯性能优化。单次、绑定 CPU1、在内存内编码/解码、不含文件 I/O 的参考基线（仅指示性，不作为稳定 benchmark 结论）：

- 主集 105 条合计：编码 24.929 s，按原始 RGB24 吞吐 66.76 MB/s（逐流中位 64.03 MB/s）；解码 19.826 s，吞吐 83.94 MB/s（逐流中位 83.50 MB/s）。
- 编码含内存输出 vector 增长；解码含头尾 CRC 校验与完整 64 槽/QOI 状态。未使用任何 SIMD、查表以外的微优化或并行；round8 计时在 CPU2 且与主导出并行，故不用于基线，只保留原始逐流微秒列。

## 8. 局限与后续

- 主集 105 条是 review-rate7 已用于选方案的 round6/round7 数据（48 main + 57 原 holdout）；本轮另测了独立新增的 round8 59 条（photo24/game16/screen16/window3）并全部通过，但样本仍限于当前工作树的 RGB24，没有新增其他内容类型/布局。透明素材只以 RGB24 扁平化诊断，不能算 alpha 布局达标。
- 只完成 RGB24 maskUp 参考实现；未做 I420/NV12/YUV 或产品集成；未做 SIMD/多线程/内存池等性能优化。
- COPY_UP 只支持一行历史、预算 49152 B、整组 8 像素逐字节相同；width*3>49152 时完全禁用，不支持多行历史或任意距离 LZ。32 B 固定开销对极小图占比高（例如 8×1 全黑码流 34 B 大于 24 B raw），本方案目标不是小图。
- QOI 颜色槽按逐变化像素依赖维护（与 rgb.ps1 一致），比无状态像素级编码器有固定状态成本；同长时偏好 GW8 是确定性决策，不改变字节，只影响码流模式分布。
- 畸形码流在快路径 CRC 失败时返回 ERR_PAYLOAD_CRC；若长度关系不满足而走文法定界回退，截断/尾随/语义错误的具体错误码优先级不是规范承诺，但任何畸形输入均被拒绝且不会越界写。头部字段损坏在 header CRC 通过前不信任。
- 本轮未执行 git add/commit/stage；所有原始码流/raw/中间 CSV 保持在 ignored bin/，results/ 中只有派生文本汇总与最终 CSV。

## 9. 复现命令（WSL）

在仓库工作树根目录执行（g++ 16.2.1、Python 3.14）：

    bash research/qoi-next/rgb8/build.sh
    bash research/qoi-next/rgb8/run_all.sh

run_all.sh 会重跑单测（O2 + ASan/UBSan）、独立 rgb8_ref、105 条 measure、CLI smoke、主集汇总；若 round8 证据与 raw 存在，也会自动跑 prepare/measure/ref/summarize round8。主集实际码流物化与 SHA-256 清单可单独执行：

    bin/qoi-next-research/build-rgb8/rgb8_dump bin/qoi-next-research/review-rate7/rgb.csv research/qoi-next/rate8/results/streams.csv research/qoi-next/rate8/results/holdout_actual.csv bin/qoi-next-research/build-rgb8/streams_rgb24 bin/qoi-next-research/data/round6/raw bin/qoi-next-research/data/round7/raw
    python3 research/qoi-next/rgb8/make_stream_manifest.py --rgb-csv bin/qoi-next-research/review-rate7/rgb.csv --stream-dir bin/qoi-next-research/build-rgb8/streams_rgb24

CLI 示例：

    bin/qoi-next-research/build-rgb8/rgb8_cli encode <width> <height> <raw> <stream.rgb8>
    bin/qoi-next-research/build-rgb8/rgb8_cli decode <stream.rgb8> <out.raw>
    bin/qoi-next-research/build-rgb8/rgb8_cli roundtrip <width> <height> <raw> <stream.rgb8>
    bin/qoi-next-research/build-rgb8/rgb8_cli info <stream.rgb8>
