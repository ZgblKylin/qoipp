# QOI Next 第二十三轮研究报告：YUV 4:4:4 块核可行性隔离实验（I444 / YUVA444P）

> **研究状态：隔离实验完成；综合未达 Go（行数否决 + I444 解码 Go 线边界），归档为研究结果。** 冻结 E+（release22）一字未改：不并入 QNC4、不重开 E+ 封板、否决官方双 444 格式。本轮只做隔离实验与 QP 去 YUV 消融，不修改任何冻结标准。
> **关键实测**：QNC4 的 16 样本 SWAR 块核扩到 I444/YUVA444P 技术成立。32×1 六块几何在 449 项派生集上 I444 **5.1664 bpp**（QP 6.2482，**−17.31%**）、YUVA444P **5.1975 bpp**（−17.39%）；正确性、SIMD 块对拍、420/422 零回退全部通过。仅 32×1 原型即 **1,560 counted > 1,400 止损 / 1,450 Go 线**；I444 解码同台比值中位 **1.246×**，距 1.25× Go 线 −0.3%。按完整 Go/No-Go 表综合未达 Go。
> **版本状态**：`QNC3-spec16` 与历史草稿 `QNC3-spec21` 均已被 QNC4 取代并作废，当前唯一有效的扩展规范为 QNC4，QP 主标准不变。实验 flags `0x81/0x95/0x89/0x9D` 只存在于隔离原型，不构成规范变更。

本轮回应用户提问「既然 4:2:0 / 4:2:2 可以通过调整参数复用块核，能否反过来把参数拉满，做 YUV 4:4:4 编码」，先以 `/agy-headless`（`gemini-4-neon-xhigh`）讨论可行性，再在隔离目录实施 32×1 / 16×1 双几何对照与 QP 去 YUV 消融。子报告：[exp23_yuv444](../research/qoi-next/exp23_yuv444/REPORT.md) · 迭代前讨论 [design_yuv444](../research/qoi-next/round23/agy/design_yuv444_response.md) / [prompt](../research/qoi-next/round23/agy/design_yuv444_prompt.md) · 迭代后验收 [post_round23](../research/qoi-next/round23/agy/post_round23_response.md) / [prompt](../research/qoi-next/round23/agy/post_round23_prompt.md) · 冻结包 [release22](../research/qoi-next/release22/README.md) · 上一轮 [validation-22](qoi-next-validation-22.md)。

## 0. 结论摘要

- **可行性成立**：QNC4 的 16 样本 SWAR 块编解码器面向任意 1–16 样本数组，不感知色度采样率；把采样 trait 从 `sx=2, sy∈{2,1}` 扩到 `sx=1, sy=1` 后，全部 16 个块 tag（含 ZERO、FIXED、SPARSE、ESC、HALF_FIXED）与既有 AVX2/NEON 块核可 100% 原样复用，组级语法只需新增几何与头字段。
- **32×1 六块胜出**：`32×1`（2Y+2U+2V[+2A]，4 B 零浪费头，复用 422 的两块 Alpha 子头）实测 I444 **5.1664 bpp**，低于 Go 线 5.62 bpp，较冻结 QP **省 17.31%**；YUVA444P **5.1975 bpp**（省 17.39%）；16×1 为 5.5048 / 5.5284 bpp，比 32×1 差约 6.2%。
- **正确性全通过**：合成与负向测试 5,889 checks 在 O2、ASan+UBSan、aarch64 QEMU 下 0 失败；449 项派生数据 × I444/YUVA444P × 32×1/16×1 共 1,796 流回环 0 失败；simd17 AVX2/NEON 60,612 块对拍 PASS；旧 QNC4 解码器拒绝 4 个新 flags。
- **420/422 零回退**：449 项 × 4 布局（I420/YUVA420P/I422/YUVA422P）字节与冻结 QNC4 完全相同（I420 522,141,951 B、YUVA420P 526,627,097 B、I422 627,084,216 B、YUVA422P 631,860,561 B，逐布局哈希相同）；perf14 的 i420_strat / yuva_strat 流逐项相同，`instr/B` 最大退化 +0.17%（≤1.0% Go 线）。
- **吞吐无 No-Go，Go 线边界**：102 项固定子集短筛中，I444 32×1 对 QP 编码三次比值 1.227/0.982/1.045（中位 1.045×），解码 1.209/1.293/1.246（中位 1.246×，差 Go 线 0.3%）；YUVA 32×1 对 QP 编码中位 1.191×、解码 1.403×，稳健过 Go 线；No-Go（编 <0.85×、解 <1.10×）均未触发。
- **行数否决**：冻结 QNC4 1,382 counted；exp23 实验头（32×1 + 16×1 + 容器）**1,755**；仅 32×1 **1,560**（+178）、仅 16×1 1,606（+224），均破 1,400 止损并超 1,450 Go 线。2 页 PDF 未重排，现有 QNC4 已用 7.6pt 正文 / 6.9pt 表格、4.5–5.5 mm 边距，444 几何与 flag 能否压入 2 页存疑。
- **QP 去 YUV 消融**：`qoi_unified.h` 340 + `qoi_unified_core.h` 222 = **562 counted**（750→562，−188 / −25.1%），分号 286（vs 357），两头字节合计 **23,152 B**（14,139 + 9,013）；256 项 RGB/RGBA 字节 504,117,674 B 与冻结完全相同，`instr/B` 四比值 1.0000，MB/s 在 ±5% 噪声内无退化。
- **综合判定与处置**：未达 Go。不并入 QNC4、不修改冻结 E+（release22）、否决双 444；归档为第 23 轮研究结果。若用户明确选择方案 A，需先确认 §6 的四项取舍并另开一轮实施。

## 1. 与 neon 的预先讨论结论

- **讨论对象**：`gemini-4-neon-xhigh`，conversation **`9feb0200-ba28-47e9-b631-676580c5468e`**；提示词与响应见 [design_yuv444_prompt.md](../research/qoi-next/round23/agy/design_yuv444_prompt.md)、[design_yuv444_response.md](../research/qoi-next/round23/agy/design_yuv444_response.md)。
- **技术判断**：完全可行。块核 `qn_enc_core` / `qn_dec16` / `qn_dec_tail` 与 `qn_plan` / `qn_emit` / `qn_dec_blk` 对任意一维 1–16 样本数组工作；16×1 与 32×1 均只改变组级几何、头字段与预测锚点，块 tag 语义不变。
- **精确几何**：16×1 为 1Y+1U+1V[+1A]，普通组头 3 B（17 bit，高 7 位必须为 0；YUVA 合并 A 字段时为 22 bit，高 2 位必须为 0），单块 A 子头 1 B；头开销 3 B/48 raw B = 0.500 bpp。32×1 为 2Y+2U+2V[+2A]，普通组头 4 B 恰用满 `2+6×5=32 bit`，零位浪费；直接复用 422 的两块 A 子头（`qn_enc_alpha/qn_dec_alpha`）与 `pw/n0/n1` 尾组几何；头开销 4 B/96 raw B = 0.333 bpp，与 I420 相同。
- **收益预测**：预计 I444 5.1–5.5 bpp（vs QP 6.2482 bpp），解码更快；机理是平面分离后 U/V 低频块常落入 ZERO/FIXED/SPARSE，而 QP 像素核在无绿相对变换的自然图上 DIFF 易退化为 2–3 B/px。
- **代价预警**：QNC4 已 1,382 counted，距 1,400 止损仅 18 行；扩入 444 预计破 1,400（仅 32×1 约 +40–60 至 1,430 左右，16×1 约 +80–110），且 2 页 PDF 排版极紧；再叠第三套特化还可能加剧 gate22 已记录的 420 相对 exp19 解码回退。
- **架构推荐**：方案 C（保持 E+ 冻结、隔离实验验证）为首选；方案 A（QP 纯 RGB + QNC4 统一全 YUV）须待实测硬数据后再议；方案 B（官方双 444 格式）违背 KISS，坚决否决。若未来采用 444，推荐 32×1-only 并把 444 做成 `sx=1` 采样 trait 合并进 420/422 共享循环。
- **Go/No-Go 线（本轮验收依据）**：Go = 449 项回环 0 失败；I444 聚合 bpp ≤5.62（较 QP 省 ≥10%）；短筛 I444 编 ≥1.0× QP、解 ≥1.25× QP；420 字节 0 diff 且 `instr/B` 退化 ≤1.0%；总计行 ≤1,450 且可排入 2 页。No-Go = I444 >5.93 bpp，或编 <0.85× / 解 <1.10× QP，或 420 `instr/B` 再恶化 >1.5%。

## 2. exp23 实现与正确性、SIMD、420 副作用

- **隔离实现**：只读复制 `release22/ext_yuv/qoi_yuv.h` → [qoi_yuv444_exp.h](../research/qoi-next/exp23_yuv444/qoi_yuv444_exp.h)；16 样本 SWAR 块原语逐字节未改，提取的 29,181 B 代码块 SHA-256 在冻结版与实验版同为 `940fd421aa849e1e54eb2efb8dc98b314dcbc387b7d3ddfa429fe25c2b22dd24`（`results/block_code_identity.txt`）。容器沿用 QNC4 14 B 头；实验 flags `0x81`=I444 32×1、`0x95`=YUVA444P 32×1、`0x89`=I444 16×1、`0x9D`=YUVA444P 16×1；旧 flags 保持原义。
- **32×1 语法要点**：`ngx=ceil(W/32)`、`ngy=H`，每组 `pw=min(32,W−x0)`、`n0=min(pw,16)`、`n1=max(pw−16,0)`；普通组头 `bits0..1=kind`、`bits2..6=Y0`、`7..11=Y1`、`12..16=U0`、`17..21=U1`、`22..26=V0`、`27..31=V1`，field=`pred|(tag<<1)`；载荷顺序 `Y0,Y1,U0,U1,V0,V1`，kind=3 时跟 422 的两块 Alpha 子头；`kind=1` 跨行 zero-run（最大 286 组 = 9,152 px）与 `kind=2` 短组语法零修改；行首 LEFT=0，UP 仅 `gy>0`。
- **16×1 语法要点**：`ngx=ceil(W/16)`，每组 1Y+1U+1V[+1A]；3 B 头 `bits17..23` 必须为 0（YUVA kind=3 时 `bits17..21` 作为 A 字段、`bits22..23` 必须为 0）；单块 A 子头 `am=0` UP-copy、`am=1` CONST+值、`am=3` 直接携带 field，`am=2` 一律拒绝。
- **负向严格性**：保留位非 0、32×1 空半块 field 非 0、kind=2 保留位 `0xE4`、非 YUVA 的 kind=3 / achg、首行 kind=2 yup、首行块 UP、zero-run count=0 或超尾、任意截断、尾随字节、未知 flags、hflags!=0 等全部返回错误；旧 QNC4 解码器对四个新 flags 返回 `ERR_FLAGS`，不会静默误解（`results/old_reject.txt`）。

| 正确性项目 | 结果 | 证据 |
|---|---|---|
| 合成/边界/负向测试 O2 | checks=5889 failures=0 | `results/tests_o2.txt` |
| 同测试 ASan+UBSan | 5889 / 0，退出 0 | `results/tests_san.txt` |
| aarch64 QEMU（cortex-a76） | 5889 / 0；静态严格编译 0 告警 | `results/tests_aarch64_qemu.txt`、`results/logs/strict_tests_aarch64.txt` |
| 449 项派生 × 4 变体全量回环 | 1,796 流 0 失败；`SUMMARY items=449 bad=0 rt_fail=0 qp_mismatch=0` | `results/real_o2_444.txt`、`real_o2_444.csv` |
| ASan+UBSan 派生抽样 61 项 × 4 变体 | 0 失败 | `results/real_san_444.txt` |
| aarch64 QEMU 派生抽样 18 项 × 4 变体 | 0 失败 | `results/real_aarch64_qemu_444.txt` |
| simd17 AVX2 / NEON 60,612 块对拍重跑 | 0 failures，PASS ×2 | `results/simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt` |
| 冻结块原语未改 | 29,181 B 代码块 SHA-256 相同 | `results/block_code_identity.txt` |
| 旧 QNC4 解码器拒绝新 flags | 4 个新 flags `parse=4/decode=4 ERR_FLAGS`，旧 flags 接受 | `results/old_reject.txt` |

- **420/422 副作用（同一 `enc_digest.c`，冻结头 vs 实验头）**：449 项分别编码 i420 / yuva420p / i422 / yuva422p，完整流字节含 14 B 头；总量为 i420 **522,141,951 B**、yuva420p **526,627,097 B**、i422 **627,084,216 B**、yuva422p **631,860,561 B**，ref/exp 逐布局 FNV-1a 哈希与字节完全一致（`results/side_*_{ref,exp}.txt`）。
- **perf14 插件对照**（`exp23_plugin.c` 仅暴露 420 ABI，对比冻结 `ref21yuv.so`）：i420_strat 25 项流字节逐项相同，encode `instr/B` 18.376→18.364（0.9994×）、decode 10.851→10.869（**1.0017×**）；yuva_strat 32 项流相同，encode 8.173→8.135（0.9954×）、decode 4.519→4.504（0.9968×）；`instr/B` 最大退化 **+0.17%** ≤1.0% Go 线，无 420 副作用（`results/timing_420_side_effect.json`）。

## 3. 压缩率与吞吐短筛

数据口径：449 项由 `bin/data` 的 292 rgb24 + 157 rgba32 按冻结 `monotonic444.c` 公式逐像素派生全分辨率 Y/U/V/A（BT.601 limited-range），共 1,227,064,457 像素；**非原生 4:4:4 采集数据，无 QOY444 上游基线**。QP 基线在同源复算中与冻结 `monotonic.csv` 449/449 相等（`qp_mismatch=0`）；QP 12 B 头与 exp23 14 B 头均计入。

| 分组 | 项/像素 | exp32 I444 | YUVA444P | exp16 I444 | YUVA444P | QP I444 | QP YUVA444P | 32×1 I444 节省 |
|---|---|---|---|---|---|---|---|---|
| 全部 | 449 / 1,227,064,457 | **792,433,217 B / 5.1664 bpp** | **797,210,380 / 5.1975** | 844,345,973 / 5.5048 | 847,967,929 / 5.5284 | 958,362,300 / 6.2482 | 965,086,381 / 6.2920 | **17.31%**（YUVA 17.39%） |
| rgb24（不透明源） | 292 / 1,104,573,212 | 738,474,587 / 5.3485 | 738,808,580 / 5.3509 | 787,238,991 / 5.7017 | 787,239,283 / 5.7017 | 902,996,456 / 6.5401 | 902,996,456 / 6.5401 | **18.22%** |
| rgba32（含真实 alpha） | 157 / 122,491,245 | 53,958,630 / 3.5241 | 58,401,800 / 3.8143 | 57,106,982 / 3.7297 | 60,728,646 / 3.9662 | 55,365,844 / 3.6160 | 62,089,925 / 4.0551 | **2.54%**（YUVA 5.94%） |

- **逐项胜负（32×1 I444 vs QP I444，容器对等口径）**：全 449 项 **胜 210 / 负 239 / 平 0**；rgb24 **胜 160 / 负 132**，rgba32 **胜 50 / 负 107**。总量优势由大尺寸自然/游戏 rgb24 项主导，小图标/UI/透明项上 QP 的 INDEX64 常更小；16×1 逐项为胜 166 / 负 283。
- **同源单调性**：I420 **3.4042** < I422 **4.0884** < exp23 I444 **5.1664** < QP I444 **6.2482** bpp；YUVA420P **3.4334** < YUVA422P **4.1195** < exp23 YUVA444P **5.1975** < QP YUVA444P **6.2920** bpp。
- **LZ4 对照**：仅 102 项固定子集的 raw block level1（非 Frame）；LZ4 I444 bpp 5.6698、YUVA 5.8524；exp32 I444 **3.4580**（比 LZ4 小 **39.0%**）、YUVA 3.6024（小 38.4%）。该子集内容偏混合，QP 在此仅 3.5941 bpp，权威压缩率以全 449 项表为准。
- **压缩率判定**：I444 5.1664 ≤ 5.62 → **Go**；No-Go 线 5.93 未触发；YUVA 5.1975 同样达标。

吞吐短筛方法：WSL2 gcc 16.2.1 `-O2`、Intel i9-9900K 16 vCPU；`sched_setaffinity` 绑 CPU9 或 CPU11；`CLOCK_MONOTONIC_RAW` 计时；`perf_event_open` 同步读 HW instructions 与 CPU cycles（所有运行 `hw_ok=1`）；每轮时间窗 ≥ target_ms（3×80 / 5×80 / 7×80 ms），窗内反复遍历 102 项；loadavg 0.55–1.49。exp23 与 QP 均测核心整图入口（headerless `qy_yuv_encode/decode` vs `qpu_encode_planar444/qpu_decode_planar444`），LZ4 为 raw block level1；与旧 public API 参考值口径不同，同台比值与 `instr/B` 是本轮判据。

| 运行 | 环境 | exp32 I444 编/解 MB/s | QP I444 编/解 | 比值 编/解 | exp32 YUVA 编/解 | QP YUVA 编/解 | 比值 编/解 |
|---|---|---|---|---|---|---|---|
| run1 `bench_102.json` | CPU9，3×80ms，loadavg 0.97 | 743.78 / 1261.14 | 606.11 / 1043.17 | **1.227 / 1.209** | 702.48 / 1263.37 | 586.37 / 782.98 | 1.198 / 1.614 |
| run2 `bench_102_cpu11_5x.json` | CPU11，5×80ms，loadavg 0.98 | 708.34 / 1342.02 | 721.47 / 1037.90 | **0.982 / 1.293** | 722.69 / 1204.77 | 624.69 / 858.41 | 1.157 / 1.403 |
| run3 `bench_102_cpu9_7x.json` | CPU9，7×80ms，loadavg 0.55 | 766.71 / 1285.24 | 733.63 / 1031.15 | **1.045 / 1.246** | 704.86 / 1214.70 | 591.97 / 899.61 | 1.191 / 1.350 |

- **同台比值**：I444 32×1 / QP 编码 1.227 / 0.982 / 1.045（中位 **1.045×**，2/3 达 ≥1.0）；解码 1.209 / 1.293 / 1.246（中位 **1.246×**，距 1.25× Go 线 −0.3%，1/3 达线）。YUVA 32×1 / QP 编码中位 **1.191×**、解码中位 **1.403×**，稳健通过 Go 线。No-Go（编 <0.85×、解 <1.10×）三次均未触发。
- **`instr/B`**：exp32 I444 编 **10.58** / 解 **6.11**，QP I444 12.11 / 6.22（编 −12.6%，解 −1.8%）；exp32 YUVA 11.55 / 6.55，QP YUVA 14.24 / 7.64（−18.9% / −14.3%）；exp16 I444 12.73 / 6.53。`instr/B` 三次运行完全一致；`cycles/B` 同向改善（run1：I444 5.50/3.17 vs QP 6.59/3.96）。
- **32×1 vs 16×1**：bpp 5.1664 vs 5.5048（少 6.2%），`instr/B` 10.58/6.11 vs 12.73/6.53（少 17%/6%）；32×1 在压缩率与指令数上明确胜出，推荐 32×1。
- **口径纠正（post-round23 独立复核，不改变结论）**：`bench_exp23.c` 按源图布局累计 `raw_n`（102 项合计 133.68 MB）作全部配置的统一分母，而非按 I444（121.20 MB）或 YUVA444P（161.60 MB）分算。**同格式比值（32×1/QP、32×1/16×1、32×1/LZ4）分子分母精确消去，结论完全有效**；绝对值上 I444 MB/s 高估 +10.3%（真实 32×1 编约 **642–695**、解约 **1,143–1,217** MB/s），YUVA 低估 −17.3%（真实编约 **849–874**、解约 **1,456–1,527** MB/s）。同时 8 配置串行非交错使单次比值波动偏大（QP 自身 606→721→734 MB/s）；正式速度需修复口径、改为交错测试并在静默环境重测，不能把本轮短筛当作最终性能。

## 4. 行数账本与 QP 去 YUV 消融

行数由 `tools18/count_lines18.py` 统计：

| 文件 | counted | 分号 | bytes | 备注 |
|---|---:|---:|---:|---|
| QNC4 冻结 `release22/ext_yuv/qoi_yuv.h` | 1,382 | 916 | 58,033 | 已超 1,350 目标，距 1,400 止损 18 行 |
| exp23 实验头（32×1 + 16×1 + 容器） | **1,755** | 1,179 | 75,171 | 相对冻结 +373 counted |
| 仅 32×1（临时副本实测） | **1,560** | — | — | **+178 counted**，超 1,400 止损与 1,450 Go 线 |
| 仅 16×1（临时副本实测） | **1,606** | — | — | +224 counted |
| QP 冻结 `release22/core/qoi_unified.h` + `qoi_unified_core.h` | 503 + 247 = **750** | 357 | 32,552 | 7/7 PASS |
| QP RGB-only 消融 `qp_rgb_ablation/` 两头 | 340 + 222 = **562** | 286 | **23,152**（14,139 + 9,013） | **−188 counted（−25.1%）**，−71 分号，−9,400 B（−28.9%）；7/7 账面 PASS |

- **2 页 PDF**：本轮未重排、未验证。现有 `QNC4-spec.pdf` 已用 7.6pt 正文 / 6.9pt 表格（下限 6.8pt）与 4.5–5.5 mm 边距，增加 444 几何、flags、子头与锚点能否保持 2 页存疑，须重排实证后才可承诺。
- **重构估算**：exp23 原型为清晰/隔离把 444 循环独立复制在 `qn_encode_sy/dec_sy` 之外；若未来把 444 做成 `sx=1` 采样 trait 合并进 420/422 共享循环，neon 估计增量可降至 ~40–60 counted（~1,422–1,442），仍 >1,400 止损，接近 1,450 Go 线；**本轮未实现该重构**，行数账本以实测原型为准。
- **QP 去 YUV 消融**（`qp_rgb_ablation/qoi_unified.h`、`qoi_unified_core.h`）：删除 YUV trait 变换、`qpu_planar_*`、`planar444` hook 与公开 API、`qpu_view` 的 yuv3/yuv4 与 model 分支，`qpu_parse` 只接受 model=RGB(0)。256 项 RGB/RGBA（perf14 六集合计）冻结 vs 消融字节均为 **504,117,674 B**、哈希 `dd6d7fd4a9e63faa` 相同、失败 0（`results/rgb_ablation_{ref,ablation}.txt`）；`instr/B`：rgb_strat 编 16.697→16.697、解 10.326→10.326，rgba_strat 编 4.147→4.147、解 2.518→2.518，四比值均 1.0000；MB/s 比值 0.951–1.048，处于 ±5% 噪声内无退化（`results/timing_rgb_ablation.json`）。
- **文档订正**：post-round23 复核指出两处需订正的数字：QP 消融两头字节合计实为 **23,152 B**（非 23,143 B）；I444 编码三轮范围为 **708–767 MB/s**（非 708–793 MB/s）。本报告采用订正值；`exp23_yuv444/REPORT.md` 两处笔误的订正属 exp23 写入范围，待 lead / exp23 处理。

## 5. Go / No-Go 判定与 post-round23 交叉验收

| Go 条件 | 实测 | 判定 |
|---|---|---|
| 449 项回环 0 失败 | 1,796 流 + 合成 5,889 + San/QEMU 抽样均 0 失败 | **PASS** |
| I444 聚合 bpp ≤5.62（较 QP 省 ≥10%） | **5.1664**（省 17.31%）；YUVA 5.1975（17.39%）；16×1 5.5048 也达标 | **PASS（压缩率 Go）** |
| 短筛 I444 编 ≥1.0× QP | 1.227 / 0.982 / 1.045，中位 **1.045×**（2/3 轮） | **边界通过** |
| 短筛 I444 解 ≥1.25× QP | 1.209 / 1.293 / 1.246，中位 **1.246×**（1/3 轮，距线 −0.3%） | **边界未闭合** |
| YUVA 对照 | 编中位 1.191×、解中位 1.403× | **PASS** |
| 420 bytes 0 diff 且 `instr/B` 退化 ≤1.0% | 4×449 流字节相同；最大 +0.17% | **PASS** |
| 总计行 ≤1,450 且可排入 2 页 | 32×1-only **1,560**；双几何 **1,755**；2 页未重排 | **FAIL（行数否决）** |
| No-Go：I444 >5.93 bpp | 5.1664 | 未触发 |
| No-Go：编 <0.85× / 解 <1.10× QP | 最小 0.982× / 1.209× | 未触发 |
| No-Go：420 `instr/B` 再恶化 >1.5% | 最大 +0.17% | 未触发 |

- **exp23 正式判定**：压缩率 Go；正确性 / SIMD / 420 全 PASS；吞吐无 No-Go 但 I444 解码 Go 线边界未闭合、编码一轮 0.982× 边界；行数 FAIL（32×1 1,560 > 1,400 止损 / 1,450 Go 线）→ **综合未达 Go**。不并入 QNC4、不修改冻结 E+（release22）、否决双 444；归档研究结果。
- **post-round23 交叉验收**：`gemini-4-neon-xhigh`，conversation **`c596ddd7-fc93-401d-943a-a594358de3a7`**；提示词与响应见 [post_round23_prompt.md](../research/qoi-next/round23/agy/post_round23_prompt.md)、[post_round23_response.md](../research/qoi-next/round23/agy/post_round23_response.md)。结论：**完全认可** exp23 的 Go/No-Go 与「技术可行、潜力大，但当前预算下不并入 E+」；核对 5,889 / 1,796 / 60,612 / 四布局哈希 / 5.1664 bpp / 562 counted / 23,152 B 等硬证据；指出 `raw_n` 口径与两处文字微瑕（不改变结论）；**无需补充新实验，可直接归档提交**（冻结 release22 与 E+ 一字不动）。
- **给用户的简明答复**：可以做，压缩率与块级并行潜力显著；32×1 六块实测 I444 5.1664 bpp（省 17.31%），指令数与吞吐整体优于或持平 QP 像素核，明显优于 16×1。但在现行行数/页数约束下不建议并入已封板的 E+，且不做官方双 444。449 项为 RGB/RGBA 派生数据，非原生 4:4:4、无 QOY444 基线；聚合节省由大 rgb24 项主导（rgba32 仅省 2.54%，YUVA −5.94%），全量逐项实为 210 胜 / 239 负。

## 6. 若推进方案 A 的取舍与最小下一步

方案 A = 「QP 纯 RGB（562 counted）+ QNC4 全 YUV 32×1-only」。推进前需用户书面确认以下四项：

1. **QNC4 预算放宽**：原样合入 32×1 需将 QNC4 预算由 1,400 止损放宽至 **≥1,560**；若先做 `sx=1` 编译期采样 trait 合并（把 444 并入现有共享循环），有望压回 **~1,420–1,450**，但仍破 1,400 止损，必须放宽预算。
2. **2 页规范重排**：现有 QNC4 PDF 已贴近 7.6pt / 6.9pt 排版下限；须先试排验证能否容纳 32×1 几何与四个新 flag，否则需接受超过 2 页。
3. **QP 收缩代价**：QP 删 YUV 后降至 562 counted 且 RGB 零回归（实测），但会破坏 release22 主标准对 I444/YUVA444P 的兼容，并失去 `qpu_view` 对 NV24/AYUV 的零拷贝读写；需重走 QP 规范 / `gate22` / `wide22` / 独立复核全套流程。
4. **吞吐静默复核**：须修复 `bench_exp23.c` 的 `raw_n` 字节口径、改为配置交错测试，并在静默环境复核 I444 解码 1.25× Go 线（同时确认编码 1.0× 线）；合并 trait 后还须验证 `i420_full320` 不再进一步恶化。

**最小下一步（本轮不做）**：① 先取得用户对上述 4 项取舍的明示决定；② 若选择推进，单开一轮依次完成 `sx=1` 合并与行数审计 → 2 页 PDF 试排 → 修复 bench 口径并交错/静默复测 → 更新 QP 规范与 QNC4 规范、重跑受影响 gate/wide/verify；③ 若用户不接受放宽行数或规范重排，则保持 release22 E+ 封板，444 仅保留为隔离实验记录。

## 7. 限制与未覆盖

- 449 项是 RGB/RGBA 按既有公式派生的 4:4:4 数据，**不是原生 4:4:4（相机/视频）**；QOY 无 4:4:4 模式，没有 QOY444 上游基线，不能声称对 QOY 的胜负。
- 吞吐为非最终短筛：WSL2 / i9-9900K 共享主机，无 cache 预热控制与频率锁定；`raw_n` 统一分母导致绝对 MB/s 偏差（I444 高估 +10.3%、YUVA 低估 −17.3%）；8 配置串行非交错使单次比值波动偏大，I444 解码 Go 线未稳定达标；正式性能必须重做基准。
- 未对 32×1 / 16×1 的组级调度与头编解码写 AVX2/NEON 实现，也未测 SIMD 吞吐；本轮仅验证未改的 16 样本块核（simd17 60,612 块 AVX2+NEON QEMU 通过、块代码 SHA 相同）。SIMD/SIMT 兼容性在该层级成立，组级性能不能由本轮推算。
- aarch64 仅 QEMU 功能验证（静态编译 0 告警），不用于性能/周期结论。
- 2 页 PDF 未重排/验证；行数仅 `tools18` 统计（含临时单变体副本）；`sx=1` trait 合并行数为估算，未实现。
- 逐项比较中 32×1 I444 仍负于 QP 239/449 项（小 UI/图标/透明项），实际选型需按内容分布；聚合优势由大 rgb24 项主导。
- LZ4 对照为 raw block level1（非 Frame），仅 102 项子集；容器沿用 `QNC4` magic + 新 flags 仅为隔离实验，不是最终版本号/规范。
- `exp23_yuv444/REPORT.md` 仍保留两处笔误（23,143 B 与 708–793 MB/s），本报告采用经原始日志核实的订正值（23,152 B、708–767 MB/s）；该报告订正不在本任务写入范围。
- 本轮未修改 release22 / c99ref21_* / qnc4-spec22 / wide22 / gate22 等冻结目录；若后续并入需重新跑 gate22 / wide22 / 独立复核全套流程，不能引用本实验替代。

## 8. 交付、证据与复现

- **本轮写入范围**：本报告 `docs/qoi-next-validation-23.md`（新增）与 `research/qoi-next/README.md`（首段加 23 轮链接、历史长段末追加 23 轮摘要，保留原文与 QNC3 作废提示）；隔离实验由 task-123（`exp23-yuv444`）写入 `research/qoi-next/exp23_yuv444/` 与 ignored `bin/qoi-next-research/build-exp23-yuv444/`；讨论记录在 `research/qoi-next/round23/agy/`。未 git add/commit/stage。
- **Timeline / 任务**：`tree=tree-ab623d513a10af3a`（QOI Next 第 23 轮：YUV 4:4:4 块核可行性隔离实验），tasks=`finalize`；共享任务 `task-123`（exp23_yuv444 隔离实验，已完成）、`task-124`（第 23 轮总报告与研究索引更新，本任务）。
- **交付文件**：`exp23_yuv444/` 下 `qoi_yuv444_exp.h`、`qp_rgb_ablation/qoi_unified.h`、`qp_rgb_ablation/qoi_unified_core.h`、`tests_exp23.c`、`real_check_exp23.c`、`bench_exp23.c`、`bench420_compare.py`、`bench_rgb_ablation.py`、`rgb_ablation_check.c`、`enc_digest.c`、`old_reject.c`、`exp23_plugin.c`、`make_subsets.py`、`analyze_compression.py`、`block_hash.py`、`line_variants.py`、`summarize_bench.py`、`repair_bench_json.py`、`build.sh`、`REPORT.md`、`results/`。
- **关键证据**：`results/tests_{o2,san,aarch64_qemu}.txt`（5,889/0）；`real_o2_444.txt`（1,796 流 0 失败、QP 与冻结逐项相等）；`compression_summary.{json,txt}`（全量压缩率、分拆、单调、逐项胜负）；`bench_102*.{json,txt}`（三次吞吐短筛与 `instr/B`）；`timing_420_side_effect.json`、`side_*_{ref,exp}.txt`（420/422 零回退）；`line_count_*.txt`、`line_count_variants.txt`（行数账本）；`timing_rgb_ablation.json`、`rgb_ablation_{ref,ablation}.txt`（QP 消融）；`old_reject.txt`、`block_code_identity.txt`、`simd17_equiv_*.txt`；`logs/strict_*.txt` 全部 0 字节。
- **复现**（WSL2，工作根目录；需 gcc/g++ 16.2.1、aarch64-linux-gnu-gcc 16.2.0、liblz4、python3 与 ignored `bin/data` 449 项源 raw、既有 `build-simd17` / `build-c99ref21-yuv` 派生数据）：`bash research/qoi-next/exp23_yuv444/build.sh`（默认编译 + 合成 O2/San/QEMU + SIMD 重跑 + 行数 + 256 项 RGB 消融；`EXP23_SKIP_REAL=1 EXP23_SKIP_BENCH=1` 跳过重跑；`EXP23_FULL=1` 额外重跑 4×449 的 420/422 字节摘要）；吞吐与插件对照见 `bench_exp23.c`、`bench420_compare.py`、`bench_rgb_ablation.py`。

## 9. Git 状态

- 本轮**尚未提交**；当前分支 `feat-qoi-next`，HEAD `6a896f5` `docs: record twenty-second-round commit reference`。
- 工作树当前：`research/qoi-next/round23/`、`research/qoi-next/exp23_yuv444/` 未跟踪；本报告 `docs/qoi-next-validation-23.md`（新增）与 `research/qoi-next/README.md`（修改）为本任务写入；冻结 E+（release22）逐字节未改，无 tracked 改动。
- 按约定**未执行 `git add`/`commit`/`stage`**。
- 提交将包含：本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round23,exp23_yuv444}`（若 lead 安排订正 `exp23_yuv444/REPORT.md` 两处笔误，一并纳入）。
- **§Commit**：`35c362b` `docs: add twenty-third-round isolated YUV444 block-core feasibility study`（84 files changed, 6,029 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round23,exp23_yuv444}`（含 REPORT 两处笔误订正与 raw_n 口径补注）。另有补提交记录本 hash。
