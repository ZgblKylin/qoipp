# 第24轮隔离实验：RGB24/RGBA32 纳入 QNC4 32×1 六块块核（exp24_unified_block）

状态：**隔离实验完成，冻结 E+（release22）未改动；综合判定 No-Go（RGBA/UI 逐项与 RGBA 吞吐触发止损线，行数亦远超预算），不并入标准、不重开 E+ 封板，归档为研究结论。**

所有写入仅限 `research/qoi-next/exp24_unified_block/` 与 ignored `bin/qoi-next-research/build-exp24/`；未 git add/commit/stage；未修改 release22 / c99ref21_* / exp23_yuv444 / wide22 / gate22 / bin/data 等冻结目录或数据。

## 0. 结论摘要

1. **实现**：复制 `exp23_yuv444/qoi_yuv444_exp.h` 并删除 16×1 几何，得 32×1-only 原型 `qoi_unified_block_exp.h`。RGB24 用 flags **0x00**、RGBA32 用 **0x24**（沿用旧 flags 字节体系：bit5=0x20 标识紧排 RGB，bit2=0x04 叠加 alpha）；视为 4:4:4 32×1 六块 `2G+2(R−G)+2(B−G)`（RGBA 另加 2 块 A 子头，复用 422/444 的 sy=1 两块 A 语法）。16 样本块原语/tags 0..15/HALF_FIXED/SPARSE/ESC/跨行 zero-run/短组/rowzero/UP 语义全部沿用；块代码与冻结 QNC4 逐字节相同（SHA-256 `940fd421…`）。
2. **K1 vs K0**：K1（G,R−G,B−G）总 **977,984,225 B / 6.3761 bpp**；K0（独立 R,G,B）**1,272,965,726 B / 8.2993 bpp**。K1 比 K0 小 **23.17%**（rgb24 −23.90%、rgba32 −12.42%）；K0 仅比 QOI 少 0.17%，几乎退回 QOI 水平。**K1 必需**。
3. **压缩率（K1，449 项，含 14 B 容器头）**：总 977,984,225 B / 6.3761 bpp，对冻结 QP 1,119,965,967 B / 7.3018 bpp **省 12.68%**，对 QOI 1,275,122,906 B / 8.3133 bpp **省 23.30%**。但**逐项**：vs QP 212 胜 / 0 平 / 237 负；vs QOI 374 胜 / 0 平 / **75 负**。
   - rgb24（292 项）：907,141,527 B / 6.5701 bpp；vs QP **−13.41%**（140/0/152），vs QOI **−23.49%**（263/0/29，胜率 **90.07%**，未达 ≥98% Go 线）。
   - rgba32（157 项）：70,842,698 B / 4.6268 bpp；vs QP **−2.00%**（72/0/85），vs QOI **−20.85%**（111/0/46，胜率 **70.70%**，未达 ≥95% Go 线；**46 项败 QOI > 15**）。
   - **BearSheet（r13n00）365,329 B vs QOI 287,187 B（+27.2%）、QP 245,956 B**，仍输 QOI。
   - UI/图标/透明：rgba32 `new_char_expressions` 28 项全部输 QOI 与 QP（合计 11,197,227 vs QP 6,660,103，+68.1%）；`ui_icon_text` 桶 138 项比 QP 大 16.89%、vs QOI 110/28；透明类 `new_sysui_fresh`/`new_reaction_small` 等部分胜 QOI，但整体 RGBA 仍 46 项败。
   - 与 exp16 B1 参考：exp24 K1 在 `rgb_full59` 338,957,255 vs B1 350,207,407（58/59 vs 55/59 胜 QOI）；`rgba_full148` 43,100,051 vs B1 45,384,290（104/148 vs 91/148）；`BearSheet` 365,329 vs B1 377,435（均输 QOI）。32×1 六块+HALF_FIXED 比旧 16×1 B1 有进步，但无法补上缺失 INDEX64 的 UI 逐项差距。
4. **吞吐短筛（非最终，CPU9，3×80 ms，loadavg 0.82–0.97，hw_ok=1）**：
   - rgb_strat：K1 编 429.37 MB/s（22.148 instr/B）/ 解 602.72（16.928）；QP 460.79（16.697）/ 669.17（10.326）；QOI 415.75（18.311）/ 557.39（12.771）。K1/QOI 编 **1.0328×**（Go ≥0.95 通过）、解 **1.0813×**（Go ≥1.10 **未达**），No-Go 编 <0.85 未触发；K1/QP 编 0.932× / 解 0.901×。
   - rgba_strat：K1 编 865.77 MB/s（11.510 instr/B）/ 解 866.29（12.783）；QP 1832.35（4.147）/ 2438.53（2.519）；QOI 936.45（9.476）/ 1638.49（5.292）。K1/QOI 编 **0.9245×**（Go ≥1.0 未达）/ 解 **0.5287×**（Go ≥1.15 未达）；K1/QP 编 0.473×（**−52.7%**）/ 解 0.355×（**−64.5%**）→ **触发 No-Go「RGBA 吞吐较 QP 跌 >35%」**。
   - 转置/颜色变换成本明确：RGBA 解码 12.783 instr/B，约 5.08× QP 指令（转置+4 通道写回+6 块解析）；K1 编码比 K0 少 6.7% 指令（块更窄/载荷更短），K0 在 RGBA 上指令略少但码流大 12.4%。
5. **正确性/San/QEMU/SIMD**：合成 3,070 检查 × K1/K0/LEFT-only 0 失败；ASan+UBSan 0 失败；aarch64 严格编译零告警 + QEMU(cortex-a76) 0 失败；449 项 K1 与 K0 全量回环 0 失败（容器 API 每 8 项抽验 57 项全部一致且容器大小=payload+14）；ASan 61 项样本 0 失败；QEMU 18 项样本 0 失败；simd17 AVX2/NEON 60,612 块对拍 PASS（块原语未改，重跑通过）；旧冻结 QNC4 解码器拒绝 0x00/0x24 返回 ERR_FLAGS（`OLD_REJECT_OK`）。
6. **420/422 副作用**：449 项×4 布局（i420/yuva420p/i422/yuva422p）全量编码与冻结 QNC4 **逐字节相同**（FNV-1a 哈希 4/4 相同，总量 522,141,951 / 526,627,097 / 627,084,216 / 631,860,561 B，与 exp23 一致）；420 短筛流字节零差异、instr/B 最大变化 **+0.00%**（i420 编 1.0000×，其余 ≤0.9994×，解码 0.9986/0.9943）→ **满足 ≤1%**。
7. **行数**：tools18 exp24 头 **1,951 counted / 1,380 分号 / 84,757 B**，相对 QNC4 1,382 / 916 / 58,033 **+569 counted（+41.2%）**；去掉 RGB 段后 1,566 counted（+184，接近 exp23 32×1-only 的 1,560）；RGB 段 395 物理行（约 +385 counted）。若删除 QP 后的单核总行数即 **1,951 counted**（相对 E+ 双核 750+1,382=2,132 仅省 181 行，**−8.5%**），仍 >800 主标准 2.4×、>1,400/1,450。合并 `sx∈{1,2}` 采样 trait + 压缩 RGB 写法后估计也只能到 ~1,550–1,700 counted（本原型 444 仍为独立循环，147 物理行；设计估算合并 trait 约 +50–70 counted），仍无法满足 ≤800/1,400 与 2 页规范。
8. **综合判定：No-Go**（压缩率 Go 条件部分失败 + 吞吐 Go 条件部分失败 + 多条 No-Go 明确触发 + 行数否决）。冻结 E+ 不动；仅在用户明确放宽至 ~1,700–1,900 行/≥3 页 PDF 且以 SIMD/SIMT 为首要目标时，才值得作为 v2 统一候选另立门禁重新评估，且必须先解决 RGBA/UI 缺少像素级字典的问题。

## 1. 原型与码流语法

- 头文件 `qoi_unified_block_exp.h`：从 exp23 头复制，删除 16×1（`qn_enc_alpha1/qn_dec_alpha1`、`qn_encode_444_16/qn_decode_444_16`、枚举 I444_16/YUVA444P_16、flags 0x89/0x9D 及容器分支），保留 32×1 I444/YUVA444P（flags 0x81/0x95）及 420/422。16 样本块原语（`qn_plan/qn_emit/qn_enc_core/qn_dec16/qn_dec_tail/qn_dec_blk` 等）**逐字节未改**：`block_hash.py` 提取 `#define QN_LO` 至 Alpha 子头注释前 29,181 B，冻结版与实验版 SHA-256 同为 `940fd421aa849e1e54eb2efb8dc98b314dcbc387b7d3ddfa429fe25c2b22dd24`。
- 容器沿用 QNC4 14 B 头（`QNC4`+flags+hflags=0+LE32 w+LE32 h）。新 flags：**0x00 = RGB24**、**0x24 = RGBA32**（bit5=0x20 紧排 RGB/RGBA，bit2=0x04 alpha）；旧 flags 0x01/0x15/0x41/0x55/0x81/0x95 保持原义。容器识别 0x00/0x24 为新格式；旧冻结 QNC4 解码器对 0x00/0x24 返回 ERR_FLAGS（`results/old_reject.txt`）。
- 几何：`ngx=ceil(W/32)`，`ngy=H`，每组 `pw=min(32,W−x0)`，`n0=min(pw,16)`、`n1=max(pw−16,0)`。RGB24 输入紧排 R,G,B（3 B/px），RGBA32 紧排 R,G,B,A（4 B/px），无行 padding。
- **颜色变换**：`QN_RGB_K1=1`（默认）映射 `(R,G,B)→(G, R−G, B−G) mod 256`，解码 `R=c1+c0, G=c0, B=c2+c0`；`QN_RGB_K1=0` 为独立 R,G,B 对照。A 直通不做变换。逐组用 SWAR `qn_sub8/qn_add8`（32 样本 4×64-bit 块）；RGBA 载入/写回用 4×4 字节 SWAR 转置（`qn_rgb_ld4/st4`），RGB24 用标量解交错/交错（报告如实说明：RGB24 转置为标量循环，是当前标量性能的重要成本来源）。
- **UP 预测**：采用 **U1 滚动行缓冲**：每个编码/解码器分配一块 `3W` 或 `4W` 字节的变换域行缓冲，按组用当前行覆盖（下一次读的是未覆盖的上一行或前一组的左值）；编码器不回读输入，解码器无需第二遍。zero-run/短组/UP-run 都在变换域判定与填充——因变换逐点可逆，变换域“全等”与原域“全等”等价；行首 LEFT 基值为 0（变换域 0 = 原始 (0,0,0,0)）。代价是每个图像调用 1 次 `3W/4W` 堆分配（4K RGBA 约 4×3840=15 KB；上限 W=65535 时 256 KB）。未实现 U0（逐组重转置）对照；`QN_RGB_UP=0` 可编译 LEFT-only（U2）对照（测试通过，未做压缩/速度测量）。
- 组头 4 B 小端，全部 32 bit 用满：bits0..1=kind，后续为 `G0,G1,(R−G)0,(R−G)1,(B−G)0,(B−G)1`（K0 为 R,G,B）各 5b `pred|tag<<1`。载荷顺序 G0 G1 (R−G)0 (R−G)1 (B−G)0 (B−G)1；RGBA 且颜色子头后 A 2 块：kind=3 时在载荷后跟 2 块 Alpha 子头（sy=1 语法：am=0 UP-copy / 1 CONST+1B / 2 两字段 2B / 3 单槽 1B；am=2 高 4 bit 与空半块 field 非 0 拒绝）。**注意**：A 子头用新写的 `qn_enc_alpha_rgb/qn_dec_alpha_rgb` 以显式 up 指针适配滚动行缓冲，语法与冻结 sy=1 两块 alpha 子头完全一致（未改冻结函数）。
- kind=1 跨行 zero-run、kind=2 短组（`achg`/`yup` 保留位校验）、短尾 `qn_enc_block`/`qn_dec_blk`、首行 UP 拒绝、空半块 field 必须为 0，均沿用 32×1 444 语义。A=0 处隐藏 RGB 逐字节保留（按原始像素全通道无损）。

## 2. 正确性

| 项目 | 结果 | 证据 |
|---|---|---|
| 合成/边界/负向 O2 x86-64 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` | **3,070 checks / 0 failures**（K1、K0、LEFT-only 三次） | `results/tests_o2.txt`、`tests_k0_o2.txt`、`tests_u2_o2.txt`；源 `tests_exp24.c` |
| 同测试 ASan+UBSan（O1） | **3,070 / 0**，退出 0 | `results/tests_san.txt` |
| aarch64 交叉严格编译（静态，零告警）+ QEMU(cortex-a76) 合成 | **3,070 / 0** | `results/tests_aarch64_qemu.txt`、`results/logs/strict_tests_aarch64.txt`（0 B） |
| 449 项 K1 全量回环（rgb24 292 + rgba32 157） | **449 流 0 失败**；容器 API 每 8 项抽验 57 项回环/格式/大小一致 | `results/real_k1.txt`、`real_k1.csv` |
| 449 项 K0 全量回环 | **449 流 0 失败**（容器抽验 57 项） | `results/real_k0.txt`、`real_k0.csv` |
| ASan+UBSan 真实抽样 61 项 | **0 失败**（144,063,997 px；113,673,309 B） | `results/real_san.txt`、`real_san.csv` |
| aarch64 QEMU 真实抽样 18 项 | **0 失败**（20,996 px；12,188 B） | `results/real_aarch64_qemu.txt` |
| simd17 AVX2 / NEON 60,612 块对拍 | **0 failures, RESULT: PASS** ×2（块代码未改，仅重跑） | `results/simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt` |
| 块原语未改 | 29,181 B 代码块 SHA-256 相同 | `results/block_code_identity.txt` |
| 旧冻结 QNC4 解码器拒绝新 flags | 0x00/0x24/0x81/0x95/0x89 均 parse=4/decode=4 ERR_FLAGS；旧 0x01/0x15/0x41/0x55 接受 | `results/old_reject.txt` |
| 容器负向 | 未知 flags 0x04/0x20/0x89、hflags!=0、w=0、头截断、尾随字节均拒绝 | `tests_exp24.c` |

合成矩阵：宽 1,2,3,4,5,7,8,9,15,16,17,23,31,32,33,47,48,49,63,64,65,95,96,97,127,128,129 × 高 1,2,3,4,5,7 × {RGB24,RGBA32} × 8 图样（零、常量、渐变、随机、行复制、低频残差、稀疏 alpha、alpha=x&3）；另加 10,000×2 长 zero-run、64×600 长 UP-run、UP-run+变化 alpha 行、am=2/am=3 两半 alpha 覆盖、A=0 隐藏非零 RGB、420/422 回归往返。负向覆盖空半块 field、kind2 保留位/首行 yup/非 alpha achg、zero-run count=0/扩展截断/超尾、首行 UP、A 子头 am0 无上行/am2 高位/am3 空槽/截断、任意前缀截断、尾随字节、容器非法 flags/维度/头截断。

注意：`tests_exp24.c` 中 3,070 检查包含 420/422 回归往返；K1/K0/U2 三次运行均同数 0 失败。严格编译日志（x86-64/aarch64/插件/digest/旧解码器）全部 0 字节（`results/logs/strict_*.txt`）。
## 3. 压缩率

数据：`bin/data/manifest.csv` 的 292 rgb24 + 157 rgba32（合计 1,227,064,457 像素；宽高、类别/provenance 取自 manifest / wide22 CSV）。QP 基线取自 `wide22/results/wide_rgb24.csv` 与 `wide_rgba32.csv` 的 `candidate_stream_bytes`（qpu21，含 12 B 头；合计 1,119,965,967 B，与 wide22 发布值一致）；QOI 取同表 `upstream_stream_bytes`（qoi_c 完整流；合计 1,275,122,906 B）。exp24 为 payload+14 B QNC4 头。逐项明细见 `results/compression_items.csv`，汇总 `compression_summary.json/txt`。

### 3.1 聚合与 K0/K1

| 分组 | 项/像素 | exp24 K1 B / bpp | exp24 K0 B / bpp | QP B / bpp | QOI B / bpp | K1 vs QP | K1 vs QOI | K1 逐项 vs QP W/T/L | K1 逐项 vs QOI W/T/L |
|---|---|---|---|---|---|---|---|---|---|
| 全部 | 449 / 1,227,064,457 | **977,984,225 / 6.3761** | 1,272,965,726 / 8.2993 | 1,119,965,967 / 7.3018 | 1,275,122,906 / 8.3133 | **−12.68%** | **−23.30%** | 212/0/237 | 374/0/75 |
| rgb24 | 292 / 1,104,573,212 | **907,141,527 / 6.5701** | 1,192,079,826 / 8.6338 | 1,047,677,910 / 7.5879 | 1,185,624,122 / 8.5870 | **−13.41%** | **−23.49%** | 140/0/152 | **263/0/29（90.07%）** |
| rgba32 | 157 / 122,491,245 | **70,842,698 / 4.6268** | 80,885,900 / 5.2827 | 72,288,057 / 4.7212 | 89,498,784 / 5.8452 | **−2.00%** | **−20.85%** | 72/0/85 | **111/0/46（70.70%）** |

- K0 与 K1 对比：K1 总字节小 23.17%；rgb24 K0 8.6338 bpp（K0 vs QOI 175 胜/117 负，接近 QOI 8.5870）；rgba32 K0 5.2827 bpp（K0 vs QOI 95/62）。K0 总 1,272,965,726 B 仅比 QOI 少 0.17%，且比 QP 大 13.66%。**K0 方案不可行，K1 明确胜出**。
- 与 exp16 B1 参考（同数据固定集，exp16 B1 自成一套 13 B EX16 容器）：`rgb_full59` exp24 K1 338,957,255（58/59 胜 QOI）vs B1 350,207,407（55/59）；`rgba_full148` 43,100,051（104/148）vs B1 45,384,290（91/148）；`bear_rgba` 365,329（0/1）vs B1 377,435（0/1）；`new4_rgba` 1,358,851（4/4）vs B1 1,413,982；`rgb_strat` 52,132,701（11/12）vs B1 53,773,099（11/12）；`rgba_strat` 3,886,695（25/32）vs B1 4,128,171（20/32）。exp24 在聚合和逐项都优于旧 16×1 B1，但仍未过 RGBA/UI 逐项线。

### 3.2 分类/分项（K1 vs QP/QOI）

重点类别（完整逐类见 `compression_summary.txt`）：

| 布局/类别 | 项 | K1 B | QP B | QOI B | vs QP | 逐项 vs QP W/L | 逐项 vs QOI W/L |
|---|---:|---:|---:|---:|---:|---|---|
| rgb24 photo | 64 | 476,930,728 | 611,369,559 | 676,303,717 | **−21.99%** | 62/2 | 63/1 |
| rgb24 video_frame | 14 | 25,554,061 | 34,871,716 | 44,603,974 | **−26.72%** | 14/0 | 14/0 |
| rgb24 game | 48 | 280,804,248 | 281,792,083 | 314,176,351 | −0.35% | 24/24 | 47/1 |
| rgb24 window | 20 | 12,505,146 | 15,120,858 | 17,654,318 | −17.30% | 13/7 | 17/3 |
| rgb24 screen | 32 | 78,524,182 | 73,774,543 | 91,807,290 | **+6.44%（更大）** | 10/22 | 29/3 |
| rgb24 ui_control | 72 | 16,536,236 | 13,753,174 | 20,898,125 | **+20.24%（更大）** | 1/71 | 67/5 |
| rgb24 ui_icon_line | 2 | 8,370 | 2,925 | 3,254 | +186.15% | 0/2 | 0/2 |
| rgb24 ui_icon_color | 2 | 38,288 | 25,129 | 28,153 | +52.37% | 0/2 | 0/2 |
| rgba32 alpha_new | 27 | 17,104,828 | 19,809,376 | 25,548,046 | −13.65% | 12/15 | 26/1 |
| rgba32 natural_cutout | 10 | 27,513,992 | 30,794,917 | 34,889,438 | −10.65% | 8/2 | 9/1 |
| rgba32 new_char_expressions | 28 | 11,197,227 | 6,660,103 | 8,492,813 | **+68.12%（更大）** | 0/28 | **0/28** |
| rgba32 new_reaction_small | 30 | 587,067 | 599,515 | 652,452 | −2.08% | 22/8 | **30/0** |
| rgba32 new_sysui_fresh | 13 | 240,507 | 266,789 | 502,107 | −9.85% | 9/4 | 11/2 |
| rgba32 software_ui_graphics | 11 | 211,624 | 193,083 | 273,463 | +9.60% | 3/8 | 7/4 |
| rgba32 original_character_artwork（**BearSheet r13n00**） | 1 | **365,329** | 245,956 | **287,187** | +48.53% | 0/1 | **0/1** |
| rgba32 installed_runtime_sprite_atlas | 1 | 192,601 | 87,290 | 105,674 | +120.64% | 0/1 | 0/1 |
| rgba32 flat_transparent / flat_semitransparent | 1/1 | 30 / 46 | 471 / 475 | 1,081 / 1,085 | 优 | 1/0 | 1/0 |

桶汇总：

| 桶 | 项 | K1 B | QP B | QOI B | vs QP | vs QOI | 逐项 vs QP W/L | 逐项 vs QOI W/L |
|---|---:|---:|---:|---:|---:|---:|---|---|
| ui_icon_text（ui_/icon/antialias/flat/sprite 等） | 138 | 19,525,209 | 16,703,487 | 25,293,522 | **+16.89%** | −22.81% | 30/108 | 110/28 |
| screen_window | 53 | 92,080,881 | 89,940,241 | 110,678,885 | +2.38% | −16.80% | 23/30 | 47/6 |
| transparent_rgba_all（全部 rgba32） | 157 | 70,842,698 | 72,288,057 | 89,498,784 | −2.00% | −20.85% | 72/85 | 111/46 |
| transparent_alpha_categories（alpha_/transparent/cutout/sprite/icon/logo/graphics） | 112 | 61,983,735 | 68,643,269 | 83,167,252 | −9.70% | −25.47% | 48/64 | 82/30 |
| natural_photo_video_game（photo/video/game/cutout/texture） | 140 | 821,165,093 | 969,312,176 | 1,083,741,829 | −15.28% | −24.23% | 111/29 | 137/3 |
| natural_photo | 64 | 476,930,728 | 611,369,559 | 676,303,717 | −21.99% | −29.48% | 62/2 | 63/1 |

**解读**：K1 32×1 块核在自然照片/视频帧/游戏/窗口等连续色调内容上已经明显优 QP（照片 −22%），聚合 rgb24 也 −13.41%；但在 UI/截图（尤其 `ui_control`、`screen`、图标）、RGBA 角色表情（`new_char_expressions` 28/28 败）、`BearSheet` 等离散少色/重复/透明内容上，QP 的像素级 64 槽 INDEX64 和逐像素 RUN 远优于块核，导致 rgba32 逐项 46 败、rgb24 逐项 29 败。K1 的 G/R−G/B−G 能显著降低连续色调的块宽度（K0→K1 省 23%），但无法替代跨块像素字典；而引入 B2R/INDEX64 区域（exp16 已证）会令标量编码升至 50 instr/B 且行数/复杂度失控。

### 3.3 压缩率 Go/No-Go 对照（本轮设计 §5）

| 条件 | 实测 | 判定 |
|---|---|---|
| RGB24 聚合胜 QP ≥10% | −13.41% | PASS |
| RGB24 逐项胜 QOI ≥98% | 263/292 = 90.07% | **FAIL** |
| RGBA32 聚合不劣于 QP +5% | −2.00%（优于 QP） | PASS |
| RGBA32 逐项胜 QOI ≥95% | 111/157 = 70.70% | **FAIL** |
| No-Go：RGBA 逐项败 QOI >15 项 | **46** | **触发** |
| No-Go：BearSheet 输 QOI | 365,329 > 287,187 | **触发** |

## 4. 吞吐短筛（非最终）

方法：WSL2 gcc 16.2.1 `-O2`，i9-9900K 16 vCPU；`sched_setaffinity` 绑核 **CPU9**；`CLOCK_MONOTONIC_RAW`；`perf_event_open` 同时读用户态 HW instructions 与 cycles（exclude_kernel/hv；全部 `hw_ok=1`）；3 轮 × 80 ms target、20 ms warmup、seed 1607；perf14 public API（`p14_encode/p14_decode`，含输出缓冲 malloc/free，各 plugin 同口径；exp24 另在核心内分配滚动行缓冲），**非最终验收**。manifest 为 perf14 `rgb_strat.tsv`（12 项）与 `rgba_strat.tsv`（32 项）。原始样本/校验见 `build-exp24/run_*/` 与 `results/timing_rgb_compare.json/txt`。所有 plugin `own_public_ok=1`、回环零失败、流字节以 K1 校验一致。

| suite/config | 编 MB/s | 编 instr/B | 编 cyc/B | 解 MB/s | 解 instr/B | 解 cyc/B |
|---|---:|---:|---:|---:|---:|---:|
| rgb_strat exp24 K1 | 429.37 | 22.148 | 9.694 | 602.72 | 16.928 | 6.892 |
| rgb_strat exp24 K0 | 400.15 | 23.632 | 10.236 | 592.86 | 16.918 | 6.718 |
| rgb_strat QP (qpu21) | 460.79 | 16.697 | 8.775 | 669.17 | 10.326 | 6.031 |
| rgb_strat QOI (qoi_c) | 415.75 | 18.311 | 9.841 | 557.39 | 12.771 | 7.416 |
| rgba_strat exp24 K1 | 865.77 | 11.510 | 4.790 | 866.29 | 12.783 | 4.892 |
| rgba_strat exp24 K0 | 877.76 | 11.306 | 4.579 | 953.17 | 12.134 | 4.338 |
| rgba_strat QP (qpu21) | 1832.35 | 4.147 | 2.306 | 2438.53 | 2.519 | 1.712 |
| rgba_strat QOI (qoi_c) | 936.45 | 9.476 | 4.334 | 1638.49 | 5.292 | 2.510 |

配对倍率（K1/基准）：

| suite | exp24 K1/QP 编 MB/s (instr/B) | exp24 K1/QP 解 MB/s (instr/B) | exp24 K1/QOI 编 MB/s (instr/B) | exp24 K1/QOI 解 MB/s (instr/B) |
|---|---|---|---|---|
| rgb_strat | 0.932× (1.326×) | 0.901× (1.639×) | **1.033×** (1.210×) | **1.081×** (1.326×) |
| rgba_strat | 0.473× (2.775×) | 0.355× (5.075×) | **0.925×** (1.215×) | **0.529×** (2.416×) |

loadavg：rgb 0.82→0.87，rgba 0.87→0.88（CPU9，三轮中位）。K0/K1：RGB K0 编码 MB/s 0.932×、instr/B 1.067×（K1 编码反而少 6.7% 指令，因块更窄）；RGBA K1/K0 instr/B 编 1.018×、解 1.054×（K1 变换/更宽 alpha 子头略增指令），但 K1 码流小 12.4%，是压缩率必需。

**解读**：
- RGB 标量短筛比设计文档预期（0.65–0.90× QOI）略好：编码 1.03× QOI、解码 1.08× QOI；但解码仍低于 Go 线 1.10×，且对 QP 只有 0.90–0.93×。RGB24 标量转置成本明显：22.15 instr/B（编）比 QP 16.70 高 1.33×，比 QOI 18.31 高 1.21×；解码 16.93 instr/B 比 QP 10.33 高 1.64×。RGB24 用标量逐像素解交错/交错（未做 RGB24 SWAR 转置），是最大可优化项；但即使优化，RGBA 的 5.08× QP 指令差距与 UI 码率失败不在转置本身。
- RGBA 标量短筛严重回退：编码 0.925× QOI、解码 0.529× QOI；相对 QP 编 −52.7%、解码 −64.5%，触发 No-Go「RGBA 吞吐较 QP 跌 >35%」。RGBA 紧排 4 通道 + A 子头 + 6 块解析使解码 12.78 instr/B（QP 2.52、QOI 5.29）；QOI 的逐像素短路径在 rgba_strat 上指令数低得多。设计文档预估 RGBA 9.5–12 / 5.5–7 instr/B；实测编码 11.51（落在预估上沿）、解码 12.78（远高于预估，因 RGBA 4×4 转置 + 逐组写回 + alpha 子头 + 块解析在解码侧也更重，且紧排写回 16B/4px 有 memcpy 开销）。
- 绝对吞吐仅作量级：短筛 public API 含 malloc/free，且未做缓存预热/频率锁定；loadavg 0.82–0.88 非静默窗口。判据使用同台比值与 instr/B。

**吞吐 Go/No-Go**：

| 条件 | 实测 | 判定 |
|---|---|---|
| RGB 解 ≥1.10× QOI | 1.081× | **FAIL** |
| RGB 编 ≥0.95× QOI | 1.033× | PASS |
| RGBA 编 ≥1.0× QOI | 0.925× | **FAIL** |
| RGBA 解 ≥1.15× QOI | 0.529× | **FAIL** |
| No-Go：RGB 编 <0.85× QOI | 1.033× | 未触发 |
| No-Go：RGBA 吞吐较 QP 跌 >35% | 编 −52.7% / 解 −64.5% | **触发** |
## 5. 420/422 副作用与 SIMD

- **字节全量**：`enc_digest.c` 分别以冻结 `release22/ext_yuv/qoi_yuv.h` 与 exp24 头编译，对 `build-c99ref21-yuv/derived/manifests` 的 449 项分别编码 i420 / yuva420p / i422 / yuva422p，逐字节比较完整 `qoi_next_encode` 流（含 14 B 头）。四布局全部 `IDENTICAL`（`results/side_*_{ref,exp}.txt`；exp24 结果与 exp23 对应文件也逐字节相同）：
  - i420 449 项 **522,141,951 B**，FNV-1a `bc7de2b4d7aff615`
  - yuva420p **526,627,097 B**，`80861cef27574bd9`
  - i422 **627,084,216 B**，`7f6220c0991f7c34`
  - yuva422p **631,860,561 B**，`e8c5f2bc92dff545`
- **420 性能副作用**：perf14 plugin（`exp24_yuv_plugin.c` 仅暴露 I420/YUVA420P）对比冻结 `ref21yuv.so`，CPU9 3×80ms（`results/timing_420_side_effect.json/txt`；loadavg i420 0.88→0.97、yuva 0.97→0.97；hw_ok=1；流字节逐项零差异，self_fail 空）：
  - i420_strat 25 项：编 436.22→455.49 MB/s、instr/B 18.376→18.376（**1.0000×**）、cyc/B 9.458→9.158；解 741.26→742.44、instr/B 10.851→10.835（**0.9986×**）、cyc/B 5.546→5.529。
  - yuva_strat 32 项：编 939.65→983.10、instr/B 8.173→8.168（**0.9994×**）；解 1742.62→1799.11、instr/B 4.519→4.493（**0.9943×**）。
  - 结论：420 **instr/B 最大退化 +0.00%**（实际全部 ≤1.0000×），远低于 1% Go 线；无 420 副作用。
- **SIMD 块核**：未改块原语，重跑 `build-simd17/test_equiv_avx2` 与 QEMU NEON：`TOTAL blocks=60612 failures=0 RESULT: PASS` ×2。组级/RGB 转置路径本身未做 AVX2/NEON 实现（原型为标量 SWAR/标量 RGB24），SIMD 兼容性仅在未改的 16 样本块核层级成立。

## 6. 行数账本与统一估算

tools18 `count_lines18.py`（`results/line_count_exp24.txt`、`line_count_variants.txt`）：

| 文件/变体 | counted | 分号 | bytes | 备注 |
|---|---:|---:|---:|---|
| 冻结 QNC4 `release22/ext_yuv/qoi_yuv.h` | 1,382 | 916 | 58,033 | 已超 1,350 目标、距 1,400 止损 18 行 |
| **exp24 `qoi_unified_block_exp.h`** | **1,951** | **1,380** | **84,757** | 相对 QNC4 **+569 counted（+41.2%）**、+464 分号、+26,724 B |
| exp24 去 RGB 段临时副本 | 1,566 | 1,049 | 67,021 | +184 counted（接近 exp23 32×1-only 1,560） |
| RGB 段（物理行） | 395 物理 / ~385 counted | — | — | 含 load/store SWAR/标量转置、alpha 子头适配、编码/解码循环 |
| 444 32×1 几何（物理行） | 147 物理 / ~178 counted | — | — | 本原型仍为独立循环，未并入 sx trait |
| 16 样本块原语（物理行） | 807 物理 | — | — | 含 `qn_plan..qn_dec_blk`/helpers；冻结块核不变 |
| 冻结 QP `qoi_unified.h` + `qoi_unified_core.h` | 503 + 247 = **750** | 205 + 152 = 357 | 22,677 + 9,875 = 32,552 | 7/7 PASS |

- **若删除 QP（单核路线）**：单核总行数 = exp24 头 **1,951 counted**（相对 E+ 双核 750+1,382=2,132 只少 **181 counted，−8.5%**），仍远超 ≤800 主标准（2.44×）与 1,400/1,450 止损/Go 线；分号 1,380 > 800，bytes 84,757 > 44 KB（工具 4/7 硬检查失败，另有 8 行 ≥3 分号需整理）。
- **合并 `sx∈{1,2}` 采样 trait 的估计**：本原型 444 32×1 是独立复制循环（147 物理行）。按其设计文档估算，把 444 作为 `sx=1` 采样 trait 并入现有 `qn_encode_sy/qn_decode_sy` 约只需 **+50–70 counted**（而非 +178）；若同时把 RGB 段从当前 385 counted 压缩到设计估算的 150–230，统一头估计 **~1,550–1,700 counted**（仍 >800 约 2×、>1,400/1,450）。即使最乐观也不满足现行预算；2 页 PDF 未尝试排版，按 QNC4 现有 2 页已贴近字号/边距下限，增加 RGB/RGBA/flags/转置语义与统一映射后预计需 **3 页+**。

## 7. Go / No-Go 总表

| 条件 | 实测 | 判定 |
|---|---|---|
| 449 项回环 0 失败 | K1 449/449、K0 449/449、容器抽验 57/57；合成 3,070×3/San/QEMU/SIMD 全 0 | **PASS** |
| RGB24 聚合胜 QP ≥10% | −13.41% | PASS |
| RGB24 逐项胜 QOI ≥98% | 263/292 = 90.07% | **FAIL** |
| RGBA32 聚合不劣于 QP +5% | −2.00% | PASS |
| RGBA32 逐项胜 QOI ≥95% | 111/157 = 70.70% | **FAIL** |
| RGB 短筛编 ≥0.95× / 解 ≥1.10× QOI | 1.033× / **1.081×** | 编 PASS / 解 **FAIL** |
| RGBA 短筛编 ≥1.0× / 解 ≥1.15× QOI | **0.925× / 0.529×** | **FAIL** |
| 420 instr/B 退化 ≤1% | 最大 **+0.00%**（i420 编 1.0000×） | **PASS** |
| 420/422 字节与冻结一致 | 4×449 全量哈希相同；420 流字节零差异 | **PASS** |
| No-Go：RGBA 逐项败 QOI >15 项 | **46** | **触发** |
| No-Go：BearSheet 输 QOI | 365,329 > 287,187（+27.2%） | **触发** |
| No-Go：RGB 编 <0.85× QOI | 1.033× | 未触发 |
| No-Go：RGBA 吞吐较 QP 跌 >35% | 编 **−52.7%** / 解 **−64.5%** | **触发** |
| 行数 ≤1,450 且 2 页 | 1,951 counted；RGB +385、444 独立 +178；2 页未验证但预计不可行 | **FAIL** |

**正式结论：No-Go。** 冻结 E+（release22）不修改、不引入统一 RGB 块核、不重开封板。该实验证明：把 RGB/RGBA 以 32×1 六块 + K1 可逆颜色变换并入 QNC4 在语法上完全可行（回环/边界/旧解码器拒绝/420/422 零副作用），在自然照片/视频/游戏等连续色调 rgb24 上压缩率明显胜 QP；但（a）透明/UI/图标/`new_char_expressions`/BearSheet 等依赖像素级 INDEX64/RUN 的内容导致 RGBA 逐项 46 败、失败率 29.3%，远超 5% 线；（b）标量下 RGBA 解码 12.78 instr/B，较 QP 跌 64.5% 吞吐；（c）行数 1,951 counted，即使合 trait/压缩估算也 >1,550，无法满足 ≤800/1,400 与 2 页约束。压缩率聚合 Go 与 420 零副作用不足以抵消明确触发止损线的失败。

## 8. 对未来 v2 统一的建议

1. **v1 保持 E+ 冻结**：QP 像素核（RGB/RGBA，INDEX64/RUN）与 QNC4 块核（YUV 420/422）各自服务其内容分布；这是当前证据支持的最优工程取舍，不需要为“单一概念引擎”牺牲 UI/透明逐项胜率和 RGBA 标量吞吐。
2. **若 v2 以 SIMD/SIMT 为首要目标**：可保留 `exp24` 的 32×1 + K1 + U1 滚动行缓冲设计作为起点，但必须显式调整约束：核心预算放宽至 **~1,700–1,900 counted**、规范 **≥3 页**，并承认标量 RGBA 慢只是 GPU/SIMD 前的过渡；先实现 AVX2/NEON 组级转置+块核（利用 vpshufb/vtbl），实测能否把 RGBA 转置税压到可接受，再谈统一。
3. **RGBA/UI 是根本问题，不是转置问题**：K1 颜色变换对连续色调有效，但无法替代像素级 64 槽 INDEX64、逐像素 RUN 与跨块重复。若 v2 必须统一，建议**内容/帧级双模式**（自然图像走块核，UI/少色/透明走像素核）或**在块核中明确引入像素级索引区域 B2R**；后者 exp16 已显示标量编码 50.55 instr/B、行数/规范膨胀，且与 KISS/≤800 冲突，不应暗藏在块核内部。
4. **K1 必须保留**：K0 总字节 8.2993 bpp（仅比 QOI 少 0.17%）且比 K1 大 23.17%；K0 在 RGB 编码指令数上也更差（23.63 vs 22.15 instr/B）。若未来做 444/RGB 统一采样 trait，可顺带合并 `sx∈{1,2}` 减少约 100+ 重复行（本原型 444 独立 147 物理行/约 178 counted），但不会改变行数否决。
5. **下一步若要继续数据探索**：优先测“按内容类别/帧级模式选择”的混合方案（例如帧头 mode 位：自然图像块核、UI 像素核）在 449 项上的混合字节与复杂度，而不是继续给块核加 B2R；同时把 RGB24 转置改为 SWAR/AVX2 后复测短筛，确认 RGB 解码能否稳定过 ≥1.10× QOI 线（当前 1.081×，差距较小）。注意本实验所有短筛为非最终共享主机结果，不能替代正式静默验收。

## 9. 限制与未覆盖

- 449 项为 bin/data 的 rgb24/rgba32 原生图像（含真实照片/游戏/视频帧/窗口/合成 UI/alpha 资产）；bin/data 中没有原生 YUV444，本实验仅评 RGB/RGBA，不与 exp23 派生 I444 的 bpp 直接横向比较（派生 YUV 数据值域更窄/经整数转换，不可作为同源基线）。
- K1 只测了 `(G,R−G,B−G)` 与 K0 独立分量；未测 `(R−G,G,B−G)` 等其他可逆变换或逐块自适应选 K0/K1（会增加组头 bit 或重复头，可能对极端内容略好，但 K0 聚合明显差）。
- 未实现 U0（逐组重转置上行）与 U1/U2 全量压缩对照；`QN_RGB_UP=0` 只做了合成正确性测试，未测码率/速度。U0/U2 可能以压缩率/功能换速度，但本次 No-Go 由 RGBA 逐项/吞吐决定，不预期翻转。
- 吞吐为非最终短筛：WSL2/i9-9900K 共享主机、loadavg 0.82–0.97、无缓存预热/频率锁定；只用 perf14 `rgb_strat`（12 项）/`rgba_strat`（32 项）与 public API，绝对值含 malloc/free 与 exp24 行缓冲分配，不能与正式 gate22 数字混用；全量 449 项短筛未做。
- RGB24 转置为标量（未 SWAR/AVX2 化）；RGBA 4×4 SWAR 转置已实现但仍有逐组 memcpy/写回；未对 RGB 组级路径写 AVX2/NEON 实现，仅验证未改的 16 样本块核（simd17 60,612 块）。aarch64 仅 QEMU 功能验证，不用于性能结论；QEMU 版本沿用既有环境（未单独重测）。
- 容器沿用 `QNC4` magic + 新 flags 仅为隔离实验，不是最终版本号/规范；行数/2 页结论基于本原型（含较冗长的 RGB 实现与未合并 trait），不等于未来重构后精确值；未验证 2 页 PDF。
- 未修改 release22 / exp23_yuv444 / c99ref21_* / wide22 / gate22 / bin/data；所有数据/构建产物在 ignored `bin/`。旧 QNC4 解码器拒绝新 flags（实测），不会静默误解。

## 10. 交付文件与复跑

- 头文件：`qoi_unified_block_exp.h`（原型；`QN_RGB_K1=1` 默认，`QN_RGB_K1=0` K0，`QN_RGB_UP=0` LEFT-only）。
- 测试/工具：`tests_exp24.c`、`real_check_exp24.c`、`bench_rgb_compare.py`、`bench420_side.py`、`exp24_plugin.c`、`exp24_yuv_plugin.c`、`enc_digest.c`、`old_reject.c`、`make_subsets.py`、`analyze_compression.py`、`line_variants.py`、`block_hash.py`、`build.sh`。
- 结果：`results/`（`real_k1.csv/txt`、`real_k0.csv/txt`、`real_san.csv/txt`、`real_aarch64_qemu.csv/txt`、`tests_o2.txt`、`tests_k0_o2.txt`、`tests_u2_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`、`simd17_equiv_*.txt`、`side_*_{ref,exp}.txt`、`block_code_identity.txt`、`old_reject.txt`、`line_count_exp24.txt`、`line_count_variants.txt`、`compression_items.csv`、`compression_summary.json/txt`、`timing_rgb_compare.json/txt`、`timing_420_side_effect.json/txt`、`subsets.json`、`logs/strict_*.txt` 全部 0 B 零告警）。
- 复跑（WSL2，工作根目录）：`bash research/qoi-next/exp24_unified_block/build.sh`（默认编译+合成 O2/K0/U2/San/QEMU+449 项 K1/K0 全量回环+San/QEMU 抽样+SIMD 重跑+块哈希+行数+压缩分析+短筛；`EXP24_SKIP_REAL=1` 跳过 449 项回环但仍需已有 CSV 供分析；`EXP24_SKIP_BENCH=1` 跳过短筛；`EXP24_FULL=1` 额外跑 4×449 420/422 字节摘要）。注意全量 420/422 digest 约 10 GB 编码×2、全量 K1+K0 回环各约 80 s。
- 依赖：gcc/g++ 16.2.1、aarch64-linux-gnu-gcc 16.2.0、python3、bin/data 449 项源 raw、bin/qoi-next-research/build-c99ref21-yuv/derived/manifests（420/422 派生流）、bin/qoi-next-research/build-simd17 既有二进制、research/qoi-next/perf14 驱动与 manifests、research/qoi-next/wide22/results 的 QP/QOI 逐项字节。

（本报告所有数字来自 `research/qoi-next/exp24_unified_block/results/` 的实际运行输出；未修改冻结 E+ 产物；未 git add/commit/stage。）