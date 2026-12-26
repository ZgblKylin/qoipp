# YUV9 三开关完整码流第九轮实测报告

本轮实现完整、无损、可开关的 I420 研究码流 YUV9（`QNY9` v2），包含短尾 GH（`SHORT_TAIL_GH`）、标签 14 截断 Rice（`TAG14_TRUNCATED_RICE`）与整行 COPY（`ROW_COPY`）三个独立开关。306 条数据的八种 flags 组合共 2,448 次真实编码→解码全部完成；六列实际字节与 `review-rate8/i420.csv` 逐条一致，所有 flags 的实际 `payload_bits` 与独立 oracle 一致。最终三项全开 `tailTagRow`（flags=7）总计 600,720,356 B，对 QOY 759,204,270 B 节省 158,483,914 B（20.8750%），306/306 严格小于 QOY。

全部 306 条 `tailTagRow` 实际码流与 SHA-256 清单已落盘 ignored 的 `bin/qoi-next-research/build-yuv9/streams/tailTagRow/` 与 `bin/qoi-next-research/build-yuv9/results/tailTagRow_streams_manifest.csv`、`tailTagRow_streams.sha256`（306/306 校验通过）。另外按 lead 的补充安排，round9-newdata 的 14 条新视频 I420 帧单独跑了 flags=7 实际码流，14/14 往返无误且 14/14 小于 QOY，**没有混入 306 总表**。

## 1. 输入与对账口径

主表来自 `bin/qoi-next-research/review-rate8/i420.csv`（306 条）：主集 175（round6 118 + round7 57）、round8 留出 59、合成 UI 72。四个 raw 根目录 `bin/qoi-next-research/data/{round6/raw,round7/raw,round8/raw,round8/ui_control/raw}` 实际文件数分别 118、57、59、72，共 306，与表内条数一致；全部 raw 大小与几何计算的 I420 字节数核对通过。306 条原始数据总共 1,993,420,980 B，QOY 总计 759,204,270 B。`base` 列在本表复算为 606,982,504 B，与第八轮 YUV8 的 175+59+72 总计一致。

评审脚本 `bin/qoi-next-research/review-rate8/i420.ps1` 的六列与 YUV9 flags 对应关系为：`base=0`、`tail=1`、`tailTag=3`（短尾 GH 与标签 14 同时启用）、`tailTagRow=7`、`rowOnly=4`、`tailRow=5`。`tagOnly=2` 与 `tagRow=6` 不在 CSV 六列内；本轮仍然实现了它们并跑了完整 306 实际矩阵，只与独立 oracle 位数对账。完整语法与头尾字段见 [FORMAT.md](FORMAT.md)。

## 2. 主矩阵：八配置全量实际码流

每个配置对 306 条各做真实编码→解码；每条校验 `payload_bits == oracle bits`、`实际字节 == 32 + ceil(bits/8)`、解码后与原始 raw 字节一致、逐行单遍审计及编解码统计一致。所有配置均为 306/306 通过；六列配置还逐条等于 `review-rate8/i420.csv` 的对应列。

| mask | 配置 | i420.csv 列 | 实际总字节 | Δ（YUV8−QOY） | 节省比例 | YUV8/QOY | 胜/负 | 旧候选回退数 | 回退增量字节 |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|
| 0 | base | base | 606,982,504 | -152,221,766 | 20.0502% | 0.799498 | 294 / 12 | 0 | 0 |
| 1 | tail | tail | 605,627,091 | -153,577,179 | 20.2287% | 0.797713 | 299 / 7 | 0 | 0 |
| 2 | tagOnly | 无（可选） | 602,158,958 | -157,045,312 | 20.6855% | 0.793145 | 304 / 2 | 4 | 993 |
| 3 | tailTag | tailTag | 600,802,996 | -158,401,274 | 20.8641% | 0.791359 | 305 / 1 | 4 | 993 |
| 4 | rowOnly | rowOnly | 606,811,050 | -152,393,220 | 20.0728% | 0.799272 | 302 / 4 | 244 | 101,607 |
| 5 | tailRow | tailRow | 605,544,456 | -153,659,814 | 20.2396% | 0.797604 | 302 / 4 | 196 | 79,884 |
| 6 | tagRow | 无（可选） | 601,987,517 | -157,216,753 | 20.7081% | 0.792919 | 306 / 0 | 32 | 8,802 |
| 7 | tailTagRow | tailTagRow | 600,720,356 | -158,483,914 | 20.8750% | 0.791250 | 306 / 0 | 26 | 6,947 |

表中「旧候选回退数」指该配置实际字节数大于同一流的 `base`（YUV8 现行候选）的流数，「回退增量字节」是这些流超出的字节总和。相对 `base`，短尾单独节省 1,355,413 B；再启用标签 14 节省 4,824,095 B；最后加整行 COPY 只净节省 82,640 B；三项全开相对 `base` 共节省 6,262,148 B（1.03% 的 base 总量）。三项全开的总节省相对 QOY 为 158,483,914 B（20.8750%）。

### 2.1 按数据集的字节与胜负

| 配置 | 主集 175 条（字节 / 胜） | round8 59 条（字节 / 胜） | UI 72 条（字节 / 胜） | 合计（字节 / 胜） |
|---|---:|---:|---:|---:|
| base | 419,488,078 / 169 | 176,862,032 / 59 | 10,632,394 / 66 | 606,982,504 / 294 |
| tail | 418,647,887 / 174 | 176,346,810 / 59 | 10,632,394 / 66 | 605,627,091 / 299 |
| tailTag | 416,367,848 / 174 | 174,469,157 / 59 | 9,965,991 / 72 | 600,802,996 / 305 |
| tailTagRow | 416,375,006 / 175 | 174,472,953 / 59 | 9,872,397 / 72 | 600,720,356 / 306 |
| rowOnly | 419,437,375 / 174 | 176,834,879 / 59 | 10,538,796 / 69 | 606,811,050 / 302 |
| tailRow | 418,655,048 / 174 | 176,350,612 / 59 | 10,538,796 / 69 | 605,544,456 / 302 |

可选的 `tagOnly`：主集 417,208,349 / 173、round8 174,984,618 / 59、UI 9,965,991 / 72，合计 602,158,958 / 304；`tagRow`：主集 417,157,655 / 175、round8 174,957,465 / 59、UI 9,872,397 / 72，合计 601,987,517 / 306。完整八配置的分数据集明细在 [ablation_by_dataset.csv](results/ablation_by_dataset.csv)。

行 COPY 的效果在数据集间不一致：单项 `rowOnly` 相对 `base` 在主集、round8、UI 分别回退 158、50、36 条；但全开 `tailTagRow` 相对 `base` 的主集 175 条全胜，round8 59 条全胜。相对不做行 COPY 的 `tailTag`，加入行 COPY 让主集和 round8 分别多 7,158 B 与 3,796 B，让 UI 少 93,594 B（合起来净少 82,640 B）。这说明 COPY 行的成本与收益依赖素材结构，而不是无条件改进；逐图自行选择 base/new 并未计入信令，本轮不做这种事后挑选。

### 2.2 旧候选回退与失败项

旧候选回退（相对 `base`）按数据集：`tailTag` 仅主集 4 条（共多 993 B）；`tailTagRow` 主集 18 条（多 4,983 B）、round8 8 条（多 1,964 B）、UI 0 条，共 26 条（多 6,947 B）；`rowOnly` 244 条（101,607 B）；`tailRow` 196 条（79,884 B）；`tagRow` 32 条（8,802 B）。`tailTagRow` 的最大单条回退是 `auto_cam03_f01` 的 +767 B（相对 base +0.033%）；全部 26 条回退的详情在 [regressions_vs_base.csv](results/regressions_vs_base.csv)（含所有八配置的全部回退记录）。

相对 QOY 的失败项：`base` 12 条 = 主集旧六条（win07/08/09/10/12、hphoto01）加 UI 的 uic000/008/016/024/032/040；`tail` 7 条 = hphoto01 加 UI 六条；`tagOnly` 与 `tailTag` 各只剩 hphoto01（多 2,797 B，+3.77%）；`rowOnly` 与 `tailRow` 各 4 条 = hphoto01、uic024、uic032、uic040；`tagRow` 与 `tailTagRow` 为 306/306 胜出。完整失败项表在 [losses_vs_qoy.csv](results/losses_vs_qoy.csv)。

相对 QOY 余量（最小胜出项 / 最接近失败的失败项）：

| 配置 | 最小胜出余量 | 最接近 QOY 的失败项 |
|---|---|---|
| base | win02 +3,271 B（4.2961%） | uic016 超出 361 B（0.4009%） |
| tail | win09 +1,108 B（1.4325%） | uic016 超出 361 B（0.4009%） |
| tagOnly | uic008 +9,728 B（11.4828%） | hphoto01 超出 2,797 B（3.7725%） |
| tailTag | uic008 +9,728 B（11.4828%） | hphoto01 超出 2,797 B（3.7725%） |
| rowOnly | win09 +1,093 B（1.4131%） | uic024 超出 1,945 B（2.3766%） |
| tailRow | uic000 +2,658 B（3.4096%） | uic024 超出 1,945 B（2.3766%） |
| tagRow | hphoto01 +376 B（0.5071%） | 无 |
| tailTagRow | hphoto01 +376 B（0.5071%） | 无 |

所有配置的全部指标（最小胜出、总分、回退、各数据集）在 [ablation_summary.csv](results/ablation_summary.csv) 与 [ablation_summary.json](results/ablation_summary.json)。

## 3. hphoto01 与五个窗口的翻转

六列的逐流实际字节（含 `qoy` 与各列，另有可选 `tagOnly/tagRow` 的 [focus_transitions.csv](results/focus_transitions.csv)）：

| id | QOY | base | tail | tailTag | tailTagRow | rowOnly | tailRow | 翻转到 < QOY 的配置 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| hphoto01 | 74,142 | 82,661 | 82,661 | 76,939 | 73,766 | 79,487 | 79,487 | 仅 tagRow / tailTagRow（376 B） |
| win07 | 146,026 | 146,589 | 139,030 | 117,027 | 111,674 | 136,840 | 133,677 | tail 起全部 |
| win08 | 51,024 | 58,890 | 40,426 | 36,153 | 32,357 | 47,449 | 36,630 | tail 起全部 |
| win09 | 77,348 | 79,880 | 76,240 | 62,304 | 59,868 | 76,255 | 73,804 | tail 起全部 |
| win10 | 106,113 | 107,219 | 103,578 | 85,343 | 83,202 | 104,061 | 101,436 | tail 起全部 |
| win12 | 109,442 | 111,167 | 104,621 | 86,085 | 83,819 | 106,028 | 102,356 | tail 起全部 |

五个窗口在只开短尾（`tail`）时就从落后 QOY 翻为领先，后续标签 14 与行 COPY 继续缩小字节；只有 `hphoto01` 在 `tail` 与 `tailTag` 仍落后（tailTag +2,797 B），必须再加整行 COPY 的 `tailTagRow` 才以 73,766 B 对 QOY 74,142 B 首次胜出（+376 B，0.5071%）。`rowOnly`/`tailRow` 对 hphoto01 都不足以翻转；标签 14 的单独贡献显示于 `tagOnly`（hphoto01 76,939 仍大），行 COPY 的贡献显示于 `tagRow`/`tailTagRow`。

## 4. 短尾余数 1–15 覆盖

306 条几何中所有短尾块（按样本数 n=1…15）统计如下；每一条都通过 oracle 与 CSV 的 `rawTailBytes`、`tailCodeBits` 合计校验：

| n | 主集 | round8 | UI | 合计 |
|---:|---:|---:|---:|---:|
| 1 | 1,435 | 722 | 0 | 2,157 |
| 2 | 6,042 | 1,395 | 0 | 7,437 |
| 3 | 9,790 | 2,923 | 0 | 12,713 |
| 4 | 7,404 | 4,000 | 0 | 11,404 |
| 5 | 8,844 | 4,588 | 0 | 13,432 |
| 6 | 7,248 | 2,249 | 0 | 9,497 |
| 7 | 0 | 2,432 | 0 | 2,432 |
| 8 | 45,661 | 34,394 | 0 | 80,055 |
| 9 | 3,910 | 0 | 0 | 3,910 |
| 10 | 7,896 | 3,919 | 0 | 11,815 |
| 11 | 2,929 | 1,698 | 0 | 4,627 |
| 12 | 19,333 | 9,598 | 0 | 28,931 |
| 13 | 5,044 | 2,734 | 0 | 7,778 |
| 14 | 3,308 | 2,432 | 0 | 5,740 |
| 15 | 4,102 | 4,577 | 0 | 8,679 |
| **合计** | **132,946** | **77,661** | **0** | **210,607** |

UI 72 条的所有宽高及色度宽均为 16 的倍数，因此余数覆盖为 0；主集与 round8 合计覆盖全部 n=1…15（主集 n=7 为 0，由 round8 的 2,432 个补足），总计 210,607 个短尾块。行级属性 oracle 汇总：`rawTailBytes=1,745,460`、`tailCodeBits=3,120,390`、`sameRows=26,584`、`totalRows=1,004,616`；306/306 条全部等于 CSV。边界合成测试对每个 n=1…15 都遍历八个 flags（1,080 项检查）并单独测试零残差尾、短尾 UP 与行 COPY 跳过。完整直方图在 [tail_histogram.csv](results/tail_histogram.csv)，独立 oracle 逐流结果在 ignored 的 `bin/qoi-next-research/build-yuv9/results/oracle_bits.csv`。

## 5. 独立 oracle、单遍 trace、内存与版本拒绝

独立 oracle 逐位复算 `review-rate8/i420.ps1` 的口径（`Cost` 的旧 k=6 与 `lim` 标签 14 两个通道、短尾按 n 计算、行 COPY 前后比较）：306/306 的六列字节、`rawTailBytes`、`tailCodeBits`、`sameRows`、`totalRows` 全匹配（`oracle: cases=306 six_columns_match=306 attr_match=306`）。每个 flags 配置实际编码的 `payload_bits` 又与 oracle 的该 mask 位数 306/306 相同，因此不是只靠字节取整相等。

单遍 trace：全部 8 配置 ×306 条 = 2,448 次编码均满足 `rows_read == rows_encoded == expected_rows`、`bytes_read == raw_bytes`、单次读取不超过行宽 `w`；头在首行读取前写、尾在全部行编码后写；首写 20 B、末写 12 B，输出只追加。逐流审计列在 `bin/qoi-next-research/build-yuv9/results/matrix_flags_0.csv` … `matrix_flags_7.csv`，全部 `single_pass_ok=1`、`decode_stats_match=1`。`ROW_COPY` 的比较在已缓存当前行与上一行之间完成，编码器没有回读 `RowSource`；源读取总量等于 raw 大小。`hphoto01` 的 flags=7 逐事件日志在 ignored 的 `trace_events_hphoto01_flags7.csv`：4,802 个事件（1 个头 + 2,400 行 × 读/编码 + 1 个尾），末事件 `bytes_written=73,766` 等于实际流长。

内存：编码器只保留两条行缓冲，每条 `w` 字节（最大 `w=7641`，即 `2*w=15,282` B）与固定 64 KiB 载荷写缓冲；没有整图工作缓冲，内存随 `w` 线性而不随像素总数增长。解码器同样两条 `w` 字节行缓冲与顺序输出。输入 raw 与输出码流在测试夹具中以 `vector` 持有，未做常驻文件流峰值 RSS 测量。本轮只给结构与逐流审计，不提供速度基准；SIMD、CUDA、LZ4 均未触碰。

版本/语法拒绝见 [version_reject.csv](results/version_reject.csv)（4 项全通过）：用只读旧源码编译的 `yuv8_tool_legacy` 解码 `QNY9` 样本以 `bad_magic` 拒绝（rc=2）；YUV9 解码器对旧 `QNY8` v1 流同样以 `bad_magic` 拒绝（rc=2）；旧 YUV8 编码器可正常生成旧流（冒烟 rc=0）；YUV9 解码器接受同文件版本的新流（`uic000` flags=7，rc=0）。`errors` 中另有 `old_yuv8_magic`、`bad_version` 等定向项，全部通过。

边界测试 [boundary_summary.csv](results/boundary_summary.csv)：2,510/2,510 通过。分项：`unit` 272、`tail_all_masks` 1,080（n=1…15 × flags 0…7 全部真实往返）、`tail_zero` 300、`tail_up` 420（n=1…15 的短尾 UP 与行 COPY 跳过）、`tag14` 38（规范 `u=4` 转义可解、`u<4` 四种非规范均拒绝、嵌套非规范、截断转义、旧 k=6 与标签 14 替换）、`row_copy` 49（同/异行、首行豁免、手工 25-bit 行位流）、`flags_matrix` 336（6 种几何 × 8 flags）、`layout` 15（`QNY9`/v2/flags/CRC/头尾偏移）。负向 [errors_summary.csv](results/errors_summary.csv)：2,504/2,504 通过，含小 flags=7 流穷举 274 个前缀截断、2,192 次逐 bit 翻转、6 种尾随追加，以及 32 项定向结构错误（魔数/版本/布局/未知 flags/保留位/尺寸/raw_size/CRC/载荷位翻转/bit_length/非零 padding/容量/dimension/illegal_nested_tag/up_on_first_row/run_crosses_row/overlong_unary/u_out_of_range/非规范 tag14/截断 tag14 等）。

## 6. round9-newdata 补充留出（14 条，独立且不混入 306）

按 lead 的补充安排，在 306 主验收之后读取 `research/qoi-next/round9-newdata/results/video_items.csv` 与 `video_upstream_baseline.csv`，对其中 14 条 I420 新视频帧（8 条 `screen_recording`，842×1050；6 条 `pelican_test_4k`，3840×2160）单独以 flags=7 做真实编码→解码。这是独立新来源（非 auto、非照片、非前两轮素材），**不计入 306 总表，也未混入本报告前文的 306 汇总**。

实测 14/14 roundtrip 字节一致、14/14 `payload_bits == oracle_bits`、14/14 单遍审计通过；对 QOY I420 的 14/14 严格小、0 相等、0 大于。原始 I420 共 85,258,800 B，QOY 23,635,989 B，YUV9 18,207,831 B，Δ = -5,428,158 B，节省 22.9656%，比值 0.770344。

| 来源 | 项 | 胜出 | QOY 总字节 | YUV9 总字节 | Δ | 节省比例 |
|---|---:|---:|---:|---:|---:|---:|
| screen_recording | 8 | 8 | 1,192,117 | 986,217 | -205,900 | 17.2718% |
| pelican_test_4k | 6 | 6 | 22,443,872 | 17,221,614 | -5,222,258 | 23.2681% |
| **合计** | **14** | **14** | **23,635,989** | **18,207,831** | **-5,428,158** | **22.9656%** |

最小相对节省为 `r9v11` 的 13.8498%（682,087 B），最大为 `r9v08` 的 30.9668%（1,366,843 B）；14 条 raw 的 SHA-256 与 `video_items.csv` 的 `i420_sha256` 14/14 匹配。逐流在 [round9_newdata_flags7.csv](results/round9_newdata_flags7.csv)，汇总在 [round9_newdata_summary.json](results/round9_newdata_summary.json)，来源分组在 [round9_newdata_groups.csv](results/round9_newdata_groups.csv)，raw 校验在 [round9_newdata_raw_sha_check.csv](results/round9_newdata_raw_sha_check.csv)；实际码流 14 个在 ignored 的 `bin/qoi-next-research/build-yuv9/streams/round9_newdata_flags7/<id>.yuv8`，SHA 清单 `bin/qoi-next-research/build-yuv9/results/round9_newdata_streams_manifest.csv` 与 `round9_newdata_streams.sha256`（14/14 校验通过）。

## 7. 产物与复跑

文档与脚本在 `research/qoi-next/yuv9/`：

- [FORMAT.md](FORMAT.md)：`QNY9` v2 头尾、flags、短尾 GH、标签 14、ROW_COPY 的完整位级规范与解码校验顺序。
- [src/yuv9_codec.hpp](src/yuv9_codec.hpp)、[src/yuv9_tool.cpp](src/yuv9_tool.cpp)：标量单遍码流与验证/矩阵/边界/错误/补充工具；旧 `research/qoi-next/yuv8/` 只读复用，未改动。
- [src/analyze.py](src/analyze.py)、[src/make_manifest.py](src/make_manifest.py)、[src/check_version_reject.py](src/check_version_reject.py)、[src/run_all.sh](src/run_all.sh)：聚合、码流 SHA 清单、版本拒绝检查与一键复跑。在仓库根执行 `bash research/qoi-next/yuv9/src/run_all.sh`。
- [results/ablation_summary.csv](results/ablation_summary.csv)、[results/ablation_summary.json](results/ablation_summary.json)、[results/ablation_by_dataset.csv](results/ablation_by_dataset.csv)：八配置总表、分数据集表与全部元数据。
- [results/focus_transitions.csv](results/focus_transitions.csv)、[results/tail_histogram.csv](results/tail_histogram.csv)、[results/regressions_vs_base.csv](results/regressions_vs_base.csv)、[results/losses_vs_qoy.csv](results/losses_vs_qoy.csv)：翻转、余数覆盖、旧候选回退与 QOY 失败项。
- [results/boundary_summary.csv](results/boundary_summary.csv)、[results/errors_summary.csv](results/errors_summary.csv)、[results/version_reject.csv](results/version_reject.csv)、[results/ENV.txt](results/ENV.txt)：边界、负向、版本拒绝与环境。
- [results/round9_newdata_flags7.csv](results/round9_newdata_flags7.csv)、[results/round9_newdata_summary.json](results/round9_newdata_summary.json)、[results/round9_newdata_groups.csv](results/round9_newdata_groups.csv)、[results/round9_newdata_raw_sha_check.csv](results/round9_newdata_raw_sha_check.csv)：补充留出 14 条。

ignored 的 `bin/qoi-next-research/build-yuv9/`：`yuv9_tool` 二进制、`yuv8_tool_legacy`；`results/oracle_bits.csv`、八个 `matrix_flags_0..7.csv`（每份 306 行逐流实际/期望/位数/CRC/账目统计/审计字段）、`boundary.csv`、`errors.csv`、`errors_actual.csv`、`trace_events_hphoto01_flags7.csv`、`tailTagRow_streams_manifest.csv`、`tailTagRow_streams.sha256`、`round9_newdata_streams_manifest.csv`、`round9_newdata_streams.sha256` 及编译/运行日志；`streams/tailTagRow/` 306 个实际码流共 600,720,356 B；`streams/round9_newdata_flags7/` 14 个实际码流。SHA-256 校验：`tailTagRow` 306/306、补充 14/14。CLI：`bin/qoi-next-research/build-yuv9/yuv9_tool encode --raw <raw> --width W --height H --flags N --out <stream>`，`decode --stream <stream> --out <raw>`。

## 8. 局限

- YUV9 是研究码流原型，未接入 QOI/QOY 库、命令行或统一容器；不包含 alpha、RGB24、NV12，也不提供与 QOY 的文件互操作。round9-newdata 的 14 条是独立补充，结论不能替代大样本或长期泛化验证。
- 全部结果来自真实编码→解码与逐流 oracle；行 COPY 在部分素材上带来轻微回退（详见 2.2 与 [regressions_vs_base.csv](results/regressions_vs_base.csv)），本轮没有实现逐流自动回退到 base（回退需要信令或外部选择，未计入字节）。
- 头尾固定 32 B；`payload_bits` 与 `total_bytes` 为 32 bit；默认 `max_dimension=65536`、`max_raw_bytes=256 MiB`，超过限制分别 `dimension_limit` 或 `capacity_exceeded`。
- 单遍与内存结论基于结构、审计与合成测试；未做常驻内存峰值测量、模糊测试器级覆盖或速度基准；按任务要求暂缓 SIMD/CUDA/LZ4 与纯性能优化。
- 本轮所有原始矩阵逐流 CSV、码流与编译物只位于 ignored 的 `bin/qoi-next-research/build-yuv9/`；`research/qoi-next/yuv9/results/` 只保存汇总、翻转焦点与补充摘要；未执行 git add/commit/stage。
