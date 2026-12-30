# QOI Next 第二十四轮研究报告：RGB/RGBA 纳入统一块核隔离实验（exp24_unified_block）

> **研究状态：隔离实验完成；综合判定 No-Go（RGBA/UI 逐项与 RGBA 吞吐触发止损线，行数亦远超预算），不并入标准、不重开 E+ 封板，归档为研究结论。** 冻结 E+（release22）一字未改：QP 主标准与 QNC4 扩展核保持原样，不新增 RGB 块核 profile，不修改任何冻结标准。
> **关键实测**：把 RGB24/RGBA32 以 4:4:4 的 32×1 六块（`2G+2(R−G)+2(B−G)[+2A]`）并入 QNC4 块核，语法、回环、SIMD 块原语与 420/422 零副作用均成立；K1 颜色变换 449 项总 **977,984,225 B / 6.3761 bpp**，较 QP 省 **12.68%**、较 QOI 省 **23.30%**，但与 QP 逐项 **212 胜 / 0 平 / 237 负**，RGBA 有 **46 项**败给 QOI（止损线 >15），`BearSheet` 输 QOI +27.2%；RGBA 短筛吞吐较 QP 跌 **−52.7% / −64.5%**；行数 **1,951 counted**（删 QP 后仅比 E+ 2,132 少 181 行）。
> **版本状态**：`QNC3-spec16` 与历史草稿 `QNC3-spec21` 均已被 QNC4 取代并作废，当前唯一有效的扩展规范仍是 QNC4（流魔数 `QNC4`、14 B 头、profiles `0x01/0x15/0x41/0x55`）；QP 主标准不变。实验 flags `0x00/0x24`（及 444/16×1 的 `0x81/0x95/0x89/0x9D`）只存在于隔离原型，不构成规范变更。

本轮回应用户提议「RGB 也可以按 4:4:4 的方式纳入同一块核框架，RGB/YUV 差异只需要不同的差分 kernel，这样不用维护 QP 像素核与 QNC4 块核两套编码方案」，先以 `/agy-headless`（`gemini-4-neon-xhigh`）讨论可行性与预算，再在隔离目录实施 `exp24_unified_block`（32×1-only + RGB24/RGBA32 + K1/K0 + U1 滚动行缓冲），与 QP、QOI、exp16 B1 对照。子报告：[exp24_unified_block](../research/qoi-next/exp24_unified_block/REPORT.md) · 迭代前讨论 [design_unified_rgb](../research/qoi-next/round24/agy/design_unified_rgb_response.md) / [prompt](../research/qoi-next/round24/agy/design_unified_rgb_prompt.md) · 迭代后验收 [post_round24](../research/qoi-next/round24/agy/post_round24_response.md) / [prompt](../research/qoi-next/round24/agy/post_round24_prompt.md) · 冻结包 [release22](../research/qoi-next/release22/README.md) · 上一轮 [validation-23](qoi-next-validation-23.md)。

## 0. 结论摘要

- **可行性成立，但作为 E+ 替代被数据否决**：RGB/RGBA 以 32×1 六块并入 QNC4 在语法与架构上完全可行——16 样本块原语/tags/AVX2/NEON 块核 100% 复用，块代码 SHA-256 与冻结版相同，420/422 逐字节零回退；但内容分布与行数预算共同导致综合 No-Go。
- **预讨论（neon）判断得到实证**：`32×1` 六块优于 `16×1`；所谓「RGB/YUV 差分 kernel」的最小差异是可逆颜色变换 `(G, R−G, B−G)`（K1），核心 16 样本差分核零差别；K0 无变换 RGB 在 exp16 已反超 QOI（467.5 MB，仅 29/59 胜），本轮 K0 总 8.2993 bpp 亦仅比 QOI 少 0.17%。≤800 行/2 页不可行（预讨论预计 1,600–1,720 行/约 3 页），转置税 + 缺 INDEX64 导致 RGBA/UI 风险。
- **正确性全通过**：合成 3,070 检查 × K1/K0/LEFT-only 三种配置 0 失败；O2、ASan+UBSan、aarch64 QEMU 全 0；449 项 K1/K0 全量回环 0 失败，容器抽验 57/57；真实 San 61 项 / QEMU 18 项 0 失败；严格 C99 x86/aarch64 零告警（17 份严格日志全 0 B）。
- **压缩率两极分化**：K1 聚合 6.3761 bpp（vs QP −12.68%、vs QOI −23.30%），自然照片/视频/窗口占优；但逐项 RGBA 46 项败 QOI（胜率 70.70%）、RGB24 29 项败 QOI（90.07%），`BearSheet` 365,329 B 输 QOI 287,187 B（+27.2%），`new_char_expressions` 28/28 全败 QP/QOI，`ui_icon_text` 桶比 QP 大 16.89%，rgb24 `ui_control` 比 QP 大 20.24%、`screen` 大 6.44%。
- **速度短筛（非最终）**：rgb_strat K1 编 429.37 MB/s（22.148 instr/B）/ 解 602.72（16.928）；K1/QOI 编 **1.0328×**、解 **1.0813×**（Go 线 1.10× 未达）；rgba_strat K1 编 865.77（11.510）/ 解 866.29（12.783），K1/QOI 编 **0.9245×**、解 **0.5287×**；RGBA 对 QP 编 **−52.7%**、解 **−64.5%**，触发 No-Go。
- **420/422 零副作用**：449 项 × 4 布局（i420/yuva420p/i422/yuva422p）全量编码与冻结 QNC4 逐字节相同（522,141,951 / 526,627,097 / 627,084,216 / 631,860,561 B，FNV 相同）；`instr/B` 最大 +0.00%。
- **行数否决**：exp24 头 **1,951 counted / 1,380 分号 / 84,757 B**（物理 2,010 行），较 QNC4 1,382/916/58,033 增加 +569 counted（+41.2%）；去 RGB 段 1,566；删 QP 后单核总 1,951（vs E+ 2,132 仅省 181 行 / −8.5%），仍 >800/1,400/1,450；合并 `sx` trait + 压缩 RGB 估算 ~1,550–1,700 counted，仍无法 ≤800/2 页（预计 ≥3 页）。
- **综合判定与处置**：No-Go。冻结 E+（release22）不动，不并入标准；v1 保持 E+；若用户希望做 v2 统一块核，须先放宽预算并解决 UI/透明缺 INDEX64 的问题。post-round24 交叉验收完全认可，无需补充实验，可归档提交。

## 1. 与 neon 的预先讨论结论

- **讨论对象**：`gemini-4-neon-xhigh`，conversation **`772244b2-e138-4bfb-8788-f7a5a62a2162`**；提示词与响应见 [design_unified_rgb_prompt.md](../research/qoi-next/round24/agy/design_unified_rgb_prompt.md)、[design_unified_rgb_response.md](../research/qoi-next/round24/agy/design_unified_rgb_response.md)。
- **对提案的解读与几何**：将 RGB24/RGBA32 视为 `sx=sy=1` 的 4:4:4 采样，采用 **32×1 六块**（`2G+2(R−G)+2(B−G)`，RGBA 另加 2 块 A）；普通组头 4 B 恰好装满 `2b kind + 6×5b field`，直接复用 16 样本 SWAR 块原语、全部 tags（含 ZERO/FIXED/SPARSE/ESC/HALF_FIXED）、跨行 zero-run、短组与 422 的两块 A 子头（sy=1 语法）。16×1 三块头开销 3 B/48 raw B = 0.500 bpp，差于 32×1 的 4 B/96 raw B = 0.333 bpp；exp16/exp23 也显示 16×1 更差。
- **最小差分 kernel**：选 (b) 可逆颜色变换，排除 (a) 独立差分与 (c) 像素级跨通道预测。(a) 已被 exp16 证伪（无变换 B1 在 rgb_full59 上 467.5 MB，反超 QOI +5.0%、仅 29/59 胜）；(c) 逐像素串行依赖会破坏 16 样本独立块模型。因模 256 减法与 LEFT/UP 差分可交换，块核（`qn_enc_yrow`/`qn_dec_yrow`）本身零差别：编码解交错后做 4 次 64 位 `qn_sub8` 得 `c0=G, c1=R−G, c2=B−G`（A 直通），解码做 4 次 `qn_add8` 还原并重排写回。唯一额外代价是 UP 需变换域上一行：要么保留 `3W/4W` 滚动行缓冲，要么逐组重转置（吞吐吃亏）。
- **布局接口**：建议块级编译期适配 `load_group32/store_group32/fill_group32`——紧排 RGB24/RGBA32 用 4×4 字节 SWAR 转置，平面 YUV 零拷贝直读，其他排列走 `view` 步长表；不应使用逐像素 `get_pixel/write_pixel` 函数指针（打断 SWAR 与 zero-run 快路径）。
- **压缩/速度预期**：K1 的 RGB24 聚合预计 ~6.9–7.3 bpp（较 QP 省 12–16%），但 UI/透明图将大量逐项失败（exp16 B1 的 rgba_full148 仅 91/148 胜 QOI、BearSheet +31.4%；exp23 派生 444 的 rgba32 仅 50/157 胜 QP）；建议不加入跨块字典/B2R（exp16 已证 B2R 使标量编码升至 50–55 instr/B、0.41× QOI，退化为块核内嵌像素核）。纯 C99 标量下 RGB24 预计编 21–28 instr/B（0.65–0.90× QOI）、解 12–16 instr/B（0.95–1.20× QOI）；RGBA 约 9.5–12 / 5.5–7 instr/B，仅 0.8–1.0× QOI，较 QP 回退 40–50% 级；SIMD 下转置税可望大幅降低，但 QP 像素核难以向量化。
- **行数/规范预期**：QNC4 已 1,382 counted，块原语本身约 750 行；扩入 32×1 约 +50–70（若合并循环）、加 RGB 变换与紧排转置/视图/8 profiles 容器 API 后约 **1,600–1,720 counted**（若加 B2R 则 ~1,900–2,050），虽比 E+ 双核 2,132 省 400–530 行（~20–25%），仍超 ≤800 一倍多；2 页 PDF 仅装 4 个 YUV 格式已贴近 7.6pt/6.9pt 与 4.5 mm 边距，8 profiles 需 **≥3 页**。强压 ≤800 必须砍掉 HALF_FIXED/ESCAPE/SPARSE 与精细 Alpha 子头，代价是 I420 压缩率与吞吐大幅退化，得不偿失。
- **Go/No-Go 线（本轮验收依据）**：Go = 449 项回环 0 失败；无 B2R 下 RGB24 聚合胜 QP ≥10% 且逐项胜 QOI ≥98%，RGBA32 聚合不劣于 QP +5% 且逐项胜 QOI ≥95%；标量短筛 RGB 编 ≥0.95× / 解 ≥1.10× QOI，RGBA 编 ≥1.0× / 解 ≥1.15× QOI；420 `instr/B` 退化 ≤1%。No-Go = RGBA 逐项败 QOI >15 项（或 BearSheet 仍输 QOI），或 RGB 编码 <0.85× QOI，或 RGBA 吞吐较 QP 跌 >35%，直接止损归档。即使意外达标也不覆写 E+（release22），只作为 v2 候选另走门禁。
- **建议**：保持 E+ 冻结；先用低成本隔离实验 `exp24_unified_block` 实证证伪；只有在用户明确接受 ~1,650 行/3 页与 RGBA/UI 标量折中、且以 SIMD/SIMT 统一为首要目标时，才启动 v2 统一块核。

## 2. exp24 实现、正确性与 420/422 副作用

- **隔离实现**：只读复制 `exp23_yuv444/qoi_yuv444_exp.h` 并删除 16×1 几何，得 32×1-only 原型 [qoi_unified_block_exp.h](../research/qoi-next/exp24_unified_block/qoi_unified_block_exp.h)；16 样本块原语逐字节未改，提取的 29,181 B 代码块 SHA-256 在冻结版与实验版同为 `940fd421aa849e1e54eb2efb8dc98b314dcbc387b7d3ddfa429fe25c2b22dd24`（[block_code_identity.txt](../research/qoi-next/exp24_unified_block/results/block_code_identity.txt)）。容器沿用 QNC4 14 B 头（`QNC4`+flags+hflags=0+LE32 w+LE32 h）；新增 flags **0x00=RGB24**、**0x24=RGBA32**（0x24=0x20|0x04，0x20 为紧排类标志、0x04 为 alpha 位）；冻结 QNC4 的 0x01/0x15/0x41/0x55 保持原义，exp23 的 0x81/0x95（I444/YUVA444P 32×1）保留，16×1 的 0x89/0x9D 随 16×1 一并删除。
- **几何与变换**：`ngx=ceil(W/32)`、`ngy=H`，每组 `pw=min(32,W−x0)`、`n0=min(pw,16)`、`n1=max(pw−16,0)`；RGB24/RGBA32 紧排输入（无 row padding）。`QN_RGB_K1=1`（默认）映射 `(R,G,B)→(G,R−G,B−G) mod 256`，`QN_RGB_K1=0` 为独立 R,G,B（K0）；A 直通。RGBA 颜色子头后跟 2 块 Alpha 子头，复用 422/444 的 sy=1 语法（am=0 UP-copy / 1 CONST+1B / 2 两字段 2B / 3 单槽 1B；am=2 高位或空半块 field 非 0 拒绝）。`QN_RGB_UP=0` 编译 LEFT-only（U2），本轮只测正确性。
- **UP 策略**：采用 **U1 滚动行缓冲**——每编码/解码器分配 `3W` 或 `4W` 字节的变换域行缓冲；按组用当前行覆盖，编码器不回读输入、解码器无需第二遍；zero-run/短组/UP-run 均在变换域判定与填充（逐点可逆，全等关系等价）；行首 LEFT 基值 0（变换域 0 对应原始全 0）。每帧一次 `3W/4W` 堆分配（4K RGBA 约 15 KB，W=65535 时 256 KB）。U0（逐组重转置）未实现，U1/U2 未做全量压缩/速度对照。
- **语法严格性**：首行 UP 拒绝、空半块 field 必须为 0、kind=2 保留位/首行 yup/非 alpha achg 拒绝、zero-run count=0/截断/超尾拒绝、A 子头 am0 无上行/am2 高位/am3 空槽/截断拒绝、任意前缀截断与尾随字节拒绝；A=0 处隐藏 RGB 逐字节保留（全通道无损）。旧冻结 QNC4 解码器对 0x00/0x24/0x81/0x95/0x89 均返回 `ERR_FLAGS`，对旧 flags 0x01/0x15/0x41/0x55 接受（[old_reject.txt](../research/qoi-next/exp24_unified_block/results/old_reject.txt)）。
- **合成与抽样**：3,070 检查覆盖宽 {1,2,3,4,5,7,8,9,15,16,17,23,31,32,33,47,48,49,63,64,65,95,96,97,127,128,129} × 高 {1,2,3,4,5,7} × {RGB24,RGBA32} × 8 图样，加 10,000×2 zero-run、64×600 UP-run、UP-run+变化 alpha、am=2/am=3 覆盖、A=0 隐藏非零 RGB、420/422 回归；K1/K0/LEFT-only 各 3,070/0。
- **正确性汇总**：

| 项目 | 结果 | 证据 |
|---|---|---|
| 合成/边界/负向 O2 x86-64 严格 C99 | 3,070 checks / 0 失败 ×（K1/K0/LEFT-only） | `tests_o2.txt`、`tests_k0_o2.txt`、`tests_u2_o2.txt` |
| 同测试 ASan+UBSan | 3,070 / 0，退出 0 | `tests_san.txt` |
| aarch64 严格编译 + QEMU(cortex-a76) 合成 | 3,070 / 0 | `tests_aarch64_qemu.txt`、`logs/strict_tests_aarch64.txt` |
| 449 项 K1 / K0 全量回环 | 449 / 449 流 0 失败；容器抽验 57/57 | `real_k1.txt`、`real_k0.txt`、`real_k1.csv`、`real_k0.csv` |
| 真实抽样 ASan+UBSan 61 项 | 0 失败（144,063,997 px；113,673,309 B） | `real_san.txt`、`real_san.csv` |
| aarch64 QEMU 真实抽样 18 项 | 0 失败（20,996 px；12,188 B） | `real_aarch64_qemu.txt` |
| simd17 AVX2 / NEON 60,612 块对拍重跑 | 0 failures，PASS ×2 | `simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt` |
| 冻结块原语未改 | 29,181 B SHA-256 相同 | `block_code_identity.txt` |
| 旧 QNC4 解码器拒绝新 flags | 5 个新/实验 flags parse=4/decode=4 ERR_FLAGS；旧 flags 接受 | `old_reject.txt` |
| 严格 C99 编译日志（x86-64/aarch64/插件/digest/旧解码器） | 17 份全部 0 B、零告警 | `logs/strict_*.txt` |

- **420/422 副作用**：`enc_digest.c` 分别以冻结 `release22/ext_yuv/qoi_yuv.h` 与 exp24 头对 449 项 × 4 布局全量编码，完整流（含 14 B 头）逐字节相同：i420 **522,141,951 B**（FNV `bc7de2b4d7aff615`）、yuva420p **526,627,097 B**（`80861cef27574bd9`）、i422 **627,084,216 B**（`7f6220c0991f7c34`）、yuva422p **631,860,561 B**（`e8c5f2bc92dff545`）；与 exp23 对应结果逐字节相同（`side_*_{ref,exp}.txt`）。
- **420 性能副作用**：perf14 插件（`exp24_yuv_plugin.c`，仅暴露 I420/YUVA420P）对比冻结 `ref21yuv.so`，CPU9 3×80 ms：i420_strat 25 项编 18.376→18.376（1.0000×）、解 10.851→10.835（0.9986×）；yuva_strat 32 项编 8.173→8.168（0.9994×）、解 4.519→4.493（0.9943×）；流字节逐项零差异，`instr/B` 最大退化 **+0.00%**（≤1% Go 线）；420 无副作用（`timing_420_side_effect.json/txt`）。

## 3. 压缩率与逐项/分类/UI 失败

数据口径：`bin/data/manifest.csv` 的 292 rgb24 + 157 rgba32（合计 **1,227,064,457 像素**；非原生 YUV444，不与 exp23 派生 I444 的 bpp 直接横向比较）；QP 基线取自 `wide22/results/wide_rgb24.csv`、`wide_rgba32.csv` 的 `candidate_stream_bytes`（qpu21 含 12 B 头，合计 1,119,965,967 B，与 wide22 发布值一致）；QOI 取同表 `upstream_stream_bytes`（qoi_c 完整流，合计 1,275,122,906 B）；exp24 为 payload + 14 B QNC4 头。逐项明细 `compression_items.csv`，汇总 `compression_summary.json/txt`。

| 分组 | 项/像素 | exp24 K1 B / bpp | exp24 K0 B / bpp | QP B / bpp | QOI B / bpp | K1 vs QP | K1 vs QOI | K1 逐项 vs QP W/T/L | K1 逐项 vs QOI W/T/L |
|---|---|---|---|---|---|---|---|---|---|
| 全部 | 449 / 1,227,064,457 | **977,984,225 / 6.3761** | 1,272,965,726 / 8.2993 | 1,119,965,967 / 7.3018 | 1,275,122,906 / 8.3133 | **−12.68%** | **−23.30%** | 212/0/237 | 374/0/75 |
| rgb24 | 292 / 1,104,573,212 | **907,141,527 / 6.5701** | 1,192,079,826 / 8.6338 | 1,047,677,910 / 7.5879 | 1,185,624,122 / 8.5870 | **−13.41%** | **−23.49%** | 140/0/152 | **263/0/29（90.07%）** |
| rgba32 | 157 / 122,491,245 | **70,842,698 / 4.6268** | 80,885,900 / 5.2827 | 72,288,057 / 4.7212 | 89,498,784 / 5.8452 | **−2.00%** | **−20.85%** | 72/0/85 | **111/0/46（70.70%）** |

- **K1 vs K0**：K1 总字节比 K0 小 **23.17%**（rgb24 −23.90%、rgba32 −12.42%）；K0 总量 1,272,965,726 B 仅比 QOI 少 0.17%，比 QP 大 13.66%，rgb24 K0 8.6338 bpp 甚至大于 QOI 8.5870。**K1 是必需项**；K0 无变换不可行。
- **逐项与止损**：vs QP 全量 212 胜/0 平/237 负；vs QOI 374 胜/0 平/75 负。RGB24 逐项胜 QOI 仅 90.07%（<98% Go 线 FAIL）；RGBA32 仅 70.70%（<95% FAIL），且 **46 项败 QOI >15** 触发 No-Go；`BearSheet`（r13n00）**365,329 B vs QOI 287,187 B（+27.2%）、QP 245,956 B（+48.53%）**，触发 No-Go。
- **分类（K1 vs QP，重点类别见 `compression_summary.txt`）**：

| 布局/类别 | 项 | K1 B | vs QP | 逐项 vs QP W/L | 逐项 vs QOI W/L |
|---|---:|---:|---:|---|---|
| rgb24 photo | 64 | 476,930,728 | **−21.99%** | 62/2 | 63/1 |
| rgb24 video_frame | 14 | 25,554,061 | **−26.72%** | 14/0 | 14/0 |
| rgb24 window | 20 | 12,505,146 | **−17.30%** | 13/7 | 17/3 |
| rgb24 game | 48 | 280,804,248 | −0.35% | 24/24 | 47/1 |
| rgb24 screen | 32 | 78,524,182 | **+6.44%** | 10/22 | 29/3 |
| rgb24 ui_control | 72 | 16,536,236 | **+20.24%** | 1/71 | 67/5 |
| rgb24 ui_icon_line / ui_icon_color | 2 / 2 | 8,370 / 38,288 | +186.15% / +52.37% | 0/2 / 0/2 | 0/2 / 0/2 |
| rgba32 alpha_new | 27 | 17,104,828 | −13.65% | 12/15 | 26/1 |
| rgba32 natural_cutout | 10 | 27,513,992 | −10.65% | 8/2 | 9/1 |
| rgba32 new_char_expressions | 28 | 11,197,227 | **+68.12%** | 0/28 | **0/28** |
| rgba32 new_reaction_small | 30 | 587,067 | −2.08% | 22/8 | 30/0 |
| rgba32 new_sysui_fresh | 13 | 240,507 | −9.85% | 9/4 | 11/2 |
| rgba32 original_character_artwork（BearSheet） | 1 | 365,329 | +48.53% | 0/1 | **0/1** |

- **桶汇总**：`ui_icon_text` 138 项 K1 19,525,209 B，比 QP 16,703,487 B **大 16.89%**（vs QOI 小 22.81%；逐项 vs QP 30/108、vs QOI 110/28）；`screen_window` 53 项比 QP 大 2.38%（vs QOI 小 16.80%；23/30、47/6）；`natural_photo_video_game` 140 项比 QP 小 15.28%（111/29、137/3）；`natural_photo` 64 项小 21.99%（62/2、63/1）；`transparent_rgba_all` 157 项小 2.00%（vs QOI 小 20.85%；72/85、111/46）；`transparent_alpha_categories` 112 项小 9.70%（48/64、82/30）。
- **与 exp16 B1 参考（固定集，EX16 13 B 容器）**：`rgb_full59` exp24 K1 338,957,255 vs B1 350,207,407（58/59 vs 55/59 胜 QOI）；`rgba_full148` 43,100,051 vs 45,384,290（104/148 vs 91/148）；`bear_rgba` 365,329 vs 377,435（均输 QOI 287,187）；`rgb_strat` 52,132,701 vs 53,773,099（11/12 vs 11/12）；`rgba_strat` 3,886,695 vs 4,128,171（25/32 vs 20/32）。32×1 六块 + HALF_FIXED 比旧 16×1 B1 有进步，但仍补不上缺 INDEX64 的 UI/透明逐项差距。
- **解读**：K1 在连续色调（照片/视频/游戏/窗口）显著优于 QP（照片 −22%），聚合 rgb24 −13.41%；但 UI/截图（`ui_control`、`screen`、图标）、RGBA 角色表情（`new_char_expressions` 28/28 败）、`BearSheet` 等离散少色/重复/透明内容上，QP 的像素级 64 槽 INDEX64 与逐像素 RUN 远优于块核，导致 rgba32 46 败、rgb24 29 败。K1 的绿相对去相关能降低块宽度（K0→K1 省 23%），但无法替代跨块像素字典；B2R/INDEX64 区域在 exp16 已证令标量编码升至 50+ instr/B 且行数/复杂度失控，不应暗藏在块核内部。

## 4. 吞吐短筛与行数账本

吞吐短筛方法：WSL2 gcc 16.2.1 `-O2`、Intel i9-9900K 16 vCPU；`sched_setaffinity` 绑 CPU9；`CLOCK_MONOTONIC_RAW`；`perf_event_open` 同步读 HW instructions/cycles（全部 `hw_ok=1`）；3 轮 × 80 ms target、20 ms warmup、seed 1607；perf14 public API（`p14_encode/p14_decode`，含输出缓冲 malloc/free，各 plugin 同口径；exp24 另在核心内分配滚动行缓冲）；manifest 为 perf14 `rgb_strat`（12 项）与 `rgba_strat`（32 项）；loadavg 0.82–0.97；**非最终验收**。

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

| suite | K1/QP 编/解 MB/s | K1/QOI 编/解 MB/s | K1/QOI 编/解 instr/B |
|---|---|---|---|
| rgb_strat | 0.932× / 0.901× | **1.0328× / 1.0813×** | 1.2095× / 1.3255× |
| rgba_strat | **0.473× / 0.355×** | **0.9245× / 0.5287×** | 1.2147× / 2.4155× |

- **吞吐 Go/No-Go**：RGB 编 1.033× QOI ≥0.95 PASS；RGB 解 1.081× <1.10 FAIL；RGBA 编 0.925× <1.0 FAIL；RGBA 解 0.529× <1.15 FAIL；No-Go「RGBA 吞吐较 QP 跌 >35%」触发（编 −52.7% / 解 −64.5%）；No-Go「RGB 编 <0.85× QOI」未触发（1.033×）。
- **K1 变换与指令**：RGB K1 编码指令为 K0 的 0.937×（K0/K1 instr=1.067；K0 编码 MB/s 为 K1 的 0.932×）；RGBA K1 解码略慢（K0/K1 instr=0.9492，即 K1 多 5.4%）但码流小 12.4%，压缩率必需。RGBA 解码 12.783 instr/B 约 5.08× QP（2.519）、2.42× QOI（5.292）；转置+4 通道写回+6 块解析+alpha 子头是主因，结构上无法靠小幅标量优化消除。RGB24 转置为标量逐像素解交错/交错（最大可优化项），RGBA 用 4×4 字节 SWAR 转置但仍有逐组 memcpy/写回。
- **吞吐判定口径**：短筛值仅反映量级（public API 含 malloc/free、共享主机非静默、未做缓存预热/频率锁定）；判据使用同台比值与 `instr/B`，正式性能须重做静默交错基准。设计预估值 RGB 0.65–0.90× QOI、RGBA 0.8–1.0× 被部分修正：RGB 实际略好于预期（编/解 1.03/1.08× QOI），RGBA 编码落在上沿附近、解码显著低于预期（0.529× QOI）。

行数由 `tools18/count_lines18.py` 统计（`line_count_exp24.txt`、`line_count_variants.txt`）：

| 文件/变体 | counted | 分号 | bytes | 备注 |
|---|---:|---:|---:|---|
| 冻结 QNC4 `release22/ext_yuv/qoi_yuv.h` | 1,382 | 916 | 58,033 | 已超 1,350 目标、距 1,400 止损 18 行 |
| **exp24 `qoi_unified_block_exp.h`** | **1,951** | **1,380** | **84,757** | 物理 2,010 行；相对 QNC4 **+569 counted（+41.2%）**、+464 分号、+26,724 B |
| exp24 去 RGB 段（临时副本） | 1,566 | 1,049 | 67,021 | +184 counted（接近 exp23 32×1-only 1,560） |
| RGB 段（物理行） | — | — | — | 395 物理行 / 约 +385 counted（load/store SWAR/标量转置、alpha 子头适配、编解码循环） |
| 444 32×1 几何（物理行） | — | — | — | 147 物理行 / 约 +178 counted（独立循环，未并入 sx trait） |
| 16 样本块原语（物理行） | — | — | — | 807 物理行（块核不变） |
| 冻结 QP `qoi_unified.h` + `qoi_unified_core.h` | 503 + 247 = **750** | 357 | 32,552 | 7/7 PASS |

- **单核总行数**：若删除 QP，单核总量即 exp24 头 **1,951 counted**（相对 E+ 双核 750+1,382=2,132 仅省 **181 counted / −8.5%**），仍远超 ≤800 主标准（2.44×）与 1,400/1,450 止损/Go 线；`tools18` 4/7 硬检查失败（counted、分号、bytes、≥3 分号行）。
- **合并 trait 与压缩估算**：本原型 444 32×1 仍独立复制循环（147 物理行）；按设计估算把 444 并入 `qn_encode_sy/qn_decode_sy` 的 `sx=1` trait 约需 +50–70 counted，若同时把 RGB 段从 385 counted 压到 150–230，统一头估计 **~1,550–1,700 counted**（仍 >800 约 2×、>1,400/1,450）。2 页 PDF 未试排，按现有 QNC4 已贴近 7.6pt/6.9pt 与 4.5 mm 边距下限，预计需 **≥3 页**。

## 5. Go / No-Go 判定与 post-round24 交叉验收

| Go 条件 | 实测 | 判定 |
|---|---|---|
| 449 项回环 0 失败 | K1 449/449、K0 449/449、容器抽验 57/57；合成 3,070×3 / San / QEMU / SIMD 全 0 | **PASS** |
| RGB24 聚合胜 QP ≥10% | −13.41% | **PASS** |
| RGB24 逐项胜 QOI ≥98% | 263/292 = 90.07% | **FAIL** |
| RGBA32 聚合不劣于 QP +5% | −2.00% | **PASS** |
| RGBA32 逐项胜 QOI ≥95% | 111/157 = 70.70% | **FAIL** |
| RGB 短筛编 ≥0.95× / 解 ≥1.10× QOI | 1.033× / **1.081×** | 编 PASS / 解 **FAIL** |
| RGBA 短筛编 ≥1.0× / 解 ≥1.15× QOI | **0.925× / 0.529×** | **FAIL** |
| 420 instr/B 退化 ≤1% | 最大 **+0.00%** | **PASS** |
| 420/422 字节与冻结一致 | 4×449 全量哈希相同；420 流字节零差异 | **PASS** |
| 行数 ≤1,450 且 2 页 | 1,951 counted；2 页未验证但预计不可行 | **FAIL** |
| No-Go：RGBA 逐项败 QOI >15 项 | **46** | **触发** |
| No-Go：BearSheet 输 QOI | 365,329 > 287,187（+27.2%） | **触发** |
| No-Go：RGB 编 <0.85× QOI | 1.033× | 未触发 |
| No-Go：RGBA 吞吐较 QP 跌 >35% | 编 **−52.7%** / 解 **−64.5%** | **触发** |

- **exp24 正式判定：No-Go。** 冻结 E+（release22）不修改、不引入统一 RGB 块核、不重开封板。该实验证明：语法与 420/422 零副作用成立，自然照片/视频/游戏等连续色调 rgb24 压缩率明显胜 QP；但（a）UI/透明/少色内容依赖像素级 INDEX64/RUN，RGBA 逐项 46 败（29.3%）远超 5% 线，`BearSheet` 亦输 QOI；（b）标量 RGBA 解码 12.78 instr/B，较 QP 跌 64.5% 吞吐；（c）行数 1,951 counted，即使合 trait/压缩估算也 >1,550，无法满足 ≤800/1,400 与 2 页。压缩聚合 Go 与 420 零副作用不足以抵消明确触发止损线的失败。
- **post-round24 交叉验收**：`gemini-4-neon-xhigh`，conversation **`0e460b4c-245b-4f02-88f1-ac14c298db35`**；提示词与响应见 [post_round24_prompt.md](../research/qoi-next/round24/agy/post_round24_prompt.md)、[post_round24_response.md](../research/qoi-next/round24/agy/post_round24_response.md)。结论：**完全认可** exp24 的 No-Go 与全部结论；核对 `compression_summary.txt`、`timing_rgb_compare.txt`、`timing_420_side_effect.txt`、`line_count_variants.txt`、`block_code_identity.txt`、`old_reject.txt` 等原始产物；三条硬止损线同时触发（RGBA 逐项败 QOI 46>15、BearSheet 输 QOI +27.2%、RGBA 吞吐较 QP 跌 −52.7%/−64.5%>35%），叠加 RGB 逐项 90.07%<98%、解码 1.081×<1.10× 及行数 1,951 超标，No-Go 稳固无争议；**无需补充实验，可直接归档提交**（`release22` 一字不动）。
- **附注三处原型微瑕（均不翻转 No-Go，归档备忘）**：① 解码 `run`/UP-run 仍逐组调用含 4 次 `memset`、逆变换与转置的 `qn_rgb_store`，推高 `rgba_strat` 解码至 12.783 instr/B（高于编码 11.510）；即便补齐紧排域 run 快路径与 RGB24 SWAR 转置，也无法消除编码侧 −52.7% 差距及 46 项 UI/透明失利。② `qoi_next_encode` 的 `ngy` 漏判 `fl==0x00`（误按 `(H+1)/2` 算，因 `8/2==4` 凑巧覆盖每组 +4 B 最坏头开销未越界），且报告称 `0x00` 含 `bit5=0x20` 的表述略欠精准。③ `bench_rgb_compare.py` 在 `rgba_strat` 文本末行误打印 RGB 的 0.95×/1.10× 阈值标签（`REPORT.md` 判定表已按 1.0×/1.15× 正确核算）。
- **给用户的简明答复**：架构上可行（32×1 六块 + K1 可逆变换并入 QNC4 自洽、对 420/422 零副作用），但实测数据明确否决它作为 E+ 双核的替代方案——压缩率在自然内容占优却在 UI/透明大面积逐项失利，纯 C99 标量 RGBA 吞吐较 QP 跌 52.7%/64.5%，行数 1,951 也不满足预算；**当前 E+（release22）保持冻结不动**。

## 6. 若做 v2 统一块核的条件与取舍

- **预算与目标须显式调整**：若仍看重「全格式单块核 + 统一 SIMD/SIMT 流水线」，需把主目标从「纯 C99 ≤800 行/2 页全能标量」切换为「SIMD/SIMT 统一管线」，并接受核心放宽至 **~1,700–1,900 counted、规范 ≥3 页**，以及每帧 `3W/4W` 行缓冲与标量 RGBA 较慢作为 SIMD 前的过渡。
- **先解决性能转折点**：先实现 AVX2/NEON 组级转置 + 块核（利用 `vpshufb`/`vtbl`），实测能否把 RGBA 转置税压到可接受；同时把 RGB24 转置改为 SWAR/AVX2 后复测短筛，确认 RGB 解码能否稳定过 ≥1.10× QOI（当前 1.081×，差距较小）。
- **UI/透明是根本问题**：K1 对连续色调有效，但无法替代像素级 64 槽 INDEX64、逐像素 RUN 与跨块重复。若 v2 必须统一，推荐**帧级/内容级双模式**（自然图像走块核，UI/少色/透明走像素核），而不是块核内嵌 B2R（exp16 已证标量编码 50.55 instr/B、行数与规范膨胀，且与 KISS/≤800 冲突）。帧级双模式优于块核内嵌 B2R。
- **保留 K1 与可精简项**：K1 必须保留（K0 8.2993 bpp 仅比 QOI 少 0.17%，且比 K1 大 23.17%，RGB 编码指令也更差 23.63 vs 22.15 instr/B）。合并 `sx∈{1,2}` 采样 trait 可顺带消除原型 444 独立循环（147 物理行/约 178 counted），估算省 ~100+ 重复行，但不改变行数否决。
- **若继续数据探索**：优先测「按内容类别/帧级模式选择」的混合方案（例如帧头 mode 位）在 449 项上的混合字节与复杂度，而不是继续给块核加 B2R；补测 U0/U2 的压缩与速度消融；所有正式速度须修复口径、配置交错并在静默环境重测。
- **若用户不接受放宽**：保持 release22 E+ 封板，统一 RGB 块核与 444 仅保留为隔离实验记录；v1 采用 E+ 是当前证据支持的最优工程取舍。

## 7. 限制与未覆盖

- 449 项为 `bin/data` 的 rgb24/rgba32 原生图像（照片/游戏/视频帧/窗口/合成 UI/alpha 资产）；`bin/data` 没有原生 YUV444，本实验仅评 RGB/RGBA，不与 exp23 派生 I444 的 bpp 直接横向比较（派生 YUV 值域更窄/经整数转换，测值不能作同源基线）。
- K1 只测 `(G,R−G,B−G)` 与 K0 独立分量；未测其他可逆变换或逐块自适应 K0/K1（会增加组头 bit 或重复头）。
- 未实现 U0（逐组重转置上行）与 U1/U2 全量压缩/速度对照；`QN_RGB_UP=0` 仅做合成正确性测试。
- 吞吐为非最终短筛：WSL2/i9-9900K 共享主机、loadavg 0.82–0.97、无缓存预热/频率锁定；仅 perf14 `rgb_strat`（12 项）/`rgba_strat`（32 项）与 public API，绝对值含 malloc/free 与 exp24 行缓冲分配，不能与正式 gate22 混用；全量 449 项短筛未做。
- RGB24 转置为标量（未 SWAR/AVX2 化）；RGBA 4×4 SWAR 转置已实现但仍有逐组 memcpy/写回；未对 RGB 组级路径写 AVX2/NEON 实现，仅验证未改的 16 样本块核（simd17 60,612 块）。aarch64 仅 QEMU 功能验证，不用于性能/周期结论。
- 2 页 PDF 未重排/验证；行数仅 `tools18` 统计（含临时单变体副本）；`sx=1` trait 合并与 RGB 压缩为估算，未实现。
- 容器沿用 `QNC4` magic + 新 flags 仅为隔离实验，不是最终版本号/规范；2 页/3 页结论基于本原型，不等于未来重构后的精确值。
- 原型三处微瑕见 §5（解码 run/UP-run 逐组重写；`ngy` 漏判 `fl==0x00`；bench 文本阈值标签误打印），均不影响 No-Go 判定；本报告如实保留。
- 本轮未修改 release22 / exp23_yuv444 / c99ref21_* / wide22 / gate22 / bin/data 等冻结目录或数据；若后续并入需重新跑 gate22 / wide22 / 独立复核全套，不能引用本实验替代。

## 8. 交付、证据与复现

- **本轮写入范围**：本报告 `docs/qoi-next-validation-24.md`（新增）与 `research/qoi-next/README.md`（首段加 24 轮链接、历史长段末追加 24 轮摘要，保留原文与 QNC3 作废提示）；隔离实验由 task-125（`exp24_unified_block`）写入 `research/qoi-next/exp24_unified_block/` 与 ignored `bin/qoi-next-research/build-exp24/`；讨论记录在 `research/qoi-next/round24/agy/`。未 git add/commit/stage。
- **Timeline / 任务**：`tree=tree-081419a5d747b415`（QOI Next 第 24 轮：RGB/YUV 统一块核隔离实验），tasks=`finalize`；共享任务 `task-125`（exp24_unified_block 隔离实验，已完成）、`task-126`（第 24 轮总报告与研究索引更新，本任务）。
- **交付文件**：`exp24_unified_block/` 下 `qoi_unified_block_exp.h`、`tests_exp24.c`、`real_check_exp24.c`、`bench_rgb_compare.py`、`bench420_side.py`、`exp24_plugin.c`、`exp24_yuv_plugin.c`、`enc_digest.c`、`old_reject.c`、`make_subsets.py`、`analyze_compression.py`、`line_variants.py`、`block_hash.py`、`build.sh`、`REPORT.md`、`results/`。
- **关键证据**：`results/tests_{o2,k0_o2,u2_o2,san,aarch64_qemu}.txt`（3,070/0）；`real_k1.txt`、`real_k0.txt`（449 流 0 失败）；`real_san.txt`（61 项/0）、`real_aarch64_qemu.txt`（18 项/0）；`compression_items.csv`、`compression_summary.{json,txt}`（全量压缩率、分类、桶、逐项胜负）；`timing_rgb_compare.{json,txt}`（短筛与 instr/B）；`timing_420_side_effect.{json,txt}`、`side_*_{ref,exp}.txt`（420/422 零回退）；`line_count_exp24.txt`、`line_count_variants.txt`（行数账本）；`block_code_identity.txt`、`old_reject.txt`、`simd17_equiv_*.txt`；`logs/strict_*.txt`（17 份全部 0 B）。
- **复现**（WSL2，工作根目录；需 gcc/g++ 16.2.1、aarch64-linux-gnu-gcc 16.2.0、python3 与 ignored `bin/data` 449 项源 raw、`bin/qoi-next-research/build-c99ref21-yuv/derived/manifests` 420/422 派生流、既有 `build-simd17`、`perf14` 驱动与 manifests、`wide22/results` 的 QP/QOI 逐项字节）：`bash research/qoi-next/exp24_unified_block/build.sh`（默认编译 + 合成 O2/K0/U2/San/QEMU + 449 项 K1/K0 回环 + San/QEMU 抽样 + SIMD 重跑 + 块哈希 + 行数 + 压缩分析 + 短筛；`EXP24_SKIP_REAL=1` 跳过 449 项回环，`EXP24_SKIP_BENCH=1` 跳过短筛，`EXP24_FULL=1` 额外跑 4×449 的 420/422 字节摘要）。

## 9. Git 状态

- 本轮**尚未提交**；当前分支 `feat-qoi-next`，HEAD `ae774b7` `docs: record twenty-third-round commit reference`。
- 工作树当前：`research/qoi-next/round24/`、`research/qoi-next/exp24_unified_block/` 未跟踪；本报告 `docs/qoi-next-validation-24.md`（新增）与 `research/qoi-next/README.md`（修改）为本任务写入；冻结 E+（release22）逐字节未改，无 tracked 改动。
- 按约定**未执行 `git add`/`commit`/`stage`**。
- 提交将包含：本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round24,exp24_unified_block}`。
- **§Commit**：`6981744` `docs: add twenty-fourth-round unified RGB/YUV block-core feasibility study`（79 files changed, 8,680 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新与 `research/qoi-next/{round24,exp24_unified_block}`。另有补提交记录本 hash。
