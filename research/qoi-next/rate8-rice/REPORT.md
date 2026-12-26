# 第七轮 P1：Rice 混合编码（GH16）与连续零块评估

- 任务：task-37（Timeline tree-044f6fa43d5db0ce，负责人 rice-estimate），2026-12-26。
- 性质：**P1 只做压缩率模型、独立复核与复杂度评估**，不是格式定稿，不改动 P0 的 W8/GW8 路线，不做 AVX2/NEON/CUDA 优化。
- 输入：review-rate6 的 sizes.csv、run-sizes.csv、REVIEW.md，以及 ignored 的 bin/qoi-next-research/data/round6/raw。
- 全部原始数据、编译物和运行日志都只写在 ignored 的 bin/qoi-next-research/rate8-rice/ 与既有 raw 目录；本目录只保留源码、汇总 CSV/JSON 和报告。

## 0. 结论摘要

1. **独立重算完全复现 review-rate6**：196 个布局流 × 13 个数值列（pixels、ref、base、noTags、full、W16、H16、W8、H8、GW16、GH16、GW8、GH8）逐项比较 mismatch=0；run-sizes 的 196 行 zero_blocks、R、GH16、ref、strictly_smaller 全部一致。用户给出的 **W8 133/196、GW8 157/196、GH16 174/196、GH16+连续零块 180/196** 及分组计数全部成立。
2. **GH16 的压缩收益来自 Rice 且覆盖面广**。去重 NV12 后的 166 个内容：ref 623,131,300 B → W8 618,494,532 B（−0.74%）→ GW8 570,870,604 B（−8.39%）→ GH16 516,331,446 B（−17.14%）→ GH16+run 513,701,231 B（−17.56%）。GH16 比 GW8 再少 54,539,158 B（相对 GW8 −9.55%）。固定宽度的 GW16 只有 96/166 胜出、−2.77%，说明增益主要来自逐块 Rice 选参。
3. **哪些 bucket 值得**：
   - W8/GW8 阶段真正值得先做的是 **车载 I420 的 W8**（70/70 胜、合计 −9.67%、最差帧仍 −5.16%）和 **照片 RGB24 的 GW8**（16/16、−15.97%、最差 −12.44%）。照片 I420 的 W8 12/16、合计 −2.29% 只是边际；游戏 I420 12/16、−5.28%；游戏 RGB24 的 GW8 11/16、−1.78%；窗口 I420 与 RGB24 的 W/GW 合计反而为负（+7.75%、+3.05%）。窗口只有逐项收益，不能整桶推。
   - GH16 把照片 I420 推到 16/16（−10.09%），游戏 I420 15/16（−17.19%），游戏 RGB24 14/16（−13.34%），窗口 I420 6/16（−0.25%）、窗口 RGB24 8/16（−7.18%），并让车载 I420 从 −9.67% 进一步到 −16.16%。相对 GW8，各桶再少约 7.2%–12.6%。
   - **连续零块只让窗口项翻盘**：GH16 → GH16+run 的 6 个新增胜出全部是窗口（win00/i420、win04/i420、win04/rgb24、win06/i420、win14/i420、win14/rgb24）；在其他桶只省 0.06%–0.36% 字节。最终窗口 I420 10/16（−7.37%）、窗口 RGB24 10/16（−15.13%）。
4. **复杂度代价是真实的**。唯一内容上的 88,396,050 个 16 样本块中，68,902,489 块（77.95%）选择 Rice，k=0 占全部块的 40.1%，所有 15 个非 run tag 都被实际使用。4-bit tag 的 16 个码字被 8 个定宽模式 + 7 个 Rice k + 1 个 run 完全占满，**没有 tag 余量**。标量原型（仅研究用）编码约比 W8 慢 2.26 倍、解码慢 2.30 倍；240 次载荷单 bit 翻转有 182 次（75.8%）静默解出错误数据；k=0、u=255 的合法最坏块达 4100 bit，是 16 样本原值 128 bit 的约 32 倍，需要显式上界与边界检查。
5. **明确建议**：
   - **P0 先做 W8/GW8 的真实编解码实测**，不要因为 GH16 的模型数字跳过它；也不要把 GH16 作为默认格式绑定进本轮交付。
   - **GH16 值得在 W8/GW8 实测通过后单独立一个 P1 标量编解码任务**：前提是压缩率仍是首位目标、W8/GW8 实测速度可接受、允许变长解码。先做完整码流/边界/误码保护的最小实现，不先做 SIMD/GPU。若 W8/GW8 实测已显示速度或复杂度余量不足，则 GH16 不值得继续。
   - **连续零块是 GH16 之后的附加实验，优先级最低**：它只解决窗口的一部分，且占用最后一个 tag；上述 GH16 的 P1 验证若不通过，run 也不必单独做。

## 1. 输入与独立口径

- 输入来自 research/qoi-next/realset/results/all_streams.csv（196 行：118 项内容、196 个布局流；包含 30 个由 I420 重排得到的 NV12 对照，去重后 166 个内容）和 screen.json 中 qoi-enc/qoy-enc 的 stream_bytes 作为 ref。refs.csv 由 [prepare_refs.ps1](src/prepare_refs.ps1) 只读导出到 ignored bin。
- 模型口径直接按 [review-rate6/REVIEW.md](../../../bin/qoi-next-research/review-rate6/REVIEW.md) 的文字定义独立实现为 [estimator.cpp](src/estimator.cpp)：不调用、不复制 [probe.ps1](../../../bin/qoi-next-research/review-rate6/probe.ps1) 或 [runs.ps1](../../../bin/qoi-next-research/review-rate6/runs.ps1)，也不读其内存变量。每条流的 base=旧几何编码器、noTags=去掉标签、full=1 B 标签补齐档位，均只作对照。
- 统一模型：行首 prev=0，按模 256 作有符号差分 d，ZigZag u=(d≥0 ? 2d : −2d−1)∈[0,255]；宽度 widthOf(u)=0 当 u=0，否则为覆盖 u 的最小 {2,3,4,5,6,7,8}。所有规则按行/块扫描：W8 对不足 8 样本的余量直接写 8 bit/样本（一个 16 列短块中仍先编码完整 8 样本块，余下 <8 样本写原值）；H16 的 16 样本短块整段写 8 bit/样本且不写 tag。标签与载荷连续按位打包，帧末补零到整字节；固定 32 B 帧头。
- W8：每 8 样本块用 3 bit tag 选择 0、2、3、4、5、6、7、8 bit 定宽模式，代价 3+8×w；无逐样本变长码。GW8 是 RGB24 先做可逆 (R−G, G, B−G) 模 256 的绿色差分后再走 W8，YUV 不变。
- GH16：每 16 样本块用 4 bit tag。8 个定宽模式（0、2、3、4、5、6、7、8；对应 tag 0..7）加 7 个 Rice（k=0..6；对应 tag 8..14），逐块取最短：
    u[i] = zigzag(int8(x[i] - prev)), m = OR u[i], w = widthOf(m)
    s[k] = sum_{i=0..15}(u[i] >> k), k=0..6
    fixed = 16*w
    rice[k] = 16*(1+k) + s[k]
    选择 4+min(fixed, rice[0..6])；代价相同则定宽优先，Rice 内低 k 优先
  Rice 单值码长 1+k+floor(u/2^k)：q=floor(u/2^k) 个 0、一个 1、再 k bit 余数。RGB24 的 GH16 用绿色差分；YUV 不变。短尾写原值 8 bit/样本且不写 tag。
- GH16+run（下述“精确位长”模型）：保留上述 15 个 tag，tag 15（0x0F）后接 8 bit 的“连续零块数−4”，表示 4..259 个连续零差分 16 样本块，代价恒为 12 bit；r<4 的零块仍各写 4 bit 的定宽 0 模式。连续零块的扫描顺序与 runs.ps1 的文字口径一致：RGB24 每行内按 x 每 16 列依次 R、G、B 块，行末结算；I420/NV12 每 2 行一组、x 每 32 列，先 Y 两行各两个 16 样本块，再 U、V 的 16 样本块，组末结算；遇到短尾、行末或组末必须结算；到 259 立即结算后继续计数。对 r∈[4,259]，一 段 run 的精确节省是 4r−12 bit（相对 GH16 的 r 个 4 bit 零块）。
- 标记：本报告把“GH16+连续零块”的精确字节数记为 **GH16run**（CSV 列 GH16run_bytes）。它不是 review-rate6 的 R 列（R 是由 GH16 字节与半字节节省做的保守近似），两者差别见第 4 节。

## 2. 独立复现结果

### 2.1 sizes 与 run-sizes 的逐项对账

- [compare_review_sizes.json](results/compare_review_sizes.json)：rows_compared=196，**mismatches=0**（196×13=2548 个数值全部相等）；差异明细 [compare_review_sizes.csv](results/compare_review_sizes.csv) 只有表头。
- [compare_review_runs.json](results/compare_review_runs.json)：rows_compared=196，mismatches=0，strict_diff=0；[compare_review_runs.csv](results/compare_review_runs.csv) 中 zeros_match=196、fields_match=196、strict_review=1 与 strict_exact=1 都是 180 行。R 与精确字节的差：0 B 有 154 行、+1 B（高估）有 42 行，合计只多 42 B；所有行的胜负与上游逐项一致，见第 4 节。
- 独立 estimator 输出与 review 的对应文件：[sizes_independent.csv](results/sizes_independent.csv)、[runs_independent.csv](results/runs_independent.csv)；逐列差异文件为空。执行环境见 [ENV.txt](results/ENV.txt)：WSL g++ 16.2.1、Python 3.14.10、宿主 i9-9900K，taskset -c 5；estimator 本身只做标量整数计算。

### 2.2 严格小于上游的流数（与 REVIEW.md 完全一致）

| 分组 | 流数 | base | noTags | full | W8 | GW8 | GH16 | GH16+run |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 车载 I420 | 70 | 0 | 44 | 2 | 70 | 70 | 70 | 70 |
| 照片 I420 | 16 | 0 | 0 | 0 | 12 | 12 | 16 | 16 |
| 照片 RGB24 | 16 | 0 | 1 | 0 | 2 | 16 | 16 | 16 |
| 游戏 I420 | 16 | 0 | 5 | 0 | 12 | 12 | 15 | 15 |
| 游戏 RGB24 | 16 | 0 | 0 | 0 | 7 | 11 | 14 | 14 |
| 窗口 I420 | 16 | 0 | 1 | 0 | 4 | 4 | 6 | 10 |
| 窗口 RGB24 | 16 | 0 | 0 | 0 | 0 | 6 | 8 | 10 |
| 不重复计 NV12 | 166 | 0 | 51 | 2 | 107 | 131 | 145 | 151 |
| NV12 复核 | 30 | 0 | 13 | 1 | 26 | 26 | 29 | 29 |
| 全部布局 | 196 | 0 | 64 | 3 | 133 | 157 | 174 | 180 |

完整表（含未列出的 W16、H16、GW16、GH8、H8）在 [counts_by_group.csv](results/counts_by_group.csv)。值得一提：GH8 为 172/196，仍小于 GH16 的 174；16 样本 Rice 块没有输给 8 样本 Rice 块。GH16 相对 W8 多 41 个胜出布局、相对 GW8 多 17 个（含 3 个 NV12 重复）；去重后分别是 +38 和 +14。

## 3. 压缩率收益：哪些桶值得做

### 3.1 各组字节与胜出（去重 166 内容；每格=严格胜出流数 / 聚合字节相对 ref 的百分比）

| 分组 | n | ref MB | W8 | GW8 | GH16 | GH16+run |
|---|---:|---:|---:|---:|---:|---:|
| 车载 I420 | 70 | 219.9 | 70 / −9.67% | 70 / −9.67% | 70 / −16.16% | 70 / −16.46% |
| 照片 I420 | 16 | 75.2 | 12 / −2.29% | 12 / −2.29% | 16 / −10.09% | 16 / −10.14% |
| 照片 RGB24 | 16 | 162.5 | 2 / +8.97% | 16 / −15.97% | 16 / −25.52% | 16 / −25.57% |
| 游戏 I420 | 16 | 46.3 | 12 / −5.28% | 12 / −5.28% | 15 / −17.19% | 15 / −17.49% |
| 游戏 RGB24 | 16 | 100.0 | 7 / +0.86% | 11 / −1.78% | 14 / −13.34% | 14 / −13.58% |
| 窗口 I420 | 16 | 6.7 | 4 / +7.75% | 4 / +7.75% | 6 / −0.25% | 10 / −7.37% |
| 窗口 RGB24 | 16 | 12.4 | 0 / +38.77% | 6 / +3.05% | 8 / −7.18% | 10 / −15.13% |
| 不重复计 NV12 | 166 | 623.1 | 107 / −0.74% | 131 / −8.39% | 145 / −17.14% | 151 / −17.56% |
| 全部布局 | 196 | 712.5 | 133 / −1.56% | 157 / −8.25% | 174 / −17.07% | 180 / −17.48% |

注：W8 对 YUV 与 GW8 数值相同；RGB24 才受绿色差分影响。W16 和 GW16（同块长、无 Rice、3 bit 标签；GW16 另加绿色差分）在全部布局只有 92/112 胜出；GW16 去重聚合仅 −2.77%，显著低于 GH16 的 −17.14%。完整逐桶（含 auto_3840x2160、auto_1920x1536、window_opaque、window_alpha_diag、game_opaque、game_alpha_diag 的 layout 拆分）见 [bucket_summary.csv](results/bucket_summary.csv)，逐项最差/最好幅度见 [margin_summary.csv](results/margin_summary.csv)。

### 3.2 怎么读这些 bucket

- **车载 I420（70/70，W8/W8 已全胜）**：W8 −9.67%，最差单流仍 −5.16%、最好 −12.72%；GW8 没变化。这是 W8 最强、最该先实测的桶。GH16 进一步到 −16.16%（最差 −13.64%），但胜出数已经是 70/70，GH16 在此是纯字节收益。
- **照片 RGB24**：W8 不加绿色差分只有 2/16 且 +8.97%；GW8 立即 16/16、−15.97%（最差 −12.44%）。这是绿色差分最清晰的价值证明。GH16 再降至 −25.52%（相对 GW8 −11.36%）。
- **照片 I420**：W8 12/16（−2.29%，最差 +3.47%）只是边际；GH16 把 4 条原本输的流（photo00、photo06、photo10、photo15 的 i420）翻成胜，16/16、−10.09%。
- **游戏 I420**：W8 12/16、−5.28%，最差 +19.05%，不均衡；GH16 15/16、−17.19%，只有 game04/i420 输且只多 6064 B（0.68%）。GH16 对游戏 I420 是明显的压缩率升级。
- **游戏 RGB24**：GW8 11/16、−1.78%（最差 +40.23%）只算弱改善；GH16 14/16、−13.34%，相对 GW8 −11.77%，只剩 game04、game05 两个 rgb24 输。游戏桶里 GH16 值得关注，但 W8/GW8 单独不够强。
- **窗口 I420 / RGB24**：W8/GW8 聚合仍为正（+7.75%、+3.05%），只少数流能赢（W8 I420 4/16；GW8 RGB24 6/16）；GH16 把聚合拉回 −0.25%（I420）与 −7.18%（RGB24），胜出 6/16、8/16；再加 run 才到 10/16、10/16（−7.37%、−15.13%）。窗口是最不均衡、单流最大回退最高的桶（GH16 最差 +126%、+252%），必须按流选择，不能整桶切换。

### 3.3 相对 GW8 的增量、翻盘与残余失败

- 去重 166 内容上，GH16 比 GW8 少 54,539,158 B（−9.55%）；其中各桶相对 GW8：车载 −7.18%、照片 I420 −7.99%、照片 RGB24 −11.36%、游戏 I420 −12.57%、游戏 RGB24 −11.77%、窗口 I420 −7.42%、窗口 RGB24 −9.92%。GH16+run 再比 GH16 少 2,630,215 B（−0.51%）。
- **GW8 → GH16 新增胜出**（全部布局 17 条，去重 14 条）：game02/rgb24、game05/i420、game07/i420、game08/rgb24、game09/i420、game09/rgb24、photo00/i420、photo06/i420、photo10/i420、photo15/i420、win00/rgb24、win03/i420、win06/rgb24、win11/i420，另加对应三条 NV12 重复（game05、game07、game09）。没有反向丢失。
- **GH16 → GH16+run 新增胜出**（6 条，全部窗口）：win00/i420、win04/i420、win04/rgb24、win06/i420、win14/i420、win14/rgb24；也没有反向丢失。即 run 的“胜负数”收益只在窗口，其他桶只是字节小幅减少。
- **GH16+run 仍输的 16 个布局**（8 个内容：win02、win07、win08、win09、win10、win12、game04、game05；见 [remaining_losers.csv](results/remaining_losers.csv)）：

| 内容 | 布局 | 上游 B | GH16+run B | 超出 B |
|---|---|---:|---:|---:|
| game04 | i420 | 895,675 | 901,739 | 6,064 |
| game04 | nv12 | 895,675 | 901,739 | 6,064 |
| game04 | rgb24 | 1,633,093 | 1,896,896 | 263,803 |
| game05 | rgb24 | 2,430,701 | 2,818,871 | 388,170 |
| win02 | i420 | 76,138 | 97,423 | 21,285 |
| win02 | rgb24 | 97,322 | 159,936 | 62,614 |
| win07 | i420 | 146,026 | 198,063 | 52,037 |
| win07 | rgb24 | 118,457 | 326,360 | 207,903 |
| win08 | i420 | 51,024 | 85,325 | 34,301 |
| win08 | rgb24 | 74,692 | 129,485 | 54,793 |
| win09 | i420 | 77,348 | 111,513 | 34,165 |
| win09 | rgb24 | 74,647 | 175,776 | 101,129 |
| win10 | i420 | 106,113 | 144,765 | 38,652 |
| win10 | rgb24 | 97,864 | 237,943 | 140,079 |
| win12 | i420 | 109,442 | 136,806 | 27,364 |
| win12 | rgb24 | 83,032 | 230,945 | 147,913 |

## 4. 连续零块的精确位长与对账

- 精确模型（GH16run_bytes）按第 1 节的 r∈[4,259] 代价 4r−12 bit、r<4 仍 4 bit/块、扫描边界强制结算计算；独立模型与原型编码器在该字节数上 196/196 一致（见第 5 节）。
- review-rate6 的 R 列是“ceil 后的 GH16 字节 − floor(节省的半字节/2)”，最多高估 1 B。对账结果：196 行中 154 行 R=exact，42 行 R=exact+1；总计多 42 B；strictly_smaller 标志两个模型均为 180 行且差异 0。所以**用 R 报 180 没有问题，但 R 不是精确字节数**；本报告后续 GH16+run 的 513,701,231 B 去重合计、2,630,215 B 相对 GH16 的节省，都是精确位长重算结果（不是 R 求和）。
- 去重 166 内容的 run 统计（来自 [run_summary_by_group.csv](results/run_summary_by_group.csv)；全部 196 只在末尾说明）：

| 分组 | 有 run 的流 | 长度≥4 的 run 数 | 被 run 覆盖的零块 | 字节节省（流级精确差之和） |
|---|---:|---:|---:|---:|
| 车载 I420 | 70/70 | 216,614 | 1,965,930 | 658,044 |
| 照片 I420 | 10/16 | 7,355 | 96,978 | 37,455 |
| 照片 RGB24 | 12/16 | 23,681 | 246,674 | 87,815 |
| 游戏 I420 | 16/16 | 41,218 | 402,367 | 139,357 |
| 游戏 RGB24 | 16/16 | 68,343 | 687,759 | 241,366 |
| 窗口 I420 | 16/16 | 21,658 | 1,020,829 | 477,924 |
| 窗口 RGB24 | 16/16 | 38,152 | 2,090,971 | 988,254 |
| 去重合计 | 156/166 | 417,021 | 6,511,508 | 2,630,215 |

- 去重后零块总数 12,285,745，其中 6,511,508（53.0%）落在长度≥4 的 run 中；run 达到 259 上限而强制结算 1,873 次，单 run 最大 259 块，平均覆盖 15.61 块。全部 196 行（含 NV12 重复）的 run 总节省为 2,901,298 B。
- 观察：run 的翻盘只在窗口 4 个内容 6 个布局；在车载/照片/游戏上它只带来 0.06%–0.36% 的额外字节。若只做 GH16，不实现 run 仅损失 6 个窗口胜出与 0.51% 字节（相对 GH16）；反之 run 依赖 4-bit tag 的最后一个码字，会占用全部 tag 预算。

## 5. 原型验证、复杂度与风险

### 5.1 标量编解码原型与 784 例验证

[gh16_prototype.cpp](src/gh16_prototype.cpp) 是一个独立于 estimator 的标量 C++17 原型：32 B 帧头（魔数 QNX7、版本、variant、layout、宽高；研究用，非格式提案），后接 LSB-first 位流；同一套朴素位读写实现 W8、GW8、GH16、GH16run 的编码器和解码器；解码器检查 header、短尾、run 不能跨行/组/尾、Unary q≤255、u≤255、末尾零填充与多余字节。

| 测试 | 结果 |
|---|---:|
| 196 布局 × 4 variant 的字节数与模型期望一致 | 784 / 784 |
| GH16 与 GH16run 的 payload bit 数与 estimator 一致 | 392 / 392 |
| 端到端无损 roundtrip（含 NV12 重排、RGB 绿色逆变换、run 展开） | 784 / 784 |
| 布局覆盖（按 variant 计） | i420 118、nv12 30、rgb24 48 各 ×4 |

逐项结果在 [prototype_verify.csv](results/prototype_verify.csv)，汇总日志 `results/verify_stdout.log`。

### 5.2 编码器选参成本

- 去重 166 内容共 88,396,050 个 16 样本块。逐块选择结果（[mode_summary_unique.csv](results/mode_summary_unique.csv)）：

| 模式 | 块数 | 说明 |
|---|---:|---|
| 定宽合计 | 19,493,561（22.05%） | 其中 width0=12,285,745；width2=1,600,138；width3=2,303,493；width4=1,434,477；width5=949,260；width6=536,157；width7=275,737；width8=108,554 |
| Rice 合计 | 68,902,489（77.95%） | k0=35,446,650（40.10% 全部块）；k1=10,865,620；k2=8,390,320；k3=6,840,963；k4=4,697,981；k5=2,287,881；k6=373,074 |

- 每块选参要：对 16 个样本做 ZigZag/差分（16 次）、累积 OR m、对 k=0..6 各累加 u>>k（7×16 次移位加）、算 8 个候选代价并比较（固定宽度 + 7 个 Rice）；本文原型每个样本约 7 次额外的移位加，且全部用 64-bit 累加。由于 Rice 在 77.95% 的块严格胜过定宽，不能简单跳过候选计算；4-bit tag 的 15 个非 run 模式（8 个定宽 + 7 个 k）都实际被选中过，剪掉任何一个都会改变码流。
- 标量实测（[timing_summary.csv](results/timing_summary.csv)，详情 [prototype_bench.csv](results/prototype_bench.csv)）：去重 166 流、每流每 variant 1 次预热后取 2 次中位最小值（min），仅计时 encode/decode、不含文件读取；taskset -c 5。

| variant | 编码 MP/s（像素） | 解码 MP/s | 编码相对 W8 | 解码相对 W8 |
|---|---:|---:|---:|---:|
| W8 | 65.66 | 98.46 | 1.00× | 1.00× |
| GW8 | 68.45 | 101.39 | 0.96× | 0.97× |
| GH16 | 29.05 | 42.89 | 2.26× | 2.30× |
| GH16run | 29.38 | 42.41 | 2.24× | 2.32× |

- 换成每样本：GH16 编码约 17.84 ns/样本，W8 约 7.89 ns/样本（48 位原型未做任何专门优化，W8/GW8 本身也是朴素逐 bit 写入，绝对速度不能当作最终性能）；GH16 每 16 样本块约 286 ns。相对地 GW8 与 W8 在原型中基本同速（±4%，视为噪声/变换抵消）。
- 桶内举例：车载 I420 的 W8 编码 108.2 MP/s → GH16 42.9 MP/s（2.52×），解码 180.1 → 67.1 MP/s（2.68×）；窗口 I420 的 GH16 编码 54.4 MP/s，而 GH16run 86.0 MP/s（run 跳过大量零块写入，使这一桶编码更快），但总体 GH16run 并不比 GH16 快。所有数字只是本原型的指示值，不是成品速度。

### 5.3 解码分支、吞吐与最坏膨胀

- Rice 解码每个样本都要走“while (读 1 bit 为 0) q++”的数据相关循环，再读 k bit 余数并查 unzig；k 逐块变化，q 逐样本变化。k=0 占全部块的 40.1%（35,446,650 块），意味着最常见的变长分支就是 q=u（0..255）的 unary；k=1..6 也分别有数万到千万块。与 W8 固定宽度的“读 w bit 移位”相比，分支预测、指令数和对齐都显著更差，实测解码 2.30× slowdown。
- 合法最坏膨胀：k=0、u=255 时单样本码长为 255 个 0 + 1 个 1 = 256 bit，一个 16 样本块为 4096 bit + 4 bit tag = 4100 bit（约 513 B），而 16 样本原值只有 128 bit（16 B）；即单块约 32× 的展开。原型把 q 限制在 255，并拒绝 u>255，否则损坏位流可能让解码器读极长 unary。实际实现需同时限制最大 bit 读取、输出大小和块边界。
- 连续零块本身不需要逐 bit 解码，所以 run 并未放大解码成本；问题主要来自 Rice per-sample unary 与 k 的逐块切换。

### 5.4 tag 预算与扩展性

- GH16 的 4-bit tag 空间恰好 16 个：tag0..7 定宽 0/2/3/4/5/6/7/8，tag8..14 是 Rice k=0..6，tag15 被连续零块占用。**没有剩余 tag 可放 alpha 平面、二维预测、字典/回退等新模式**；若要扩展只能升到 5-bit tag（会吃掉每个非零块 1 bit，或重新分配模式）、使用 escape 子码或别处省 tag。W8 的 3-bit tag 的 8 个值（0,2,3,4,5,6,7,8）同样已经全部用满，不能直接塞一个 run 或 Rice 模式。
- 这也意味着 run 设计与 GH16 高度耦合：若先做 GH16，tag15 尚空；若将来要加其他模式，run 是第一个可被拿走的候选。

### 5.5 错误、截断与误码（无校验和的教训）

原型在 196 流上做三类负向测试（[prototype_errors.csv](results/prototype_errors.csv)，汇总 [derived_summary.json](results/derived_summary.json)）；截断覆盖全部 196 流 ×4 variant，追加与翻转用每 10 行取 1 行的 20 流子集，不是穷举：

| 测试 | 案例数 | 明确抛错 | 静默解成错误输出 | 静默等于原文 |
|---|---:|---:|---:|---:|
| 截断末尾 1 B、8 B、50% | 2,352 | 2,352（全部“truncated”） | 0 | 0 |
| 载荷末尾追加 1 B | 80 | 80（全部“padding_or_trailing”） | 0 | 0 |
| 载荷单 bit 翻转（10%、50%、90% 处各一） | 240 | 58（24.2%） | 182（75.8%） | 0 |

- 按 variant 的翻转结果：W8 59 次静默错/1 次报错，GW8 59/1，GH16 28/32，GH16run 36/24。即 GH16 的非法 tag/超长 unary 结构检查多抓到了一些，但**无校验和的码流仍无法可靠发现内容损坏**；生产容器必须另加帧级校验（例如 CRC）并定义校验失败的错误策略。
- 截断测试的三种切点全部被抓住，说明“显式长度检查 + 末尾 padding 检查”有效，但不等于所有截断点；实现必须每一处 bit 读取都做边界检查，而不是依赖这里恰好抛错。run 的 8-bit 计数加 4 最多 259、不能跨行/组/尾，原型对越界 run 抛“run_crosses_row/group”等错误；损坏的 run 若不检查会把零块输出错位到其他分量。
- 帧头只用魔数/版本/variant/layout/宽高/保留零校验；没有 header CRC。本次翻转只测载荷，未穷举 header 位翻转。

### 5.6 SIMD/GPU 友好度（只评估，不实现）

- 按用户第七轮要求，未做 AVX2/NEON/CUDA。就数据结构而言，GH16 的逐块 8 候选最小、逐样本 unary 变长码和跨块 run 状态都不适合固定宽度 SIMD shuffle；与 W8 的固定宽度模式相比多了串行 bit 依赖。任何 SIMD 加速都会改变复杂度结论，因此本报告的 2.3× 是朴素标量实现的上界风险信号，不是最终吞吐预测。

## 6. 建议（区分 P0 / P1）

- **P0（第七轮主线）**：先完成 W8/GW8 的真实编解码 + 196 流无损/字节实测 + 速度基线。若 W8/GW8 实测通过，优先覆盖车载 I420（W8）与照片 RGB24（GW8）；它们是仅凭简单定宽模型就已 70/70、16/16 的桶。照片 I420、游戏 I420、游戏 RGB24 可作为次级观察；窗口 W/GW 不适合整桶启用。
- **P1（GH16）**：**值得在 W8/GW8 实测后，单独立项做一个小型标量 GH16 编码+解码验证**，理由是：相比 GW8 去重 166 内容少 9.55% 字节、多 14 个内容胜出（全部布局多 17），且几乎每个桶都从负/边际转为正收益，而本轮只需再证真实流和错误处理。前提是：① W8/GW8 实测没有暴露无法接受的复杂度/延迟；② 压缩率仍优先；③ 接受变长码与独立边界检查。验证顺序应为完整码流 + 无损、再测速度、再决定是否进入候选格式；**不要在当前就先做 AVX2/NEON/CUDA**，也不要把 GH16 直接写进默认 W8/GW8 交接件。
- **GH16+连续零块**：如果 GH16 的标量验证都未通过，不建议继续；如果 GH16 通过，再把它当作窗口专项的 P2/附加实验：最多 +6 个窗口胜出、额外 −0.51% 字节，代价是最后一个 tag 和跨块 run 状态机。它的收益不值得单独推动。
- 若 W8/GW8 实测显示“必须固定宽度、低延迟、可预测解码”是硬约束，则 **GH16 不值得实现**，到此为止。反之，如果目标仍是无损压缩率、愿意为约 2.3× 朴素标量解码成本买单，GH16 是本轮三个模型中唯一能广泛改变照片/游戏/窗口胜负面的候选。

## 7. 复现与产物

源码（本目录，未 git add/commit/stage）：

- [estimator.cpp](src/estimator.cpp)：独立 C++ 位长模型，输出 sizes_independent.csv、runs_independent.csv、h16_mode_totals.csv、compare_review_*.csv/json。
- [gh16_prototype.cpp](src/gh16_prototype.cpp)：完整标量 W8/GW8/GH16/GH16run 编解码，verify/bench/errors 三个子命令。
- [analyze.py](src/analyze.py)：按报告分组断言 174/180 等计数，并生成 counts/aggregate/bucket/flips/mode/remaining 汇总。
- [analyze_extra.py](src/analyze_extra.py)：生成 margin/run/timing/mode 去重/error 汇总。
- [prepare_refs.ps1](src/prepare_refs.ps1)：从 screen.json 导出 refs.csv 到 ignored bin。

从 worktree 根目录（WSL 路径 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next）复跑（PowerShell 先执行 prepare_refs.ps1 生成 bin 下 refs.csv；编译物与运行日志也只在 bin）：

    wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && g++ -O2 -std=c++17 -w research/qoi-next/rate8-rice/src/estimator.cpp -o bin/qoi-next-research/rate8-rice/estimator && taskset -c 5 bin/qoi-next-research/rate8-rice/estimator research/qoi-next/realset/results/all_streams.csv bin/qoi-next-research/rate8-rice/refs.csv bin/qoi-next-research/data/round6/raw research/qoi-next/rate8-rice/results bin/qoi-next-research/review-rate6 && python3 research/qoi-next/rate8-rice/src/analyze.py'
    wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && g++ -O2 -std=c++17 -w research/qoi-next/rate8-rice/src/gh16_prototype.cpp -o bin/qoi-next-research/rate8-rice/gh16_prototype && taskset -c 5 bin/qoi-next-research/rate8-rice/gh16_prototype verify research/qoi-next/rate8-rice/results/sizes_independent.csv bin/qoi-next-research/data/round6/raw research/qoi-next/rate8-rice/results/prototype_verify.csv'
    wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && taskset -c 5 bin/qoi-next-research/rate8-rice/gh16_prototype bench research/qoi-next/rate8-rice/results/sizes_independent.csv bin/qoi-next-research/data/round6/raw research/qoi-next/rate8-rice/results/prototype_bench.csv 2'
    wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && taskset -c 5 bin/qoi-next-research/rate8-rice/gh16_prototype errors research/qoi-next/rate8-rice/results/sizes_independent.csv bin/qoi-next-research/data/round6/raw research/qoi-next/rate8-rice/results/prototype_errors.csv'
    wsl.exe -- bash -lc 'cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next && python3 research/qoi-next/rate8-rice/src/analyze_extra.py'

主要产物（均在 [results/](results/)）：

- [summary.json](results/summary.json)、[derived_summary.json](results/derived_summary.json)：全部结论的机器可读汇总。
- [sizes_independent.csv](results/sizes_independent.csv)、[runs_independent.csv](results/runs_independent.csv)、[h16_mode_totals.csv](results/h16_mode_totals.csv)：独立逐流结果。
- [compare_review_sizes.json](results/compare_review_sizes.json)、[compare_review_runs.json](results/compare_review_runs.json)：与 review-rate6 的差异（均为 0 mismatch）。
- [counts_by_group.csv](results/counts_by_group.csv)、[aggregate_by_selection.csv](results/aggregate_by_selection.csv)、[bucket_summary.csv](results/bucket_summary.csv)、[margin_summary.csv](results/margin_summary.csv)、[flips.csv](results/flips.csv)、[remaining_losers.csv](results/remaining_losers.csv)：分组/桶/翻盘/残余失败。
- [run_summary_by_group.csv](results/run_summary_by_group.csv)、[run_length_histogram.csv](results/run_length_histogram.csv)：run 精确统计。
- [mode_summary_unique.csv](results/mode_summary_unique.csv)、[mode_summary_by_bucket.csv](results/mode_summary_by_bucket.csv)：逐块模式分布。
- [timing_summary.csv](results/timing_summary.csv)、[prototype_bench.csv](results/prototype_bench.csv)、[prototype_verify.csv](results/prototype_verify.csv)、[prototype_errors.csv](results/prototype_errors.csv)、[ENV.txt](results/ENV.txt)：原型、速度、负向测试。

局限：所有收益均是按确定编码规则计算的**位长/字节模型**，GH16 的真实编码器性能与成品速度未验证；原型是未优化的标量 C++，计时仅两次取最小、共享宿主，只能看相对趋势；误码测试是 20 流子集×3 个位置的载荷翻转，不是完备安全测试；连续零块模型只评估 GH16+run，未把 run 反向添加到 W8/GW8；未做 AVX2/NEON/CUDA。以上数值不能作为格式定稿或生产性能依据。
