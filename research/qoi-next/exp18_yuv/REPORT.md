# exp18_yuv REPORT：QNC3 v2 YUV 精简正常格式快核（Track 2）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 任务：共享任务板 `task-103`；Timeline `tree=tree-3763857aab3d2630`（tasks `track-yuv`）；agent `exp18-yuv`。
- 写入范围：仅 `research/qoi-next/exp18_yuv/` 与 ignored `bin/qoi-next-research/build-exp18-yuv/`；未改 `c99ref16/`、`perf14/`、`third_party/`、`bin/data/`、`exp18_rgb/`、`tools18/`；未执行 git add/commit/stage。
- 状态：语法/正确性/字节/短筛全部跑完；**行数硬目标 ≤460 counted 未达**（实际 1102），**I420 编码性能目标未达**，**YUVA 114/119 未达（111/119）**；其余见下。未启动静默窗口，全部计时为**短筛选（非最终）**。

## 1. 交付文件、SHA-256 与行数

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `qoi_yuv.h` | YUV 快核（块核 + 宏组 + 平面调度；`#ifdef QOI_YUV_IMPLEMENTATION`） | `92bf6ec07c2c69832642b9393ac551b488b3386236fdd88ea622e8f2a738bc21` |
| `qoi_yuv_api.h` | QNC3 容器 + 公共 API 包装（`QOI_NEXT_IMPLEMENTATION`，与 ref16 同签名/错误码/flag） | `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` |
| `tests_exp18_yuv.c` | 合成 + 负向 + 块级/A 子头/容器测试（3820 checks） | `70a03d7ef363ace6c188a63716ae548728af7ae6fc5e854ff677e1a3840b029f` |
| `exp18_plugin.c` | perf14 插件（仅 I420/YUVA420P mask） | `cebd3ccb2643a735a54d5cfa3b7759e14de9073e57f8d1837ba992eaa81e1c7c` |
| `real_check.c` | manifest 逐项回环（YUV） | `63cf8df337f3aaf542accb8487ba4aaf1d7b1e5d523348357543ef9c510318a6` |
| `bench.py` / `verify_all.py` / `check.sh` / `build.sh` / `finalize.sh` / `ablate_encoder.py` | 短筛、14 manifests 逐项字节、Sanitizer、构建、编码消融 | 见 `results/sha256_inputs.txt` |

**行数（lead 的 `tools18/count_lines18.py`，见 `results/line_count_core.txt`、`line_count_api.txt`）**：

| 文件 | counted | physical | semicolons | bytes | >120 行 | >140 行 | comma-chain | ≥3 语句/分号行 | 2+ 语句/分号行 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `qoi_yuv.h`（core） | **1102** | 1134 | 742 | 43,870 | 0 | 0 | 0 | 0 | 0 |
| `qoi_yuv_api.h`（容器/API） | 126 | 134 | 86 | 5,175 | 0 | 0 | 0 | 0 | 0 |
| 合计（Track2 core+API） | 1228 | 1268 | 828 | 49,045 | 0 | 0 | 0 | 0 | 0 |

- 严格遵守“不压行、零逗号串行、一语句一行、正常大括号”：`packing audit` 显示 0 个 2+ 语句/分号行、0 个顶层逗号操作符，最长行 120 字符。行数全部是真实语句/声明/括号/表项，不存在 ref17 式口径失真。
- **未达 ≤460 counted 目标（实际 1102，超 2.4×）**；即使不计容器/API 也是 1102。超预算结构原因（按正常格式逐函数计）：
  1. 块核双通路是硬成本：`qn_dec16`（约 180 行）与 `qn_dec_tail`（约 115 行）必须分开（n==16 零除法/零 lomask/不栈清零 vs 短尾局部清零+循环），加上 `qn_enc_block`/encode`qn_plan`/`qn_emit`（约 290 行）与 SWAR/表/helper（约 150 行）；10 个 tag 的解析/发射各自 8–25 行。
  2. 宏组/平面层约 330 行：kind00/01/10/11 编解码、跨行 run 编解码、4 种 A 子头码（am=0..3，含 am=3 mask/k 校验）、6 个块调用点的 LEFT/UP 前驱（rowzero）与 A 子头 slot 逻辑。
  3. Track 1 实测 `qoi_plus.h` 为 365 counted / 239 分号；容器/API 最简也要 ~125 counted。要让集成 `c99ref18` ≤800 counted，Track2 需 ≤≈310 counted（≈475 分号），低于 10 个块 tag + 4 种组 kind + 2 套解码器在正常格式下的固有语句量。
  4. 按分配除 yconst 短组/稀疏组头/am0 16 项表估计只省 ~85 压缩行；无法弥补 ~640 行差额。本轮按 lead 指示**未为凑行数压行或删功能/测试**，保留可读正常格式版本；若要达到 ≤460，只能删减语法（如去掉 SP1/SPARSE-SMALL/SPARSE8/SP2/ESC2/ESC4/HALF_FIXED 中的多项）、大幅合并编解码（会改变性能路径），或放宽正常格式化口径（如允许 2 语句/行，可望落到 ~500 行区间但仍需实测）。**本实现的诚实最小正常格式行数即 1102 counted（742 分号）**。
- 其它约束：纯 ISO C99，无 `__int128`/builtin/`static` 可写全局（仅 `static const` 只读表），单次上界 malloc（encode `14+raw+groups*(yuva?12:8)+64`，decode `raw+32`），无 CRC；小端主机假设（SWAR `memcpy` 64-bit load/store）。

## 2. 正确性与负向验证

- **严格编译**：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 tests/plugin 0 告警（`logs/strict_compile_x86.txt` 为空）；`aarch64-linux-gnu-gcc 16.2.0` 同参数静态编译 tests 与 plugin 0 告警（`logs/strict_compile_aarch64*.txt` 为空）。
- **合成（O2）**：`tests_exp18_yuv` **checks=3820 failures=0**（`results/tests_o2.txt`）。覆盖：1×1、2×1、1×2、…、513×11 等 24 种尺寸 × I420/YUVA × 9 种图样（渐变、随机、条带、小残差、A=0 隐藏非零 YUV、全常量、全零、稀疏脉冲、长 run 512×32/1024×64/600×3/1920×8），含奇宽奇高、长 LEFT/UP run；块级随机 n=1..16 × 残差宽度 × LEFT/UP 回环；显式触发 tag 0/1..8(2..8)/9/10/11/12/13/14/15（含 w0>0,w1>0 与 w0=0,w1>0 HALF_FIXED）；n=9..16 × w0,w1=0..8 共 720 组 HALF_FIXED 手工载荷解码对拍；A 子头 am=3 k=1/k=2 回环。
- **负向 0 失败**：HALF_FIXED n≤8 / w0>8 / w1>8 / 截断拒绝；am=3 mask=0(k=0)、k>2、k=1 未用高位非零拒绝；am=0 无上行、am=1 非 0x01、am=2 截断拒绝；kind10 bit2/bit5 置位、I420 achg、gy=0 yup、run count=0/过长 run/缺 ext 字节拒绝；kind3 on I420 拒绝；SP1 pos≥n、SPARSE 位图 0/越界、SP2 p1≤p0/p1≥n、ESC 截断拒绝；容器坏 magic/flags/hflags/短流/尾随字节/out_format 不匹配/零尺寸/RGB 拒绝；FIXED w=1 手工流解码。`A=0 隐藏非零` 通过 round-trip 逐字节验证（`pat=4` 与随机 alpha）。
- **ASan/UBSan**：`results/tests_san.txt` checks=3820 failures=0；真实抽样 116 项 = YUV 67 项（i420_strat 25 + yuva_strat 32 + new4_i420 4 + new4_yuva 4 + bear_i420 1 + bear_yuva 1，33,992,278 B）由 exp18_yuv 解码 + RGB/RGBA 49 项（rgb_strat 12 + rgba_strat 32 + new4_rgba 4 + bear_rgba 1，57,872,807 B）由只读 c99ref16 解码，**0 失败**（`real_san_yuv67.txt`、`real_san_rgb49.txt`）；ASan leak 检测开启。
- **真实 manifest（O2）**：8 个 YUV manifest **506 项全回环 0 失败**，总流 711,093,871 B（`results/real_o2_yuv.txt`）。
- **14 manifests / 762 项**：perf14 driver public 逐项 encode→decode 校验：`verify_all_items.csv` / `bytes_summary_exp18yuv.json`；YUV 506 项（exp18yuv）+ RGB/RGBA 256 项（ref16，SAME AS ref16 未改动）全部 `own_public_ok=1`，**failures=[]，762/762 回环通过**。说明：Track2 只管 YUV；RGB/RGBA 的回环由只读 c99ref16 代跑，不把 RGB 字节计入 Track2 收益。
- **aarch64 QEMU**：WSL binfmt_misc 的 `aarch64` handler 直接运行静态 aarch64 tests（PATH 无 `qemu-aarch64` 可执行文件，但 `/proc/sys/fs/binfmt_misc/aarch64` 可用）：`SUMMARY checks=3820 failures=0`（`results/tests_aarch64_qemu.txt`）。QEMU 仅功能验证，不报性能。

## 3. 压缩率（perf14 public encode；`results/bytes_summary_exp18yuv.json`、`verify_all_items.csv`）

| manifest | items | exp18_yuv B | ref16 B | QOY/QOI B | vs ref16 | vs 上游胜/平/负 |
|---|---:|---:|---:|---:|---:|---|
| i420_full320 | 320 | 655,441,582 | 661,237,201 | 782,840,259 (QOY3) | −0.877% | **320/0/0** |
| i420_strat | 25 | 28,652,379 | 28,923,970 | 33,749,197 (QOY3) | −0.939% | **25/0/0** |
| new4_i420 | 4 | 535,261 | 543,596 | 644,203 (QOY3) | −1.534% | **4/0/0** |
| bear_i420 | 1 | 168,873 | 169,039 | 170,480 (QOY3) | −0.098% | **1/0/0** |
| yuva_full119 | 119 | 21,660,011 | 21,773,939 | 27,562,904 (QOY4) | −0.523% | **111/0/8** |
| yuva_strat | 32 | 3,693,466 | 3,703,203 | 5,573,189 (QOY4) | −0.263% | **28/0/4** |
| new4_yuva | 4 | 721,118 | 732,874 | 887,706 (QOY4) | −1.604% | **4/0/0** |
| bear_yuva | 1 | 221,181 | 221,385 | 228,958 (QOY4) | −0.092% | **1/0/0** |
| rgb_full59 + rgb_strat + rgba_full148 + rgba_strat + new4_rgba + bear_rgba | 256 | （Track1 范围，ref16 原样） | 445,398,290 | 575,752,625 (QOI) | 0 | ref16 对 QOI 256/0/0 |

- **I420：350/350 严格胜 QOY3**（full320 320/320、strat 25/25、new4 4/4、bear 1/1）；I420 合计 684,798,095 B，较 ref16 690,873,806 B **−6,075,711 B（−0.8794%）**。
- **YUVA：full119 111/119（未达 ≥114/119，差 3 项）**；strat 28/32；new4 4/4；bear 1/1。YUVA 合计 26,295,776 B，较 ref16 26,431,401 B **−135,625 B（−0.5131%）**。ref16 原本失利的 r10a33(+14) 本实现翻正。
- **合计**：YUV 506 项 711,093,871 B，较 ref16 YUV 717,305,207 B **−6,211,336 B（−0.8659%）** → 按 YUV 口径达到 ≤ref16−0.8%；按 14 manifests 762 项全量（RGB 保持 ref16）为 1,162,703,497→1,156,492,161 B，**−0.5342%**，未达全量 −0.8%（若集成需 Track1 RGB 再较 ref16 省 ≥3.09 MB）。对上游全量 −18.98%。
- **bear 3/3 胜**：bear_i420 168,873 < 170,480；bear_yuva 221,181 < 228,958；bear_rgba 由 ref16 265,089 < 287,187（Track1 范围）。
- **YUVA full119 失败 8 项（exp18−QOY4）**：r10a52 +445、r10a37 +247、r10a44 +189、r10a41 +161、r10a42 +133、real_icon_family +113、syn_flat_semitransparent +7、syn_flat_transparent +5。yuva_strat 失败 4 项：r10a42 +133、real_icon_family +113、syn_flat_semitransparent +7、syn_flat_transparent +5（与 full119 重叠）。
  - 失败归因：(a) `syn_flat_*`（256×256 扁平图，34 B 级）依赖已按要求删除的 **yconst 短组**（首组 4B 普通头+块残差 vs kind10 yconst 1+6B）；(b) r10a41/r10a42/real_icon_family/r10a44 等 120×120 reaction/icon 的大头差值来自已按要求删除的 **kind10 稀疏组头** 与 **am=0 16 项单槽表**（exp17 B_b2r_open 带这些特性时 115/119，其中 r10a41 +22、r10a44 +16、real_icon_family +20，且其余多处改善）。在本轮授权语法内未找到可补回 ~100 B 的合法机制；消融表明即使打开全套预测器/escape 评估也不能翻转这 8 项（见 §5）。

## 4. 性能（短筛选，**非最终**；CPU9 绑核，public API，3 轮 × 80 ms，20 ms warmup，seed 1607，`--hw-counters`；`results/timing_i420_strat.json`、`timing_yuva_strat.json`）

环境：WSL x86-64，gcc 16.2.0，`-O2` 无 `-march=native`；loadavg：I420 1.74→1.78；YUVA 1.78（共享机有其他负载）；全部 `hw_ok=1`，进程绑核 CPU9；**短筛不可作最终验收**。

| suite | label | op | MB/s | instr/B | cyc/B | 配对 MB/s 倍率 vs QOY |
|---|---|---|---:|---:|---:|---:|
| i420_strat | exp18yuv | enc | 359.49 | **23.79** | 11.04 | **0.941×** (QOY3 381.92) |
| i420_strat | exp18yuv | dec | 738.56 | **10.84** | 5.53 | **1.448×** (QOY3 509.99) |
| i420_strat | ref16 | enc / dec | 297.74 / 583.96 | 31.47 / 16.27 | 13.65 / 7.03 | 0.780× / 1.145× |
| i420_strat | qoy_e2e | enc / dec | 381.92 / 509.99 | 19.33 / 17.00 | 10.47 / 7.69 | 1× |
| yuva_strat | exp18yuv | enc | 898.07 | **9.36** | 4.59 | **1.182×** (QOY4 759.74) |
| yuva_strat | exp18yuv | dec | 1643.34 | **4.49** | 2.56 | **1.960×** (QOY4 838.54) |
| yuva_strat | ref16 | enc / dec | 701.51 / 1213.45 | 12.12 / 6.81 | 5.66 / 3.24 | 0.923× / 1.447× |
| yuva_strat | qoy_e2e | enc / dec | 759.74 / 838.54 | 12.25 / 9.50 | 5.38 / 5.06 | 1× |

**对目标判定（短筛）**：
- I420 解码：instr 10.84 ≤11.0 ✓，MB/s 1.448× ≥1.40× ✓ → **达标**（相对 exp16 原型 10.74 基本持平；instr/B 略高 0.1，但 MB/s 显著高于 QOY3）。
- YUVA 解码：instr 4.49 ≤4.8 ✓，MB/s 1.960× ≥1.75× ✓ → **达标**（instr/B 4.54→4.49）。
- YUVA 编码：instr 9.36 ≤9.5 ✓，MB/s 1.182× ≥1.10× ✓（本轮）→ **达标**；但前几轮同机短筛在 1.072–1.081× 波动（loadavg 1.4–1.5 时 QOY 基线 727–795 MB/s），**属边界值，静默窗口需复测**。
- I420 编码：instr 23.79 >19.0 ✗，MB/s 0.941× <1.05× ✗ → **未达标**（差 4.79 instr/B、~0.11× MB/s）。对照：exp16 原型默认 24.11 instr/B；本实现 23.79 仅小幅优于 exp16，未达到 19.0。相对 ref16（31.47）提升 24.4%，MB/s 1.207×。
- **短筛实际与差距**：4 项 instr/B 中 3 项达标（I420 dec 10.84、YUVA enc 9.36、YUVA dec 4.49），I420 enc 差 4.79；4 项配对 MB/s 中 3 项达标（I420 dec 1.448×、YUVA enc 1.182×、YUVA dec 1.960×），I420 enc 差 0.109×。YUVA enc/dec 的 MB/s 与 instr/B 方向一致但受共享机噪声影响 ≥±5%。

## 5. 关键消融与优化记录

**(a) 编码器剪枝的字节代价**（`ablate_encoder.py`，7 个 YUV manifest：yuva_full119/yuva_strat/i420_strat/new4_i420/new4_yuva/bear_i420/bear_yuva，共 163 项；base 55,652,289 B；`results/ablation_encoder.json`）：

| 变体 | 7-manifest 总字节 | 相对 base | 变化项 | yuva_full119 胜 QOY4 |
|---|---:|---:|---:|---:|
| base（本轮：单档 escape + 双评剪枝） | 55,652,289 | 0 | — | 111/119 |
| fullesc（w≥5 c≥4 同时试 ESC2+ESC4） | 55,597,130 | **−55,159 B (−0.099%)** | 137 | 111/119 |
| fullpred（所有块双评预测器） | 55,460,652 | **−191,637 B (−0.344%)** | 174 | 111/119 |
| fullboth（两者全开） | 55,404,298 | **−247,991 B (−0.446%)** | 174 | 111/119 |

结论：预测器双评剪枝与单档 escape 合计让抽样 YUV 字节回让 0.446%，但**不改变 8 个 YUVA 失败项**（fullboth 后 r10a41 +38、r10a42 +29、real_icon_family +67 仍负；syn_flat 不变）；因此 114/119 缺口来自被删除的 yconst/稀疏组头/am0 表，而非剪枝。I420 full320 未纳入本次消融（时间所限），只做 7 个较小 manifest。

**(b) 代码生成/内联与 plan 重写（I420 / YUVA strat 短筛 instr/B）**：

| 版本 | I420 enc | I420 dec | YUVA enc | YUVA dec |
|---|---:|---:|---:|---:|
| 初版（helper 未 inline，plan 用 costs[8] 数组+循环） | 27.98 | 12.26 | 10.78 | 4.94 |
| + 37 个 helper/`static inline`（GCC 部分内联） | 27.32 | 10.84 | 10.67 | 4.49 |
| + `qn_plan` 改顺序 if（去数组循环；字节不变） | **23.79** | **10.84** | **9.36** | **4.49** |

反汇编：`qn_enc_block`（6 个调用点）、`qn_plan`（4 个调用点）、`qn_dec16`/`qn_dec_tail`（每块调用）仍 out-of-line；`qn_enc_block` 内 SWAR 残差×2、signfold×2、宽度×2、plan（count_nz+SPARSE/HALF/ESC 评估）、emit（pack8×2+store）是 I420 编码高于 19 instr/B 的主因；`qn_plan` 去掉数组循环带来 −3.5 instr/B（最大单项收益）。decoder 端 `qn_dec16` 已按需求实现：n==16 专路（无除法/无 lomask、不栈清零、w==8 直通、w≤4 单次 ld64 拆半、ESC k=2/4 常量、tag0/SP1 直接填充、n==16&&!pred&&w≤5 单乘前缀和、HALF_FIXED 两半各自复用乘法前缀和且 w=0 跳过）；tail 独立短尾路径。

**(c) 其它硬件计数**：全部 `hw_ok=1`（`perf_event_open` 用户态 instructions/cycles，exclude_kernel/hv）；原始样本在 ignored `build-exp18-yuv/run_i420_strat`、`run_yuva_strat`，`results/timing_*.json` 汇总。

## 6. 风险、限制与复现

**主要缺口/风险**：
1. **行数硬目标未达**：core 1102 counted（目标 ≤460，超 2.4×）/ 742 分号；+API 126 → 合计 1228 counted / 828 分号 / 49 KB，已超集成 `c99ref18` 的 ≤800 行 / ≤800 分号 / ≤44 KB 全部门禁（且尚未计 Track1 365 counted/239 分号/14.5 KB）。本轮按指示不压行、不删功能/测试，诚实报告；集成前必须由 lead 决策：删减语法、接受超行/超分号、或明确允许 2 语句/行重新计行（本版本 0 个 2+ 语句行，若允许将缩短但属压行）。
2. **I420 编码性能未达**（23.79 instr/B vs ≤19.0；0.941× vs ≥1.05×）：需把 `qn_enc_block` 的 n==16 路径专化（像 exp16 enc16 那样直接展开并内联 plan/emit）、消除 out-of-line 调用与 SPARSE/HALF 的多余评估、或预计算掩码表；时间盒内未完成。
3. **YUVA enc MB/s 与 YUVA dec MB/s 处于边界**（1.072–1.196× / 1.724–1.966×，随共享机负载波动）；静默窗口需复测确认。
4. **YUVA 111/119（缺 3 项）**：授权语法内无法补回（见 §3/§5）；若必须 ≥114/119，需回滚部分删除项（yconst 短组或稀疏组头/am0 表），与本轮“删除”要求冲突，请 lead 裁决。
5. **全量总字节口径**：YUV 口径 −0.8659% 达标（≤−0.8%），但 14 manifests 762 项全量在 RGB 保持 ref16 下仅 −0.5342%；集成后 Track1 若相对 ref16 增大 RGB，全量 −0.8% 目标将无法达成。
6. **计时非最终**：全部为短筛选（3×80 ms、非静默、共享机 loadavg 1.3–1.8），未做 95% CI/独占窗口；数值仅作方向判断。
7. **语法严格性新增点**：am=3 除 `mask=(a0>>2)&15, 拒 k==0/k>2` 外，额外拒绝 k==1 时未用高位（`ah>>11`）非零；ref16/exp17 未拒绝此情形。编码器只产生高位 0，合法流不受影响；若 spec18 需容错可删该 1 行检查。am=2 仍按 ref16 不检查保留高位。
8. **语义边界**：小端主机；raw 仅 I420/YUVA420P 四布局之外不支持（I422/I444/NV12 由后续布局适配）；RGB/RGBA 不在本 header 内（Track1）；行首 LEFT 前驱固定 0（rowzero，与 simd17 消融 +0.0047% 一致）；同块 tag 编号按 round18：HALF_FIXED=15（simd17 早期 HALF tag 12 仅其内部定义，语义一致：n>8、w0|(w1<<4)、w0/w1≤8、前8样 w0 B、后 n−8 样 ceil((n−8)w1/8) B、w=0 半块全零、两半各自 bias）。
9. **未做**：独立 Python 解码/2 页 spec/AVX2/NEON kernel 对拍（属后续 spec18/simd18）；本轮仅参考 simd17 定义实现 HALF_FIXED/A 子头。

**复现命令**（worktree 根目录 WSL）：
```bash
bash research/qoi-next/exp18_yuv/build.sh      # 严格编译 + 合成 3820 checks + 插件构建
bash research/qoi-next/exp18_yuv/check.sh      # Sanitizer 合成 + 116 项真实抽样 + 506 项 O2 回环
python3 -B research/qoi-next/exp18_yuv/verify_all.py   # 14 manifests / 762 项字节与逐项回环（~95 s）
python3 -B research/qoi-next/exp18_yuv/bench.py i420_strat 3 80 20   # 短筛（非最终）
python3 -B research/qoi-next/exp18_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/exp18_yuv/ablate_encoder.py             # 编码器剪枝字节消融
python3 -B research/qoi-next/tools18/count_lines18.py research/qoi-next/exp18_yuv/qoi_yuv.h
# aarch64 严格编译 + binfmt_misc(QEMU) 运行
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static \
  -I research/qoi-next/exp18_yuv research/qoi-next/exp18_yuv/tests_exp18_yuv.c \
  -o bin/qoi-next-research/build-exp18-yuv/tests_exp18_yuv_aarch64
bin/qoi-next-research/build-exp18-yuv/tests_exp18_yuv_aarch64
```

**结果文件索引**：`results/line_count_core.txt`、`line_count_api.txt`、`tests_o2.txt`、`tests_san.txt`、`tests_aarch64_qemu.txt`、`real_o2_yuv.txt`、`real_san_yuv67.txt`、`real_san_rgb49.txt`、`verify_all_items.csv`、`bytes_summary_exp18yuv.json`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_i420_stdout.txt`、`timing_yuva_stdout.txt`、`ablation_encoder.json`、`check_final.txt`、`verify_final.txt`、`sha256_inputs.txt`；ignored 构建/日志/原始样本在 `bin/qoi-next-research/build-exp18-yuv/`。
