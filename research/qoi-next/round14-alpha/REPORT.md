# QOI Next 第十四轮 alpha14：Alpha 失败项颜色/透明度联合诊断与回收上界（BearSheet r13n00）

- 任务：Timeline tree-8b8163e81cc6c6a2，共享 task-79；owner alpha14；分支 `feat-qoi-next`，基线 `c339740`（HEAD，ahead 10）。
- 写入范围：仅 `research/qoi-next/round14-alpha/` 与 ignored `bin/qoi-next-research/build-alpha14/`；未修改实现者目录、旧规范/旧数据、其他 agent scope；未 `git add`/commit/stage。
- 口径：**实际** = 由真实完整 QNC2 YUVA/RGBA、QOY3/QOY4、QOI 流逐位解析或实际编码得到的 bits/bytes；RUN token 跨块均摊、行包络 bits 均摊、QOY RUN 跨 2x2 块均摊的数值以 Fraction 表示（可带小数），所有总和与真实流精确对账；**理论上界**一律标 `THEORETICAL_UPPER_BOUND_NOT_MEASURED`，是把某类信令/载荷假设可全部或理想消除的乐观预算，不是实测节省，也不是承诺可回收字节。本轮不做任何计时/吞吐/速度/指令数结论（最终计时归 perf14）；SIMD/CUDA/产品集成继续暂缓。

## 0. 结论摘要

1. **失败集完整，16/16 实际验证通过。** 15 个 YUVA 0x15 失败项（旧 119 集中的 13 项 + r11a12 + r13n00）与 1 个 RGBA 0x24 失败项 r11a10；`failure_codecs.csv` 中 16 项的实际字节/SHA、回环与 QOY/QOI 期望值全部匹配或为 1。15 个 YUVA 失败合计 **+47,689 B**（438,203 vs QOY4 390,514），其中 BearSheet r13n00 **33,103 B 占 69.4%**；其余 14 项合计 **+14,586 B**；r11a10 的 RGBA 仅 **+37 B**（其 YUVA 路径反而 −294 B 胜出）。
2. **BearSheet 总账与 review-rate13 完全一致。** YUV 实际 193,157.25 B；对 QOY3 有效载荷 170,458 B 差 **+22,699.25**，对 QOY4 colour+RUN 170,524 B 差 **+22,633.25**。A 实际 68,890.25 B；对显式 alpha 58,412 B 差 **+10,478.25**，对 QOY4−QOY3 边际 58,478 B 差 **+10,412.25**。头 9+尾 4+pad 0.5 = 13.5 B vs QOY 14+8=22 B → **−8.50 B**。总差 22,699.25+10,412.25−8.50 = **33,103**（也等于 22,633.25+10,478.25−8.50）。QOY4−QOY3 = 58,478 = alpha chunk 58,412 + joint RUN **66**。
3. **主因是平坦透明区的信令，不是隐藏颜色。** 按 32×2 tile 与 QOY4 对齐，全透明 A0 tile 的 payload 增量 **23,724.75 B**（占 tile 差额 33,111.50 B 的 71.7%），A255 +3,240.07 B，MIXED +6,146.68 B；轮廓 tile 增量仅 6,544.67 B（19.8%），非轮廓 26,566.83 B。r13n00 的 1,850,961 个 alpha=0 像素 RGB 全 0、Y=16、459,952 个全透明色度样本 U=V=128，隐藏 RGB 的 YUV 残差 **0**，丢弃隐藏颜色对 BearSheet 省 **0 B**。
4. **重复/短段开销超过总差额，但只是乐观上界。** r13n00：长重复 zero-RUN 196,833 bits=**24,604.125 B**（15,141 tokens；1–3 块 token 为 0，65–256 块 token 为 0）；短重复 legacy tag0 21,424 块 = 111,686 bits=**13,960.75 B**（left 4 bit/块、up 9 bit/块）；二者合计 **38,564.875 B**，比 33,103 B 多 5,461.875 B。control-only 上界 **79,507.375 B**、sparse-result 上界 **202,671.625 B** 也更大。这些数字只说明差额不是纯 payload 数据造成；要实现这些「节省」须把相应信令降到接近 0，属 NOT_MEASURED 的乐观假设。
5. **QOY 的局部优势真实且与 A 联合有关，但集中在平坦区。** QOY4 RUN 覆盖 493,396/524,288=94.11% 的 2x2 块（仅 30,892 个 colour chunk），QOY4−QOY3 的 RUN 仅增 66 B。对应地，A0 区 QOY alpha 仅 102 B vs QNC2 A 8,654.48 B，A255 150 vs 3,003.85 B；但在 MIXED 轮廓区 QOY alpha 58,160 B vs QNC2 A 57,231.91 B（QNC2 少 928.09 B）。按 tile，QNC2 在 2,425/32,768 tile 更小，最好单 tile 少 53.73 B，最差多 18.00 B。
6. **判断：本轮不改语法，保留透明隐藏颜色，维持 800 行参考与工程分离。** 15 项损失高度集中于 1 项 BearSheet；隐藏 RGB 贡献 0；repeat 上界虽大于 Δ，但需要重做块/运行信令模型（QOY 是 2x2 块级 RUN，不是 QNC2 当前 16-sample 平面语法的局部小改），且须重新验证全部码流与规范；证据不足以支持本轮直接改 §3.4/§5 或新增操作码。后续若要压 BearSheet，应先在独立工程原型验证更长的跨块/跨行 RUN 或整块复制，再决定是否进入参考语法。
7. **已修正的数据问题：** 原 `hidden_rgb.csv` 把 `boundary` 字节图写入 CSV（22,500,352 B，默认 CSV 字段上限无法读取）；`analyze_all.py` 已剔除该字段，新 `hidden_rgb.csv` 1,927 B，原始文件移 ignored。`bear_tiles_all.csv`（2,947,460 B）移 ignored，tracked 留 top ±30 与小汇总。r10a*/r10u07 实际是 round10 **straight** 转换（只有 legacy15 4 项是背景压平）；r11a10 的主失败为 RGBA +37（其余 YUVA −294 是胜出），已在 `items_summary.csv` 增加 `failure_basis`/`yuva_delta_bytes`/`rgba_delta_bytes`。

## 1. 输入、失败集与语料口径

### 1.1 失败集完整性与实际编码验证

- 失败定义沿用 review-rate13/copy799 基线：YUVA 0x15 实际总字节 > QOY4 实际总字节；RGBA 0x24 实际总字节 > QOI RGBA32 实际总字节；不删 r11a10。
- 独立重算：用 `round14-verify/results/old_yuva_full.csv` 的 119 项候选实际字节对 `alpha-yuva12/results/qoy_chunk_breakdown.csv` 的 QOY4 求差，得到 13 个旧集 YUVA 失败项（real_icon_ignore/ribbon/family、syn_icon_antialiased、r10a31/33/37/41/42/44/52/54、r10u07）；加 r11a12 与 r13n00 共 15 个 YUVA；用 `copy799/actual_148.csv` 得到 r11a10 RGBA +37，共 16 项。未发现其他当前语料 Alpha 失败项；round14-newdata 尚未产出候选，不在本报告范围。
- 实际编码：`encode_failures.py` 用合并候选 `c514d01a…` 的 `qn14` 编码 YUVA 0x15 / RGBA 0x24 并解码回环；`qoy14` 用未改的 `third_party/qoy.h`（native block layout 与 benchmark plugin 相同）编码 QOY4 与 QOY3（YUVA raw 的 I420 前缀）；`qoi14` 用未改 `third_party/qoi.h` 编码 QOI。`failure_codecs.csv` 16/16 项全部 expected bytes/SHA 与 roundtrip 标志为 1；原始 raw SHA 逐项核对。合并头由 `merge_header.py` 从 geom13（`865ce954…`）与 copy799（`5dbf37e7…`）重建并断言为 `c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5`；工具/哈希见 `bin/qoi-next-research/build-alpha14/tool_sha256.txt`、[encode_failures.py](scripts/encode_failures.py)、[merge_header.py](scripts/merge_header.py)、[qoy_tool.c](scripts/qoy_tool.c)、[qoi_tool.c](scripts/qoi_tool.c)。

### 1.2 语料生成口径（关键）

| 语料 | 项 | YUVA420P raw 生成 | 透明区隐藏 RGB 是否进 YUV |
|---|---:|---|---|
| legacy15（round3 alpha，build-alpha9 重建） | real_icon_ignore/ribbon/family、syn_icon_antialiased（4） | 先按 alpha 压平到固定背景 RGB(32,36,43)，再 BT.601 4:2:0；YUVA=I420+A | 否；透明区固定为背景 Y=47/U=132/V=126（实测） |
| round10（newdata，含 r10a31…r10a54、r10u07） | 9 | straight RGBA 的 RGB 全像素（含 alpha=0 的 RGB）直接 BT.601 4:2:0 + 全分辨率 A | 是 |
| round11（r11a12、r11a10） | 2 | 同上 straight | 是 |
| round13（r13n00） | 1 | 同上 straight；源透明 RGB 本身全 0 | 名义上保留；实际为 0 |

注：`items.tsv` 的 `dataset=old119` 是 119 项历史 YUVA 语料标签，不代表转换口径；r10a*/r10u07 的生成脚本为 round10-newdata `build_newdata.py`（straight），只有 `group=legacy15` 的 4 项走背景压平（`build-alpha9/rebuild_alpha_corpus.py`）。[summarize.py](scripts/summarize.py) 的 `corpus` 列、[hidden_residual.csv](results/hidden_residual.csv) 与本文均按此修正。

### 1.3 16 项实际总览（主失败口径）

| 项 | 尺寸 | 语料 | 主失败 | YUVA/QOY4 B | 主Δ B | YUV B | A B |
|---|---|---|---|---:|---:|---:|---:|
| real_icon_ignore | 96×96 | legacy15-flatten-bg | YUVA | 4810 / 4707 | 103 | 2825.25 | 1972.875 |
| real_icon_ribbon | 256×256 | legacy15-flatten-bg | YUVA | 16232 / 14250 | 1982 | 9867.125 | 6351.5 |
| real_icon_family | 256×256 | legacy15-flatten-bg | YUVA | 19762 / 15913 | 3849 | 12832.375 | 6916.5 |
| syn_icon_antialiased | 512×512 | legacy15-flatten-bg | YUVA | 34409 / 29639 | 4770 | 29760.375 | 4634.875 |
| r10a31 | 120×120 | round10-straight | YUVA | 12096 / 12083 | 13 | 10122.625 | 1961.625 |
| r10a33 | 120×120 | round10-straight | YUVA | 8802 / 8392 | 410 | 6872 | 1919 |
| r10a37 | 120×120 | round10-straight | YUVA | 11238 / 10876 | 362 | 9465.75 | 1760.375 |
| r10a41 | 120×120 | round10-straight | YUVA | 8895 / 8264 | 631 | 6956.875 | 1926.5 |
| r10a42 | 120×120 | round10-straight | YUVA | 13411 / 13244 | 167 | 11181.5 | 2218.125 |
| r10a44 | 120×120 | round10-straight | YUVA | 12467 / 12196 | 271 | 10390.625 | 2065.25 |
| r10a52 | 120×120 | round10-straight | YUVA | 9627 / 8629 | 998 | 7331.25 | 2284.5 |
| r10a54 | 120×120 | round10-straight | YUVA | 6612 / 6345 | 267 | 4851.875 | 1748.25 |
| r10u07 | 2480×1200 | round10-straight | YUVA | 6285 / 5992 | 293 | 11.125 | 6260.75 |
| r11a12 | 152×180 | round11-straight | YUVA | 11496 / 11026 | 470 | 10635.5 | 846.75 |
| r11a10 | 80×80 | round11-straight | RGBA | 1664 / 1958 | 37（RGBA） | 989.25 | 663 |
| r13n00 | 1024×2048 | round13-straight | YUVA | 262061 / 228958 | 33103 | 193157.25 | 68890.25 |

合计：15 个 YUVA 失败 438,203 vs QOY4 390,514 = +47,689 B；r11a10 的 YUVA 为 1,664 vs 1,958 = −294 B（胜出），RGBA 为 1,625 vs QOI 1,588 = +37 B。

## 2. 功能正确性审查与已修正问题

- `scripts/summarize.py` 自动复核并写入 [audit.json](results/audit.json) 的 `finalize`：16/16 `expectations_ok=1`（failure_codecs 全部 expected/SHA/roundtrip）；`recon_error_zero=1`（Δ 与 YUV gap + A gap + fixed + pad 精确重算一致）；`plane_bits_sum_ok=1`（Y+U+V+A = payload_bits）；`mechanism_parts_sum_ok=1`（row+zero-RUN+gap8 三部分+legacy 两部分 = 平面 bits）；`gap8_header_10b_ok=1`；`hidden_formula_bad=0`（straight 与背景压平公式逐 2×2 样本与 YUVA raw 对比一致）。`bad=[]`、`identity_bad=[]`、`zero_run_short_1_3_tokens_total=0`。
- tile 归因断言：`sum_tile_cand == payload_bits`、`sum_tile_qoy == q4.chunk_bytes`（16/16；audit 每项 `tile_cand_bits_equal=1`、`tile_qoy_bytes_equal=1`）。所有平面成本、QOY chunk 成本、QOI ops 均由位级/字节解析器读取，并验证 CRC、补零、尾随；`out`/`raw` 回环比对在 `encode_failures.py` 中由真实解码器完成。
- 原 `hidden_rgb.csv`：`analyze_all.py` 把 `alpha_stats()` 返回的 `boundary`（w*h 字节 bytearray）当 CSV 字段写出，文件达 22,500,352 B，默认 131,072 字节 CSV 字段上限无法读取。已改 `analyze_all.py` 剔除 boundary；`summarize.py` 重算全部 hidden/alpha 行并验证与原文件除 boundary 外逐字段一致（0 差异）。新 [hidden_rgb.csv](results/hidden_rgb.csv) 1,927 B。原始文件移 ignored：`bin/qoi-next-research/build-alpha14/detail/hidden_rgb_with_boundary.csv`，22,500,352 B，SHA-256 `01d727128aee8afade930f1e7dc23375e6b0abc471cbf8a41cf1a286f1bd6801`。
- `bear_tiles_all.csv`（32,768 行，2,947,460 B）移 ignored：`bin/qoi-next-research/build-alpha14/detail/bear_tiles_all.csv`，SHA-256 `9885b27990d9de6ea2e71d664dc6b8cbdbb6577db2a184b5adb7025c6fc6cf4e`。tracked 保留 [`bear_tile_top_positive.csv`](results/bear_tile_top_positive.csv)（前 30）、[`bear_tile_top_negative.csv`](results/bear_tile_top_negative.csv)（后 30）与 [bear_tile_summary.csv](results/bear_tile_summary.csv)。`analyze_all.py` 已改为后续复跑把全量 tile 明细写入 ignored `detail/`。
- `hidden_rgb.csv` 的 `mixed_chroma_diff_sum` 原义是「混合 alpha 样本：实际 U/V 与仅可见像素平均的差」，不是隐藏 RGB 残差。新增 [hidden_residual.csv](results/hidden_residual.csv)：对 straight 语料按「把 alpha=0 像素 RGB 置 0 后重算 U/V」与实际比较；legacy15 则是背景压平，单列 Y=47/U=132/V=126，不把背景当隐藏 RGB。原列保留以兼容既有分析，并在本文解释。
- r10a*/r10u07 与 legacy15 的分类见 §1.2；`items.tsv` 的 `dataset` 列保留历史 119 集标签，`summarize.py` 的 `corpus` 列按实际生成脚本标注。
- r11a10 的 `failure_breakdown.csv`/`items_summary.csv` 的 YUVA Δ=−294 是胜出，不是失败；真实 RGBA 失败 +37 单独记录在 `rgba24_summary.json` 与 §4.2；`items_summary.csv` 已增加 `failure_basis`、`yuva_delta_bytes`、`rgba_delta_bytes`。
- tile Δ 不含容器头尾：r13n00 tile Δ 合计 33,111.500 B，与总 Δ 33,103 B 差 +8.500 B，正好是 QNC2 头 9+尾 4+pad 0.5 = 13.5 B 与 QOY 14+8=22 B 的差；不是误差。
- 未重跑完整 `analyze_all.py`（避免 perf14 静默窗口前重复重 CPU 解析）；保留原有实际流与 CSV，用 `summarize.py` 重新计算 hidden 小表并自动核对全部已有结果。`hidden_rgb_stats` 对奇数尺寸的 2×2 索引有重复假设，本轮 16 项宽高全为偶数，未触发；后续泛化时需修正。

## 3. BearSheet r13n00 对账

### 3.1 总账（实际字节）

| 组成 | QNC2 字节当量 | QOY 字节 | 净差 |
|---|---:|---:|---:|
| YUV 对 QOY3 有效载荷（170,480−22=170,458） | 193,157.25 | 170,458 | **+22,699.25** |
| YUV 对 QOY4 colour+RUN（155,787+14,737=170,524） | 193,157.25 | 170,524 | **+22,633.25** |
| A 对显式 alpha chunk | 68,890.25 | 58,412 | **+10,478.25** |
| A 对 QOY4−QOY3 边际（58,412+66=58,478） | 68,890.25 | 58,478 | **+10,412.25** |
| 头+尾+补齐（9+4+0.5=13.5）对 QOY 22 | 13.5 | 22 | **−8.50** |
| 合计 | 262,061 | 228,958 | **+33,103** |

- 恒等式一（QOY3/边际）：22,699.25 + 10,412.25 − 8.50 = 33,103。恒等式二（QOY4 分项）：22,633.25 + 10,478.25 − 8.50 = 33,103。两式的差 66 B 正好是 QOY4−QOY3 边际中超出显式 alpha 的 joint RUN。
- QOY4 总 228,958 = chunk 228,936 + 头 14 + EOF 8；chunk = colour 155,787 + alpha 58,412 + RUN 14,737。QOY3 总 170,480 = chunk 170,458 + 22；chunk = colour 155,787 + RUN 14,671。QOY4−QOY3 = 58,478 = alpha 58,412 + joint 66。QOY3/QOY4 colour chunk 数同为 30,892；run_blocks 同为 493,396（524,288 个 2×2 块的 94.11%）。QOY4 alpha chunks 13,311，RUN chunks 7,660（RUN_1 901 + RUN_X7 6,441 + RUN_X15 318）。
- QNC2 262,061 = 头 9 + payload bytes 262,048 + 尾 4；payload 2,096,380 bits = 262,047.5 B，pad 4 bits = 0.5 B。

### 3.2 逐平面、逐机制（实际 bits；B = bits/8）

| 平面 | bits | 行包络 | zero-RUN | gap8 头 | gap8 gamma | gap8 value | legacy 控制 | legacy 载荷 | B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Y | 893,862 | 1,524 | 70,304 | 70,700 | 85,707 | 202,976 | 99,816 | 362,835 | 111,732.75 |
| U | 333,962 | 834 | 22,269 | 29,850 | 38,137 | 78,424 | 37,687 | 126,761 | 41,745.25 |
| V | 317,434 | 834 | 22,243 | 27,210 | 34,100 | 65,616 | 39,164 | 128,267 | 39,679.25 |
| A | 551,122 | 1,520 | 82,017 | 92,290 | 111,838 | 196,696 | 37,797 | 28,964 | 68,890.25 |
| YUV | 1,545,258 | 3,192 | 114,816 | 127,760 | 157,944 | 347,016 | 176,667 | 617,863 | 193,157.25 |
| ALL | 2,096,380 | 4,712 | 196,833 | 220,050 | 269,782 | 543,712 | 214,464 | 646,827 | 262,047.50 |

- 逐行核对：Y 1,524+70,304+70,700+85,707+202,976+99,816+362,835 = 893,862；U/V/A 同样精确；ALL 加头尾/pad 13.5 B = 262,061。
- 控制/数据（乐观口径）：ALL row 4,712 + zero-RUN 196,833 + gap8 头 220,050 + legacy 控制 214,464 = 636,059 bits = 79,507.375 B；数据部分 gap8 gamma 269,782 + value 543,712 + legacy 载荷 646,827 = 1,460,321 bits = 182,540.125 B。YUV 控制部分为 3,192+114,816+127,760+176,667 = 422,435 bits = 52,804.375 B，已大于 YUV 的 QOY4 分项差 22,633.25 B。
- legacy 块 36,851（left 23,439 / up 13,412）；legacy 控制 214,464 bits 与规则一致（left 4×23,439 + up 9×13,412 = 93,756+120,708）。tag0 短重复 21,424 块（left 16,226 + up 5,198）：left 4 bit/块 = 64,904 bits，up 9 bit/块 = 46,782 bits，合计 111,686 bits = 13,960.75 B。
- gap8：22,005 块（Y 7,070 / U 2,985 / V 2,721 / A 9,229）；头 220,050 bits（恒 10 bit/块）；gamma 269,782；value 543,712；合计 1,033,544 bits = 129,193 B；nz 总数 67,964。nz=1：4,153 块 / 117,874 bits；nz=2：6,765 块 / 251,701 bits；nz≥3：11,087 块 / 663,969 bits。gap8 nz≤2 的稀疏上界（bits − sparse floor）为 **35,990.625 B**（NOT_MEASURED）。
- gamma 事件 84,850（= nz 67,964 + 尾 gap 16,886）：gap=0 45,415 事件（1 bit/事件，共 45,415 bits，占 53.5%）；gap1–2 8,807/26,421 bits；gap3–4 5,053/25,265；gap5–8 10,161/60,635；gap9–15 15,414/112,046；合计 269,782 bits。

### 3.3 alpha 分类（16-sample 块按同位置 A 分类；实际 payload B）

| 类 | Y/A 块数 | Y B | U B | V B | A B | 合计 B |
|---|---:|---:|---:|---:|---:|---:|
| A0（全透明） | 110,733 | 11,593.37 | 4,860.94 | 4,864.06 | 10,149.28 | 31,467.65 |
| A255（全不透明） | 10,311 | 37,134.64 | 9,622.87 | 8,196.37 | 4,583.51 | 59,537.39 |
| MIXED（混合/边缘） | 10,024 | 62,970.36 | 27,261.43 | 26,618.82 | 54,101.45 | 170,952.06 |
| PARTIAL（全部分透明，4 块） | 4 | 34.38 | 0 | 0 | 56.01 | 90.39 |

- 合计 262,047.5 B。A0 的 1,850,961 透明像素占 88.3%；A0 的 Y/A 块 110,733 中有 44,800 个为 const 行块（700 行×64 块）；A0 的 U/V 各 26,425 块中 11,132 个为 const 行块（全平面 const 行块 348×32=11,136，其中 4 个落在 MIXED）。
- A0 的 control/data 拆分为：控制 31,072.78 B、数据 394.88 B（Y 1,458/U 124/V 110/A 1,467 bits；nz 81/7/6/81）。**透明区成本几乎全是重复/行信令，不是隐藏颜色残差。**
- A255 与 MIXED 的数据位高（MIXED：Y data 416,631 bits、A data 334,555 bits 等）；轮廓/边缘残差主要在这里。

### 3.4 局部 QOY 优势（32×2 tile；单位 B）

| alpha 类 | tiles | QNC2 payload B | QOY4 chunk B（不含 22 B 头尾） | Δ B | QNC2 颜色 B | QNC2 A B | QOY colour+RUN B | QOY alpha B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| A0 | 26,425 | 28,449.06 | 4,724.31 | **+23,724.75** | 19,794.58 | 8,654.48 | 4,622.31 | 102 |
| A255 | 1,759 | 46,318.40 | 43,078.33 | +3,240.07 | 43,314.55 | 3,003.85 | 42,928.33 | 150 |
| MIXED | 4,584 | 187,280.04 | 181,133.36 | +6,146.68 | 130,048.13 | 57,231.91 | 122,973.36 | 58,160 |
| 合计 | 32,768 | 262,047.50 | 228,936.00 | +33,111.50 | 193,157.25 | 68,890.25 | 170,524.00 | 58,412 |

- 加容器差 −8.50 B 得总 Δ +33,103。颜色/A 的 tile 差：A0 颜色 +15,172.27、A +8,552.48；A255 颜色 +386.22、A +2,853.85；MIXED 颜色 +7,074.76、A −928.09；合计 +22,633.25 / +10,478.25。
- 局部胜负（来自 ignored 全量明细）：32,768 tile 中 QNC2 小 2,425 / 大 30,343 / 相等 0；A0 357/26,068、A255 504/1,255、MIXED 1,564/3,020；轮廓 tile（4,988）1,681 wins / 3,307 losses，Δ +6,544.67 B（19.8%）；非轮廓 744/27,036，Δ +26,566.83 B（80.2%）。最好单 tile QNC2 少 **53.73 B**（MIXED contour tx=3,ty=412；QOY 118 B 中 alpha 71 B）；最差多 **18.00 B**（MIXED contour tx=21,ty=583；QOY 43.02 B）。
- 读法：QOY 的优势集中在全透明/全不透明平坦区的块级 RUN（A0/A255）；MIXED 高熵轮廓区 QNC2 的 A 反而略省（−928.09 B），QOY 仍靠颜色 RUN 领先；轮廓并非主要差距来源。QOY 联合块（alpha 与 colour 同 chunk/RUN）本身带来的边际 RUN 很小（66 B），其优势更准确地说是「2×2 块级、覆盖 94.11% 块的重复 RUN」，不是「A 必须联合编码」。

### 3.5 轮廓附近 Y/U/V 相关（16-sample 块边界判定）

| 平面 | 边界块 | 边界 bits | 边界 bits 占比 | 边界块占比 | 边界 nz_sum | 内部 nz_sum |
|---|---:|---:|---:|---:|---:|---:|
| Y | 11,897 | 538,407.97 | 60.23% | 9.08% | 41,817 | 21,239 |
| U | 4,988 | 226,567.42 | 67.84% | 15.22% | 17,035 | 5,390 |
| V | 4,988 | 221,186.54 | 69.68% | 15.22% | 16,880 | 4,389 |
| A | 11,897 | 444,091.99 | 80.58% | 9.08% | 27,095 | 0 |
| YUV | 21,873 | 986,161.94 | 63.82% | 11.13% | 75,732 | 31,018 |
| ALL | 33,770 | 1,430,253.93 | 68.22% | 10.31% | 102,827 | 31,018 |

- 非零残差明显集中在轮廓附近（9–15% 的块贡献 60–81% 的 bits；A 的边界 nz 27,095、内部 0）。但 QOY 在这些轮廓块同样花高成本：tile 总差额的 80.2% 在非轮廓 tile。

### 3.6 隐藏 RGB / 透明区残差

- r13n00：alpha=0 1,850,961 px；隐藏 RGB 非零 **0**；Y≠16 透明像素 **0**；459,952 个全透明 2×2 色度样本 U=V=128（U/V 非 128 均 0）；straight 公式复核 0 差异；隐藏 RGB 置 0 后的色度受影响样本 **0**。→ 隐藏 RGB 经 YUV 的非零残差为 0。
- 透明区并非零成本：A0 类成本 31,467.65 B，但数据位只占 394.88 B，其余 31,072.78 B 是控制（行包络、zero-RUN、gap8 头、legacy 控制）；数据位 394.88 B 中还含极少量 gap8 gamma/value 与 legacy 载荷。丢弃隐藏颜色无法消除这些信令。
- legacy15 4 项与 round10/11 straight 语料的差异见 §1.2；其他项隐藏统计见 §4.3。**不建议改数据生成去清零透明区隐藏 RGB。**

### 3.7 16-sample 组 / zero-RUN / 短重复 / gap8 短段

- Y/A 同位置组（131,072 单位，actual bits）：left 同时零 111,974（175,771.21 bits）；Y 非零 A 零 8,449（309,991.76）；Y 零 A 非零 0；都非零 10,649（959,221.03）。up 同时零 114,495（203,446.55）；Y 非零 A 零 6,005（288,100.19）；Y 零 A 非零 335（12,341.72）；都非零 10,237（941,095.55）。left+up 都零 111,377（173,120.64 bits，1.55 bits/单位）。
- U/V 同位置（32,768 单位）：left 同时零 25,591（65,733.54 bits）；都非零 7,112（584,136.63）；up 同时零 26,535（79,960.42）；都非零 6,037（564,862.70）；left+up 都零 25,341（64,716.70 bits）。
- 读法：Y/A 零残差高度同向（left/up 同时零占 85.4%/87.4%），但平坦区的 173,120.64 bits 只占 Y+A 的 11.98%，说明这些区域已经便宜；真正贵的是「都非零」和「Y 非零 A 零」的单位（left 19,098 单位 = 1,269,212.79 bits = 158,651.60 B，占 87.8%）。zero-RUN/tag0 已覆盖零残差；单纯合并 Y/A 零信令难以削减「都非零」的 payload。
- zero-RUN 短段（1–3 块）在全部 16 项均为 **0 tokens**（编码器用 legacy tag0 4/9 bit 表示 ≤3 块零残差，13 bit 的 RUN 只在 4 块起更快）；r13n00 分桶：4–8 块 Y/U/V/A = 2,213/1,457/1,456/3,089 tokens（28,769/18,941/18,928/40,157 bits）；9–16 = 2,642/129/130/2,665（34,346/1,677/1,690/34,645）；17–64 = 553/127/125/555（7,189/1,651/1,625/7,215）；65–256 为 0。
- 短重复 = legacy tag0：16,226 left（64,904 bits）+ 5,198 up（46,782 bits）= 111,686 bits = 13,960.75 B；长重复 = zero-RUN 196,833 bits = 24,604.125 B；合计 **38,564.875 B**，比 BearSheet 总 Δ 33,103 B 多 **5,461.875 B**。与 QOY4 RUN 14,737 B 相比多 23,827.875 B（但 QOY RUN 覆盖全部颜色+A、94.11% 的 2x2 块，口径不同，不能直接当节省）。
- gap8 短段：nz=1 4,153 块/117,874 bits；nz=2 6,765 块/251,701 bits；nz≥3 11,087 块/663,969 bits；nz≤2 的稀疏上界 35,990.625 B。

### 3.8 上界对账（r13n00）

| 量 | 公式/定义 | 实际观测或计算值 | 对 Δ=33,103 B | 标记 |
|---|---|---:|---:|---|
| repeat upper | zero-RUN 196,833 + tag0 left 64,904 + tag0 up 46,782 bits，/8 | 38,564.875 B | +5,461.875 | 乐观上界（NOT_MEASURED） |
| control-only upper | row 4,712 + zero-RUN 196,833 + gap8 头 220,050 + legacy 控制 214,464 bits，/8 | 79,507.375 B | +46,404.375 | 乐观上界（NOT_MEASURED） |
| sparse-result upper | control + gap8/legacy 的 (bits−sparse floor) | 202,671.625 B | +169,568.625 | 乐观上界（NOT_MEASURED） |
| gap8 nz≤2 upper | gap8 nz≤2 的 (bits−sparse floor) | 35,990.625 B | — | 乐观上界（NOT_MEASURED） |

- 说明：这些「上界」列是实际观测的机制字节（精确）被当成可全部消除/理想重编码的预算；只有 `bounds_summary.csv`/`bounds_reconcile.csv` 的 `label` 与本文这种用法将其标为 THEORETICAL_UPPER_BOUND_NOT_MEASURED。它们超过 Δ 并不证明可以赢 QOY，只证明「没有任何上界能排除改语法」；要实现 repeat upper 的 38.6 KB 需把零/短重复信令降到接近 0，这实际上要求替换当前 16-sample 平面内 RUN 模型。

## 4. 全部 16 项汇总

### 4.1 YUVA 失败项（15 项）：实际差额分项

| 项 | Δ | YUV gap3 | YUV gap4 | A gap(边际) | A gap(alpha) | fixed | pad | joint |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_ignore | 103 | -5.75 | -5.75 | 118.875 | 118.875 | -11 | 0.875 | 0 |
| real_icon_ribbon | 1982 | 872.125 | 872.125 | 1118.5 | 1118.5 | -9 | 0.375 | 0 |
| real_icon_family | 3849 | 2672.375 | 2665.375 | 1185.5 | 1192.5 | -9 | 0.125 | 7 |
| syn_icon_antialiased | 4770 | 8513.375 | 7621.375 | -3735.125 | -2843.125 | -9 | 0.75 | 892 |
| r10a31 | 13 | -157.375 | -181.375 | 180.625 | 204.625 | -11 | 0.75 | 24 |
| r10a33 | 410 | 145 | 145 | 276 | 276 | -11 | 0 | 0 |
| r10a37 | 362 | 105.75 | 105.75 | 266.375 | 266.375 | -11 | 0.875 | 0 |
| r10a41 | 631 | 327.875 | 327.875 | 313.5 | 313.5 | -11 | 0.625 | 0 |
| r10a42 | 167 | -66.5 | -67.5 | 244.125 | 245.125 | -11 | 0.375 | 1 |
| r10a44 | 271 | 211.625 | 157.625 | 70.25 | 124.25 | -11 | 0.125 | 54 |
| r10a52 | 998 | 649.25 | 649.25 | 359.5 | 359.5 | -11 | 0.25 | 0 |
| r10a54 | 267 | -120.125 | -120.125 | 397.25 | 397.25 | -11 | 0.875 | 0 |
| r10u07 | 293 | -64.875 | -2306.875 | 366.75 | 2608.75 | -9 | 0.125 | 2242 |
| r11a12 | 470 | 73.5 | 73.5 | 404.75 | 404.75 | -9 | 0.75 | 0 |
| r13n00 | 33103 | 22699.25 | 22633.25 | 10412.25 | 10478.25 | -9 | 0.5 | 66 |
| **15 项合计** | **47689** | **35855.5** | **32569.5** | **11979.125** | **15265.125** | **-153** | **7.375** | **3286** |

- 合计恒等式：YUV gap3 35,855.5 + A gap(边际) 11,979.125 − 153 + 7.375 = 47,689；或 YUV gap4 32,569.5 + A gap(alpha) 15,265.125 − 153 + 7.375 = 47,689。
- 14 项不含 BearSheet：Δ +14,586 B；YUV gap3 13,156.25、YUV gap4 9,936.25、A gap(边际) 1,566.875、A gap(alpha) 4,786.875、fixed −144、pad 6.875、joint 3,220。
- A gap（对边际）在 14/15 项为正（仅 syn_icon_antialiased −3,735.125）；YUV gap4 为正 10/15（负：real_icon_ignore、r10a31、r10a42、r10a54、r10u07）。小项多为 A 主导；syn_icon_antialiased 与 r13n00 由 YUV 主导。
- r10u07 特殊：YUV 实际仅 89 bits=11.125 B（3 个 const run：Y 31/U 29/V 29 bits），A 6,260.75 B；QOY4−QOY3 边际 5,894 B（joint 2,242 B）；总 Δ 293 B。其 A 主导与 YUV 常量并存，说明「隐藏像素多」不等于「隐藏颜色成本高」。

### 4.2 RGBA 0x24 失败 r11a10（+37 B）

- QNC2 RGBA 0x24 = 1,625 B，QOI = 1,588 B，Δ **+37 B**；fixed = 7+4−22 = **−11 B**；payload 12,908 vs 12,528 bits = **+47.5 B**；pad 4 bits = **+0.5 B**；47.5−11+0.5=37。QNC2 1,625 = 头 7 + payload 1,613.5 + pad 0.5 + 尾 4；QOI 1,588 = 头 14 + payload 1,566 + EOF 8。
- 实际模式（rgba24_mode_ledger.csv）：COPY 180 组/540 bits（3 bit/组）、GW 9 组/709 bits（控制 117 + 载荷 592）、RUN 84 条记录/433 组/840 bits、MASK 178 组/10,819 bits（控制 1,958 + 载荷 8,861）；control 3,455 + payload 9,453 = 12,908 bits；TAIL 0。
- QOI ops：INDEX 368/2,944 bits、DIFF 7/56、LUMA 47/752、RGB 77/2,464、RGBA 122/4,880、RUN 179/5,779 px/1,432 bits。QOI 比例桥（rgba24_qoi_bridge.csv）：GW 709 vs 961.128（QNC2 少 252.13 bits）；RUN 840 vs 688.917（多 151.08）；MASK 10,819 vs 10,525.755（多 293.25）；COPY 540 vs 352.200（多 187.80）；合计 +380 bits = +47.5 B payload。→ 剩余差额在 MASK words（QOI 词表）与 COPY/RUN，不是短 RUN；copy799 已采用。
- 理论上界（rgba24_summary.json，NOT_MEASURED）：control-only 442.875 B、sparse-result-opt 1,405 B；与 +37 B 无法形成可用结论。YUVA 对 r11a10 是胜出（1,664 vs 1,958，−294 B），单列，不与 RGBA 失败混算。

### 4.3 透明隐藏 RGB 经 YUV 的残差（逐项，straight 与 legacy 分开）

| 项 | 语料 | 隐藏 px | 隐藏 RGB 非零 | Y≠16 px | |Y−16| 和 | 色度受影响样本 | Σ|ΔU|+|ΔV| | max | 背景 Y/U/V |
|---|---|---:|---:|---:|---:|---:|---:|---:|---|
| real_icon_ignore | legacy15-flatten-bg | 7,248 | 7,248 | 7,248 | 224,688 | — | — | — | 47 / 132/126 |
| real_icon_ribbon | legacy15-flatten-bg | 47,775 | 0 | 47,775 | 1,481,025 | — | — | — | 47 / 132/126 |
| real_icon_family | legacy15-flatten-bg | 49,287 | 0 | 49,287 | 1,527,897 | — | — | — | 47 / 132/126 |
| syn_icon_antialiased | legacy15-flatten-bg | 119,164 | 3 | 119,164 | 3,694,084 | — | — | — | 47 / 132/126 |
| r10a31 | round10-straight | 3,864 | 369 | 369 | 45,433 | 203 | 8,096 | 137 | — |
| r10a33 | round10-straight | 6,333 | 301 | 301 | 47,016 | 174 | 7,445 | 99 | — |
| r10a37 | round10-straight | 4,656 | 287 | 287 | 34,777 | 170 | 7,384 | 107 | — |
| r10a41 | round10-straight | 6,223 | 303 | 303 | 40,606 | 182 | 7,538 | 103 | — |
| r10a42 | round10-straight | 4,283 | 427 | 427 | 48,026 | 235 | 8,842 | 137 | — |
| r10a44 | round10-straight | 3,781 | 353 | 353 | 41,820 | 194 | 8,809 | 137 | — |
| r10a52 | round10-straight | 8,316 | 350 | 350 | 36,826 | 219 | 8,089 | 88 | — |
| r10a54 | round10-straight | 9,060 | 288 | 287 | 47,232 | 153 | 3,097 | 62 | — |
| r10u07 | round10-straight | 2,844,445 | 2,844,445 | 2,844,445 | 622,933,455 | 0 | 0 | 0 | — |
| r11a12 | round11-straight | 12,894 | 12,894 | 12,894 | 51,576 | 3,277 | 9,627 | 3 | — |
| r11a10 | round11-straight | 184 | 184 | 184 | 40,296 | 0 | 0 | 0 | — |
| r13n00 | round13-straight | 1,850,961 | 0 | 0 | 0 | 0 | 0 | 0 | — |

- 注：|Y−16| 和对 legacy15 是相对规范透明 Y=16 的差（它实际是压平背景 Y=47）；legacy15 的隐藏 RGB 不进入 YUV，`hidden_nonzero_rgb_px` 只表示 RGBA 源里透明像素的 RGB 非零（如 ignore 7,248），不能解读为 YUV 残差。
- straight 语料：r10a* 每项仅 287–427 个隐藏 RGB 非零像素；Y 残差 |Y−16| 和 3.4–4.8 万，色度受影响样本 153–235、Σ|ΔU|+|ΔV| 3,097–8,842、单样本最大 62–137。r10u07 的 2,844,445 个隐藏像素全为白色（Y=235、U=V=128）：Y 绝对和巨大但 Y 平面只是 1 个 const run 31 bits（3.875 B），色度影响 0；r11a12 是 12,894 个单一颜色（Y=20），色度影响 3,277 样本、和 9,627、max 3；r11a10 为 184 个白色隐藏像素（Y=235），色度影响 0；r13n00 为 0。r10a54 有 1 个隐藏非零像素算得 Y=16（故 Y≠16 287 vs 隐藏非零 288）。
- 结论：**保留透明隐藏颜色**；BearSheet 的隐藏残差为 0，清零省 0 B；其他 straight 项的影响量级仅为少量 Y/色度样本，且形状高度规则（r10u07/r11a10 白色、r11a12 单色）。清零或预乘需要重新定义/重生成语料，属于数据契约变更而非语法优化，不在本轮建议。若硬要做，清零后的真实字节变化需重新编码测量，NOT_MEASURED。

### 4.4 理论上界逐项对账（B）

| 项 | Δ | repeat 上界 | repeat−Δ | control 上界 | control−Δ | sparse 上界 | sparse−Δ |
|---|---:|---:|---:|---:|---:|---:|---:|
| real_icon_ignore | 103 | 380 | 277 | 1,243.75 | 1,140.75 | 3,488.5 | 3,385.5 |
| real_icon_ribbon | 1,982 | 3,901.125 | 1,919.125 | 6,930.25 | 4,948.25 | 13,022.75 | 11,040.75 |
| real_icon_family | 3,849 | 2,693.625 | -1,155.375 | 7,010.625 | 3,161.625 | 15,706.375 | 11,857.375 |
| syn_icon_antialiased | 4,770 | 7,510.75 | 2,740.75 | 11,766 | 6,996 | 26,741.75 | 21,971.75 |
| r10a31 | 13 | 366.375 | 353.375 | 1,830.5 | 1,817.5 | 8,688.5 | 8,675.5 |
| r10a33 | 410 | 614.25 | 204.25 | 1,778.25 | 1,368.25 | 6,205.625 | 5,795.625 |
| r10a37 | 362 | 379.25 | 17.25 | 1,672.25 | 1,310.25 | 8,155.375 | 7,793.375 |
| r10a41 | 631 | 614.125 | -16.875 | 1,789.75 | 1,158.75 | 6,255.375 | 5,624.375 |
| r10a42 | 167 | 426.125 | 259.125 | 1,889 | 1,722 | 9,944.375 | 9,777.375 |
| r10a44 | 271 | 362.25 | 91.25 | 1,691.5 | 1,420.5 | 9,182.5 | 8,911.5 |
| r10a52 | 998 | 685.375 | -312.625 | 1,960.875 | 962.875 | 7,052.5 | 6,054.5 |
| r10a54 | 267 | 824 | 557 | 1,795.25 | 1,528.25 | 4,596.375 | 4,329.375 |
| r10u07 | 293 | 2,724.625 | 2,431.625 | 3,712.75 | 3,419.75 | 5,459.875 | 5,166.875 |
| r11a12 | 470 | 1,160.375 | 690.375 | 2,523.125 | 2,053.125 | 8,394.625 | 7,924.625 |
| r11a10 | -294 | 233.75 | 527.75 | 570.75 | 864.75 | 1,235.375 | 1,529.375 |
| r13n00 | 33,103 | 38,564.875 | 5,461.875 | 79,507.375 | 46,404.375 | 202,671.625 | 169,568.625 |

- 定义：Δ = failure_breakdown 的实际总差（r11a10 行是 YUVA 路径 −294，RGBA 失败 +37 见 §4.2）；repeat 上界 = zero-RUN + tag0 left/up 的实际字节；control 上界 = row + zero-RUN + gap8 头 + legacy 控制；sparse 上界 = control + gap8/legacy 的 (bits − sparse floor)。三者都是把对应开销视作可消除的乐观上界，**NOT_MEASURED**；`−Δ` 为负不代表「不能改语法」，只表示该单项上界不足以覆盖该项差额。r13n00 的 repeat−Δ=+5,461.875 B 是 16 项中最大的；real_icon_ribbon（+1,919.125）、syn_icon_antialiased（+2,740.75）、r10u07（+2,431.625）也有正余量，但其 Δ 分别只有 1,982/4,770/293 B，不能与 BearSheet 的 33,103 B 绝对差并论。其他小项的 repeat 上界虽常大于自身 Δ（绝对量均 <4 KB），但项自身差额太小（最大 real_icon_ribbon 1,982 B），且上界是乐观归零假设，不能作为语法改动依据。

## 5. 结构结论与建议

1. **不改语法（本轮决定）**：不修改 §3.4 copy799 已采用策略、不新增操作码、不改 RUN/COPY_UP/GH/gap8/容器；参考 800 行预算与工程层可用查表/展开/宽读/精确剪枝/独立 workspace 的分离保持。依据：16 项中 15 个 YUVA 失败合计 +47,689 B 的 69.4% 来自单个 BearSheet；其 tile 差额的 71.7% 在 A0 平坦透明区；隐藏 RGB 贡献 0；repeat 上界 38,564.875 B 虽大于 33,103 B，但要求把重复信令降到接近 0（NOT_MEASURED），而当前 zero-RUN 已 13 bit/token、tag0 4/9 bit；QOY 的 94.11% 2×2 块 RUN 是块级/覆盖范围的结构优势，不是当前 16-sample 平面语法可局部修补的。改语法需要重做运行模型、全量重验 148 RGBA/119 YUVA 与规范，证据不支持本轮直接动。
2. **保留透明隐藏颜色**：不修改 straight RGBA→YUVA 的数据生成、不做预乘/去透明 RGB/清零；legacy15 的固定背景压平是旧语料约定，单独报告（透明区 Y=47/U=132/V=126），不应与 straight 隐藏 RGB 残差混用。BearSheet 隐藏 RGB 全 0；其他 straight 项的影响小且规则；清零对 BearSheet 省 0 B，不值得破坏数据契约。
3. **若后续要缩 BearSheet 差距**：建议先在独立工程原型/实验层（不进参考/规范）验证「更长跨块/跨行 RUN、整块复制、透明/常量行更紧凑信令」类方案，并在完整 148 RGBA/119 YUVA 与规范 800 行/解码代价上复核；本轮上界只是筛查工具，不能当收益承诺。继续不做 SIMD/CUDA/产品集成；最终计时由 perf14 负责，本报告无速度结论。
4. **小项**：14 项 YUVA 失败合计 +14,586 B，A gap 总 1,566.875 B（对边际）、YUV gap 总 13,156.25 B（对 QOY3，含负项）；r11a10 RGBA +37 B 的增量来自 MASK +293.25 bits、COPY +187.80 bits、RUN +151.08 bits，被 GW −252.13 bits 部分抵消；均不足以支持语法改动。r11a10 不删除，也不因 +37 B 调整验收。

## 6. 交付物、哈希与复跑

- 报告：[REPORT.md](REPORT.md)；脚本：[alpha_ledger.py](scripts/alpha_ledger.py)、[analysis_common.py](scripts/analysis_common.py)、[analyze_all.py](scripts/analyze_all.py)、[analyze_rgba.py](scripts/analyze_rgba.py)、[qoy_blocks.py](scripts/qoy_blocks.py)、[rgba_ledger.py](scripts/rgba_ledger.py)、[encode_failures.py](scripts/encode_failures.py)、[make_failure_items.py](scripts/make_failure_items.py)、[merge_header.py](scripts/merge_header.py)、[restore_bear.py](scripts/restore_bear.py)、[build_tools.sh](scripts/build_tools.sh)、[qoy_tool.c](scripts/qoy_tool.c)、[qoi_tool.c](scripts/qoi_tool.c)、[summarize.py](scripts/summarize.py)。
- 实际结果（tracked 小 CSV/JSON，均在 `research/qoi-next/round14-alpha/results/`）：`failure_codecs.csv`、`failure_breakdown.csv`、`qoy_summary.csv`、`plane_ledger.csv`、`k_hist.csv`、`legacy_tags.csv`、`gap_gamma_hist.csv`、`zero_run_hist.csv`、`region_ledger.csv`、`joint_repeat.csv`、`tile_patterns.csv`、`bounds_summary.csv`、`bear_tile_top_positive.csv`、`bear_tile_top_negative.csv`、`hidden_rgb.csv`（1,927 B，无 boundary）、`hidden_residual.csv`、`items_summary.csv`、`mechanism_summary.csv`、`repeat_gap_summary.csv`、`boundary_summary.csv`、`alpha_class_summary.csv`、`joint_summary.csv`、`tile_summary.csv`、`bear_tile_summary.csv`、`bounds_reconcile.csv`、`audit.json`、`rgba24_*.csv/json`。
- 超大原始明细（ignored，路径/字节/SHA-256）：
  - `bin/qoi-next-research/build-alpha14/detail/hidden_rgb_with_boundary.csv`：22,500,352 B，`01d727128aee8afade930f1e7dc23375e6b0abc471cbf8a41cf1a286f1bd6801`。
  - `bin/qoi-next-research/build-alpha14/detail/bear_tiles_all.csv`：2,947,460 B，`9885b27990d9de6ea2e71d664dc6b8cbdbb6577db2a184b5adb7025c6fc6cf4e`。
- `audit.json` 的 `finalize` 记录：items=16、yuva_failures=15、rgba_failures=[r11a10]、checks 全 1、bad=[]、identity_bad=[]、zero_run_short_1_3_tokens_total=0、corpus_conventions、tool_digests、detail_files 与结果 artifacts 的字节/SHA。
- 复跑（worktree 根；gcc 构建建议 WSL，纯 Python 汇总 Python 3 即可；按需）：
  ```sh
  bash research/qoi-next/round14-alpha/scripts/build_tools.sh
  python research/qoi-next/round14-alpha/scripts/make_failure_items.py
  python research/qoi-next/round14-alpha/scripts/encode_failures.py
  python research/qoi-next/round14-alpha/scripts/analyze_all.py
  python research/qoi-next/round14-alpha/scripts/analyze_rgba.py
  python research/qoi-next/round14-alpha/scripts/summarize.py
  ```
  本轮未重跑前四个重步骤（沿用已生成实际流/结果），只补跑 `summarize.py`；`analyze_all.py` 已修正 hidden boundary 字段与 bear_tiles_all 输出路径。
- 未做/不做：未做最终计时、吞吐、指令数、周期、SIMD/CUDA、产品集成；未改实现者/参考/规范/旧 raw/其他 agent 目录；未 git add/commit/stage；round14-newdata 尚未产出，不含新素材；本报告所有上界均非实测节省。
