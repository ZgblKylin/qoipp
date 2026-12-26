# YUV8 I420 完整单遍编解码器第八轮实测报告

本轮实现真实、完整、无损的 I420 研究码流 YUV8，并验证其与 `review-rate7/i420.csv` 的 `up` 列逐字节一致。主集 175 条全部满足往返字节一致、实际字节数等于 `up`、载荷位数等于独立 oracle；169/175 严格小于 QOY，总字节 419,488,078 B 对 527,679,088 B，节省 108,191,010 B（20.5032%，比值 0.794968）。新增 round8 留出集 59/59 严格小于 QOY，总字节 176,862,032 B 对 217,455,550 B，节省 40,593,518 B（18.6675%）。本轮没有实现 AVX2、NEON 或 CUDA 路径，只保留简单标量速度基线。

## 1. 输入与参照

主集来自 `bin/qoi-next-research/review-rate7/i420.csv` 的 175 条 I420：round6 118 条（`streams.csv`）与 round7 57 条（`holdout_actual.csv`），原始文件位于 ignored 的 `bin/qoi-next-research/data/round6/raw` 与 `bin/qoi-next-research/data/round7/raw`。`ref` 列与两份元数据中的参照均为 QOY（`streams.csv` 的 `alt_codec=qoy`、`holdout_actual.csv` 的 `upstream=qoy`），逐项已核对等于 `i420.csv` 的 `ref`；本报告不与 QOI 的 RGB24 字节数混比。

round8 留出集来自 `research/qoi-next/round8-holdout/results/dataset_items.csv` 与 `upstream_baseline.csv`，仅使用其中 `layout=i420` 的 59 条，原始文件位于 ignored 的 `bin/qoi-next-research/data/round8/raw`。其上游参照同样为 QOY I420；59 条 raw 的大小和 SHA-256 均与 `dataset_items.csv` 的 `i420_bytes`、`i420_sha256` 一致。

## 2. 码流与实现

码流格式由 [FORMAT.md](FORMAT.md) 完整定义：20 B 头 + 12 B 尾共 32 B 固定开销，位流在字节内最低位优先，Y、U、V 三平面按行顺序编码；完整 16 样本块在定宽 8 档（0、2…8 bit）与 Rice k=0…6 中选最短；行内零残差完整块按 4 bit 零标签或 13 bit RUN 分段；非零完整块仅在 `y > 0` 且 `H_U + 5 < H_L` 时选择 UP，其余情况为 LEFT；短尾按 8 bit 原值写出。定宽与 Rice 并列时选定时宽，UP 与 LEFT 并列时选用 LEFT。头含 `QNY8`、版本、布局、flags、reserved、宽、高、`raw_size`；尾含 `payload_bits`、`total_bytes` 与覆盖前序全部字节的 CRC-32。

实现位于 [yuv8_codec.hpp](src/yuv8_codec.hpp) 与 [yuv8_tool.cpp](src/yuv8_tool.cpp)。编码器只通过 `RowSource` 顺序取行，按 `Y → U → V` 读取每行一次，只保留两条 `w` 字节行缓冲与 64 KiB 固定输出缓冲；头先写，随后逐块写载荷，最后写尾，不回填、不预扫描。解码器同样只保留两条行缓冲，校验 `truncated_stream`、`length_mismatch`、`crc_mismatch`、头字段、尺寸与容量限制、`truncated_payload`、`up_on_first_row`、`illegal_nested_tag`、`run_crosses_row`、`overlong_unary`、`u_out_of_range`、`bit_length_mismatch`、`nonzero_padding` 等错误。默认容量限制为 `max_dimension=65536`、`max_raw_bytes=256 MiB`。

UP 的载荷是相对上一行同位置样本重新计算的 16 个残差 `uU`，其后接一个标准 GH16 块；UP 前缀为 5 bit（`1111` 后接 `1`），因此上行全等的零残差块代价为 `5 + 4 = 9` bit，不包含 `i420.ps1` 的 5 bit COPY 快捷路径；本格式也不实现 `span` 跨行零块合并。

## 3. 主集 175 条实际结果

全部 175 条均用真实码流完成编码与解码：`roundtrip_exact=175/175`、`decoded_len=175/175`、`byte_match=175/175`（实际码流字节数等于 `i420.csv` 的 `up`）、`bits_match=175/175`（实际 `payload_bits` 等于独立 oracle 的 `up` 位数）、`oracle_columns=175/175`（独立 oracle 复算的 `gh16`、`run`、`up`、`copy`、`spanBits`、`span` 六列全部匹配 `i420.csv`）、`single_pass=175/175`、`decode_stats=175/175`。

独立 oracle 按 `i420.ps1` 的 `res[2]` 口径独立累计：零残差完整块按 `Run(n)`；其余完整块按 `Run(n) + min(H_L, H_U + 5)`；短尾按 `8*rem`；每行结束冲刷 `Run(n)`。这与实际编码器按标签写出的位数逐位相同，而不只是字节取整后相等。

| 组 | 项 | 胜出 | QOY 总字节 | YUV8 总字节 | Δ（YUV8−QOY） | 节省比例 | YUV8/QOY |
|---|---:|---:|---:|---:|---:|---:|---:|
| auto | 70 | 70 | 219,899,374 | 169,020,405 | -50,878,969 | 23.1374% | 0.768626 |
| win | 16 | 11 | 6,711,626 | 5,463,664 | -1,247,962 | 18.5940% | 0.814060 |
| hscreen | 16 | 16 | 26,568,310 | 21,340,452 | -5,227,858 | 19.6770% | 0.803230 |
| game | 16 | 16 | 46,265,885 | 34,664,331 | -11,601,554 | 25.0758% | 0.749242 |
| hgame | 16 | 16 | 45,293,072 | 33,694,267 | -11,598,805 | 25.6083% | 0.743917 |
| photo | 16 | 16 | 75,234,192 | 63,984,318 | -11,249,874 | 14.9531% | 0.850469 |
| hphoto | 24 | 23 | 106,926,985 | 90,723,261 | -16,203,724 | 15.1540% | 0.848460 |
| hwin | 1 | 1 | 779,644 | 597,380 | -182,264 | 23.3778% | 0.766222 |
| **合计** | **175** | **169** | **527,679,088** | **419,488,078** | **-108,191,010** | **20.5032%** | **0.794968** |

按轮次：round6 118 条、113 条胜出、273,132,718 B 对 348,111,077 B（-21.5386%）；round7 57 条、56 条胜出、146,355,360 B 对 179,568,011 B（-18.4959%）。分组与轮次的机器可读结果分别在 [main_groups.csv](results/main_groups.csv)、[main_rounds.csv](results/main_rounds.csv)。

### 3.1 未胜出的 6 条

严格小失败集恰为 `win07`、`win08`、`win09`、`win10`、`win12`、`hphoto01`，与 review-rate7 一致；其余 169 条均严格小。

| id | 组 | QOY | YUV8 | 超出字节 | 超出比例 |
|---|---|---:|---:|---:|---:|
| win07 | win | 146,026 | 146,589 | 563 | 0.386% |
| win10 | win | 106,113 | 107,219 | 1,106 | 1.042% |
| win12 | win | 109,442 | 111,167 | 1,725 | 1.576% |
| win09 | win | 77,348 | 79,880 | 2,532 | 3.274% |
| win08 | win | 51,024 | 58,890 | 7,866 | 15.416% |
| hphoto01 | hphoto | 74,142 | 82,661 | 8,519 | 11.490% |

胜出项中最小绝对节省为 `win02` 的 3,271 B（4.2961%），最小相对节省为 `hphoto20` 的 2.9352%（69,035 B），最大相对节省为 `hgame08` 的 32.3621%（893,636 B）。逐流明细在 ignored 的 `bin/qoi-next-research/build-yuv8/results/verify.csv`，未胜出条目汇总在 [main_losers.csv](results/main_losers.csv)。

### 3.2 模式与令牌统计

175 条共 81,317,906 个完整 16 样本块：LEFT 45,272,211（定宽 4,562,972、Rice 40,709,239），UP 21,540,385（定宽 6,935,912、Rice 14,604,473），行内零残差块 14,505,310。零残差段 3,632,689 个：短零标签 4,172,488 个、13 bit RUN 令牌 788,235 个；其中 256 块单令牌为 0 个，单段最长 239 块，尚未触及 256 分块上限。短尾块 132,946 个，共 1,077,280 个原值字节。满足 `H_U + 5 == H_L` 而按规则选择 LEFT 的候选块共 1,825,376 个。完整分标签/分 k 计数在 [main_mode_summary.csv](results/main_mode_summary.csv)。

### 3.3 单遍与内存审计

175/175 条通过单遍审计：`rows_read == rows_encoded == expected_rows`；`bytes_read == raw_bytes`，每个原始字节恰好读取一次；单次读取长度不超过行宽 `w`（亮度行）或色度行宽；头在读取任何行之前写出，尾在全部行编码完成后写出；首写为 20 B 头，末写为 12 B 尾；输出只追加，没有 seek/回写接口。行缓冲为 `2*w` 字节（本语料最大 15,282 B 对应 `w=7641`），输出写缓冲固定 64 KiB，码流不依赖整图预扫描或回填。

`trace.csv` 给出 175 条的逐流审计字段；`win07` 的逐事件日志在 ignored 的 `bin/qoi-next-research/build-yuv8/results/trace_events_win07.csv`，共 3,330 个事件，依次从 `header` 开始、经过 1,664 行的 `read_row`/`encoded_row`、以 `tail` 结束，末尾 `bytes_written=146,589` 与该条实际码流字节数一致。

## 4. 边界与异常输入验证

正边值与布局测试见 [boundary_summary.csv](results/boundary_summary.csv)，共 917 项检查全部通过：`unit` 277（`widthOf` 全阈值、全部差值 `-128…127` 的 ZigZag 往返）、`fixed_width` 135（含 `u=1,2,3,4,7,8,15,16,31,32,63,64,127,128,255` 的宽度转折与 `fixed` 平局优先；标签 0 由 UP 零残差用例覆盖）、`rice` 63（k=0…6 各自唯一胜出的构造残差块）、`run` 211（n=1、2、3、4、5、255、256、257、260、511、512；中断后继续、行末重置、短尾前冲刷）、`up` 56（上行全等 9 bit、LEFT 零块 RUN 优先、平局 `65 == 60 + 5` 选 LEFT、严格胜 1 bit `123 vs 117 + 5` 选 UP、首行仅 LEFT）、`odd_geometry` 160（16 种奇数宽高组合，含 1×1、17×5、33×7、47×6）、`layout` 15（魔数、版本、布局、flags、reserved、宽高、raw_size、总长、payload_bits、CRC、32 B 开销与公式）。

负向测试见 [errors_summary.csv](results/errors_summary.csv)，共 5,664 项全部通过。合成流 2,514 项：对 276 B 合法流穷举 276 个前缀截断、6 种尾随追加、2,208 次逐 bit 翻转，以及 24 项 CRC 修复后的定向结构错误；定向项覆盖 `bad_magic`、`bad_version`、`unsupported_layout`、`unsupported_flags`、`bad_reserved`、宽高为 0、`raw_size_mismatch`、CRC 字段翻转、未修复 CRC 的载荷翻转、`payload_bits ±1`、`payload_bits +8`、`total_bytes -1`、`nonzero_padding`、`capacity_exceeded`、`dimension_limit`、`up_on_first_row`、`illegal_nested_tag`、`run_crosses_row`（单块行与带短尾行）、`overlong_unary`、`u_out_of_range`、仅标签的 `truncated_payload`。真实流 3,150 项：175 条各做 7 个后缀截断位置（1,225）、追加 1 B（175）、10 个代表性位置的 1 bit 翻转（表头、版本、宽、raw_size、载荷首/中/尾、尾中三个字段，共 1,750），全部以预期错误拒绝，无漏检。

## 5. 标量速度基线

环境为 WSL2 Linux 6.18、Intel Core i9-9900K（16 逻辑 CPU）、g++ 16.2.1；编译参数 `-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow`，没有显式 SIMD 或 `-march=native`，运行在 `taskset -c 2`。对主集 175 条各预热 1 次后测 2 次，取逐流最小值；总原始输入 1,302,163,776 B。编码合计 52.500 s（24.803 MB/s），解码合计 28.946 s（44.986 MB/s）；逐流中位编码 25.360 MB/s、中位解码 48.033 MB/s。代表性 3840×2160 流 `auto_cam00_f00`（12,441,600 B 原始）编码 501.56 ms、解码 257.77 ms，即 24.806/48.266 MB/s。

该基线包含测试夹具的 `vector` 输出分配与内存拷贝，不包含磁盘 I/O，也不代表经过指令级或缓存优化的性能；结果汇总在 [bench_summary.csv](results/bench_summary.csv) 与 [bench_summary.json](results/bench_summary.json)，逐流数据在 ignored 的 `bin/qoi-next-research/build-yuv8/results/bench.csv`。

## 6. round8 新留出集实测

round8 留出集 59 条为 window 3、screen 16、game 16、photo 24；原始 I420 共 580,665,204 B，QOY I420 基线 217,455,550 B。59 条 raw 的尺寸、字节数与 SHA-256 均经 [round8_raw_sha_check.csv](results/round8_raw_sha_check.csv) 核对通过。数据中 30 条带 `has_alpha=1`（3 条 `alpha_varying=1`），但本次 YUV8 只对给定的 I420 平面字节无损编解码，不包含 alpha 或 RGB24。

59/59 通过真实 roundtrip、`payload_bits == oracle_bits`、单遍审计与解码统计一致性；59/59 严格小于 QOY。

| 类别 | 项 | 胜出 | QOY 总字节 | YUV8 总字节 | Δ（YUV8−QOY） | 节省比例 | YUV8/QOY |
|---|---:|---:|---:|---:|---:|---:|---:|
| window | 3 | 3 | 1,950,046 | 1,564,533 | -385,513 | 19.7694% | 0.802306 |
| screen | 16 | 16 | 27,165,178 | 22,756,718 | -4,408,460 | 16.2283% | 0.837717 |
| game | 16 | 16 | 53,153,435 | 39,166,352 | -13,987,083 | 26.3145% | 0.736855 |
| photo | 24 | 24 | 135,186,891 | 113,374,429 | -21,812,462 | 16.1350% | 0.838650 |
| **合计** | **59** | **59** | **217,455,550** | **176,862,032** | **-40,593,518** | **18.6675%** | **0.813325** |

最小相对节省为 `r8screen11` 的 4.4166%（60,978 B），最大为 `r8photo23` 的 35.2662%（1,251,857 B）；没有未胜出项。逐流结果在 [round8_holdout.csv](results/round8_holdout.csv)，汇总在 [round8_summary.json](results/round8_summary.json)，类别与分组表在 [round8_categories.csv](results/round8_categories.csv)、[round8_groups.csv](results/round8_groups.csv)。实际码流在 ignored 的 `bin/qoi-next-research/build-yuv8/streams/round8/<id>.yuv8`（59 个，共 176,862,032 字节含全部 32 B 固定开销），SHA-256 清单在 [round8_streams_manifest.csv](results/round8_streams_manifest.csv) 与 `bin/qoi-next-research/build-yuv8/results/round8_streams.sha256`；`sha256sum -c` 通过。

## 7. 产物与复跑

主集实际码流共 175 个，位于 ignored 的 `bin/qoi-next-research/build-yuv8/streams/main/<id>.yuv8`，合计 419,488,078 B；SHA-256 与相对路径清单在 ignored 的 `bin/qoi-next-research/build-yuv8/results/main_streams_manifest.csv` 与 `bin/qoi-next-research/build-yuv8/results/main_streams.sha256`。清单逐项校验文件字节数等于 `verify.csv` 的 `encoded_bytes`，`sha256sum -c` 175/175 通过。独立复算可使用：`bin/qoi-next-research/build-yuv8/yuv8_tool encode --raw <raw> --width W --height H --out <stream>`，以及 `decode --stream <stream> --out <raw>`。

本轮文档与脚本位于 `research/qoi-next/yuv8/`：

- [FORMAT.md](FORMAT.md)：头尾字段、位序、GH16、RUN、UP 选择与解码校验的完整规范。
- [REPORT.md](REPORT.md)：本报告。
- [src/yuv8_codec.hpp](src/yuv8_codec.hpp)、[src/yuv8_tool.cpp](src/yuv8_tool.cpp)：码流实现与验证/基准工具。
- [src/run_all.sh](src/run_all.sh)、[src/analyze.py](src/analyze.py)、[src/make_manifest.py](src/make_manifest.py)：编译、逐项验证、聚合、码流导出与 SHA-256 清单。在仓库根执行 `bash research/qoi-next/yuv8/src/run_all.sh`（默认 CPU2、2 次计时重复）。
- [results/main_summary.json](results/main_summary.json)、[results/main_groups.csv](results/main_groups.csv)、[results/main_rounds.csv](results/main_rounds.csv)、[results/main_losers.csv](results/main_losers.csv)、[results/main_mode_summary.csv](results/main_mode_summary.csv)、[results/bench_summary.csv](results/bench_summary.csv)、[results/validation_summary.json](results/validation_summary.json)、[results/ENV.txt](results/ENV.txt)：主集与验证的机器可读汇总。
- [results/round8_holdout.csv](results/round8_holdout.csv)、[results/round8_summary.json](results/round8_summary.json)、[results/round8_categories.csv](results/round8_categories.csv)、[results/round8_groups.csv](results/round8_groups.csv)、[results/round8_mode_stats.csv](results/round8_mode_stats.csv)、[results/round8_trace.csv](results/round8_trace.csv)、[results/round8_raw_sha_check.csv](results/round8_raw_sha_check.csv)、[results/round8_streams_manifest.csv](results/round8_streams_manifest.csv)、[results/round8_streams.sha256](results/round8_streams.sha256)：round8 留出集的实际结果与校验。

ignored 的 `bin/qoi-next-research/build-yuv8/results/` 保存逐流与逐检查原始数据：`verify.csv`、`mode_stats.csv`、`trace.csv`、`trace_events_win07.csv`、`boundary.csv`、`errors.csv`、`errors_actual.csv`、`bench.csv`、`main_streams_manifest.csv`、`main_streams.sha256`、`round8_streams_manifest.csv`、`round8_streams.sha256` 及编译/运行日志；`bin/qoi-next-research/build-yuv8/streams/main/` 与 `streams/round8/` 保存 175 + 59 条实际码流。

## 8. 局限

- 这是研究码流原型，未接入 QOI/QOY 库、命令行或容器；不包含 RGB24、NV12、alpha 或透明合成语义，不能把 round8 中带 alpha 的素材称为 alpha 无损。
- 固定头尾开销为 32 B；`payload_bits` 与 `total_bytes` 为 32 bit，因此载荷最多 536,870,911 B，整帧总长上限受 32 bit 约束；默认编码/解码限制为 `max_dimension=65536`、`max_raw_bytes=256 MiB`，超出返回 `dimension_limit` 或 `capacity_exceeded`。
- 内存特性是单遍、双行缓冲与固定输出缓冲；验证夹具仍把整条 raw 与整条码流放入内存，未做文件流到文件流的常驻内存峰值测量，也未做长时间大样本稳定性或模糊测试器级覆盖。
- 速度只提供标量基线：未做指令级、缓存、多线程或分配器优化，未实现 AVX2、NEON、CUDA，不能据此判断性能路线收益。
- 主集仍有 6 条大于 QOY（win07/08/09/10/12、hphoto01），本格式不包含 COPY/span；round8 的 59/59 胜出是最小 4.42% 的单留出集结果，不能外推为对所有新素材的保证。
