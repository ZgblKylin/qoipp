# QOI-Plus 4:4:4 统一 Trait 核心封板（c99ref21_core）实验报告

> **非最终短筛**：本报告所有计时均为第 21 轮隔离原型短筛（CPU11、public、3×80 ms、20 ms warmup、seed 1607），**不是正式静默窗口证据，无 95% CI**；短筛期间主机有并行负载（loadavg 约 1–2），配对/中位比值可能差几个百分点，均如实列出。

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 任务：共享任务板 `task-112`；Timeline `tree-7b2472075ffc99a8`（QOI Next 第21轮 E+ 封板）；agent `core21`。
- 写入范围：仅 `research/qoi-next/c99ref21_core/` 与 ignored `bin/qoi-next-research/build-c99ref21-core/`；未修改 `exp20_unified/`、`exp19_rgb/`、`tools18/`、`perf14/`、`third_party/`；未执行 git add/commit/stage；未启动正式静默窗口。
- 基线固定：`research/qoi-next/exp19_rgb/qoi_plus.h` SHA-256 `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`。

## 0. 结论摘要

- **5 头收敛为 2 头并通过行数硬检**：`qoi_unified.h` + `qoi_unified_core.h` 合计 **counted 750**（目标 ≤750、硬限 ≤800）、semicolons 357、bytes 32,552（≤45,056）、>120 行 0、>140 行 0、逗号串行 0、≥3 分号行 0；`tools18/count_lines18.py` 组合 **7/7 PASS**。无压行。
- **RGB 解码相对 exp19 的回退已修复**：解码改为强制内联进公共入口 + `QP_LIKELY` 使 INDEX 分支恢复 fallthrough，并移除解码核心每像素 x 计数、改为惰性行边界（`row_end`）跟踪。官方短筛 rgb_strat 解码 **instr/B 10.326 vs exp19 10.867（−5.0%）**，配对 **1.018× exp19**、中位 1.025×；配对 **1.238× QOI**（目标 ≥1.05×，vs exp19 ≥0.97×、目标 ≥0.99/1.00）。
- **RGB 编码**：配对 **1.122× QOI**（≥1.05×）、**1.071× exp19**（中位 1.047×）；instr/B 16.697 vs 16.683（持平）。
- **RGBA**：编码配对 **1.987× QOI**（中位 2.057×，目标 >1.70×），vs exp19 配对 0.984× / 中位 1.093×（instr/B 持平 4.147，属短筛噪声，≥0.97× 达标）；解码配对 **1.585× QOI**（中位 1.605×，目标 >1.45×）、**1.101× exp19**，instr/B 2.519 vs 2.666（−5.5%）、cycles/B 1.667 vs 1.780。
- **字节等价**：256 项（6 manifest，RGB 71 + RGBA 185）与 exp19_rgb 逐字节 **diffs=0**，流合计 504,117,674 B 双侧一致；双向交叉解码 **0 失败**；perf14 verify 6 manifest 全部 `failures=0 cross_failures=0`。
- **I444/YUVA444P 平面路径改善**：短游程 n≤8 内联字节循环（避免 3/4 次 memset/memcpy 调用与 GCC 向量化膨胀），解码核心去每像素 x 计数；`qpu_view` 解码改为增量 x/y（无每像素除法）。旧/新同夹具交错消融：I444 解码 **instr/B 15.54→13.04（−16.1%）、cycles/B 9.00→7.45、MB/s 419–424→525–573**；YUVA444P 解码 **instr/B 11.90→10.00（−16.0%）、cycles/B 5.86→5.15、MB/s 640–643→743–796**；两者编码指令数不变（19.40 / 14.88），速度持平或略升。
- **正确性**：O2 与 ASan+UBSan 各 **checks=28351 failures=0**；aarch64 严格 C99 交叉编译 + 静态二进制经 QEMU (binfmt qemu-aarch64 10.2.3, QEMU_CPU=cortex_a76) **实跑全部单测 checks=28351 failures=0**；30 种紧排通道排列 + 全部 4:4:4 布局/视图互换测试通过；真实 I444/YUVA444P 74 项回环与 NV24/AYUV 视图一致性 **0 失败**。
- **未纳入**：`strip64` 可选位未加入（counted 已恰好 750；`model` 字节仍只接受 0/1 并拒绝 >1）；4:2:0 不在核心；无 SIMD/多线程；通用 view 编码仍按像素除法（非热路径，已标注）。详见 §7。

## 1. 交付物与实现结构

| 文件 | 作用 | counted | 分号 | bytes |
|---|---|---:|---:|---:|
| `qoi_unified.h` | 公共 API 声明、容器解析、适配 helper、3 组共享 layout hook、8 个 trait×布局实例化、公共入口 | 503 | 205 | 22,677 |
| `qoi_unified_core.h` | 唯一一套 QOI-Plus 单遍核心模板（encode+decode；INDEX/DIFF/LUMA/WIDE_LUMA/RUN/UP_RUN/LUMA_A/OP_A/RGB/RGBA），末尾清除本实例 trait 宏 | 247 | 152 | 9,875 |
| `tests/tests_qpu.c` | 合成/布局/30 排列/手工语义/负向/截断测试（不占总行数预算） | — | — | — |
| `tests/yuvbench.c` | I444/YUVA444P 短筛、真实数据 74 项回环/压缩率工具 | — | — | — |
| `qpu_plugin.c` | perf14 插件（RGB24/RGBA32；包装 `qpu_encode`/`qpu_decode`，label `qpu21`） | — | — | — |
| `build.sh` | 严格 C99、ASan/UBSan、aarch64 交叉 + QEMU 实跑、插件/driver/yuvbench 构建、行数审计、SHA | — | — | — |
| `bench.py` | verify/bytes/time/yuv 四阶段复现脚本 | — | — | — |
| `count_lines.py` | tools18 组合预算审计（2 个头文件求和） | — | — | — |
| `results/` | 行数/测试/构建/QEMU/bench 日志、字节/速度/YUV 结果 JSON+CSV、`logs/sha256.txt` | — | — | — |
| `../c99ref21_core.sha256.txt` | 本目录全部交付文件的 SHA-256 清单（生成于末尾） | — | — | — |

### 1.1 结构收敛（5 头 → 2 头）

- 删除旧 `qoi_unified_reset.h`、`qpu_dec_packed.h`、`qpu_dec_pos.h`；核心模板仍只写一份，被 `qoi_unified.h` include 8 次生成 16 个静态函数（4 trait × 2 布局类：紧排/平面 + 通用 view）。
- **共享 layout hook 组**：紧排 RGB/RGBA、平面 I444/YUVA444P、通用 view 各定义一套 hook（SIG、ENC_LOAD_AT/POS、DEC_STATE/ADVANCE/MORE/HAS_UP/RUN_OK/UP_OK/UP_VALUE/STORE/RUN/UPCOPY/AFTER_UP），组内多个 trait 实例复用；组边界与文件末尾 `#undef` 清空，核心末尾只清除每实例 trait 宏（`QPU_ENC_FN/DEC_FN/CH/YUV/INIT`）。
- **Trait 切换**（编译期、零运行时分支）：`QPU_CH` 3/4 通道；`QPU_YUV` 在核心内直接选择 RGB 绿相对变换或 YUV 恒等变换（`qpu_dd_*_rgb` / `qpu_dd_*_yuv`）与初始像素 `0xFF000000` / `0xFF808000`；`pa` 由 `QPU_PA (QPU_CH == 4 ? pa : NULL)` 在 I444 实例常量折叠；紧排 hook 用 `QPU_CH` 选择 3/4 通道路径。
- **容器与 API 不变**：`"QP"`、channels(3/4)、model(0=RGB,1=YUV 4:4:4)、LE32 width/height（12 B）；`qpu_encode/decode`、`qpu_encode_planar444/decode_planar444`、`qpu_encode_view/decode_view` 签名/语义不变。YUV 流 byte3=1，RGB/RGBA 流与 exp19 完全兼容。
- **链接属性**：`QPU_LINKAGE` 在紧排组为 `QP_FORCE_INLINE`（解码函数强制内联进 `qpu_decode`，与 exp19 的 `.part.0` 结构一致）；平面/view 组为 `static`（独立函数，避免把 I444+YUVA 两个大解码器塞进同一函数导致寄存器溢出）。

### 1.2 本轮性能改动

1. **RGB/RGBA 解码布局修复**：`QP_LIKELY(b0 < 0x40)` 使 INDEX 分支成为 fallthrough（exp20 中为 taken 回跳）；紧排解码强制内联进公共入口。反汇编核对热路径指令序列与 INDEX fallthrough 已恢复。
2. **解码去掉每像素 x 计数**：解码核心不再维护 `x`；新增 `QPU_DEC_UP_OK(n)` hook 在遇到 UP_RUN 时惰性维护行边界（紧排 `row_end` 字节指针 / 平面 `row_end` 位置 / view 增量 `vx`），每像素省去 `add/cmp/cmove` 约 3–4 条指令。编码器仍保留 x 跟踪（UP_RUN 检测需要）。RGB 解码 instr/B 10.87→10.33，RGBA 2.67→2.52。
3. **平面短游程**：`qpu_planar_fill/upcopy` 对 `n≤8` 使用内联逐字节循环（目标写入用 `volatile` 限定，阻止 GCC 自动向量化/内联化 `memset` 造成的巨型版本循环与栈溢出；语义不变），`n>8` 仍走 memset/memcpy。
4. **通用 view 解码**：`qpu_view_load_xy/store_xy/fill_xy/upcopy_xy` 使用 `(x,y)`；解码状态 `pos,vx,vy` 增量维护（仅在行回绕时做除法）；编码仍以 `pos/w` 取 x/y（非热路径，代码注释与本报告均已标注）。

## 2. 行数硬检（results/logs/count_lines.txt）

```
qoi_unified.h                counted= 503 semicolons= 205 bytes= 22677 >120=0 >140=0 comma=0 3plus=0 hard_pass=True
qoi_unified_core.h           counted= 247 semicolons= 152 bytes=  9875 >120=0 >140=0 comma=0 3plus=0 hard_pass=True
TOTAL counted=750 (limit 800, target <=750) semicolons=357 bytes=32552 (limit 45056) >120=0 >140=0 comma_chain=0 3plus_semi_lines=0
  [PASS] counted_lines_le_800
  [PASS] semicolons_le_800
  [PASS] bytes_le_44KiB
  [PASS] comma_chain_statements_eq_0
  [PASS] lines_over_140_eq_0
  [PASS] lines_over_120_le_10
  [PASS] three_plus_semicolon_lines_eq_0
COMBINED RESULT: PASS (0 checks failed)
```

- 两个文件均 `hard_pass=True`；组合 7/7 PASS；无压行（0 条 ≥3 语句/分号行、0 逗号运算符串行、最大行宽 ≤120）。
- 说明：`tests/`、插件、benchmark 脚本不计入核心行数预算（与 exp20/tools18 口径一致）。

## 3. 正确性

### 3.1 编译与 sanitizer（results/logs/）

- 严格 C99 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`：x86-64 `gcc 16.2.1` 与 `aarch64-linux-gnu-gcc 16.2.0` 的 TU、`tests_qpu.c`、插件、yuvbench 均 **0 告警**。
- `tests_qpu.c`：O2 **checks=28351 failures=0**；`-O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all` **checks=28351 failures=0**（`tests_o2.log`、`tests_san.log`）。
- **aarch64 QEMU 实跑**：`aarch64-linux-gnu-gcc -std=c99 -O2 -static ... tests_qpu.c -o tests_a64`，经 WSL binfmt（`/usr/bin/qemu-aarch64`，QEMU 10.2.3）`QEMU_CPU=cortex-a76 tests_a64` **checks=28351 failures=0**（`tests_a64_qemu.log`、`aarch64.log`）；同时保留 `-c` 严格编译对象。

### 3.2 单测覆盖（tests_qpu.c）

- 合成：29 尺寸（1×1、1×2、2×1、2×2、3×3、…、513×1、1×513、256×4、17×19 等）× 4 trait × 11 模式 = **1,276 回环**；模式含全常量、行拷贝（UP_RUN）、长 RUN、渐变、随机、调色板、方块、隐藏 RGB（alpha=0）、逐通道常量等；校验头/维度/长度/确定性/容量边界。
- 截断/尾随：小流逐长度截断拒绝、大流头/中/尾切片拒绝、尾随字节拒绝、容量 −1 拒绝、解码输出不足拒绝、保留算子 0xFD 拒绝、3 通道流出现 LUMA_A/OP_A/0xFF 拒绝、RUN/UP_RUN 越界与跨行拒绝、planar/view model/ch/dims/alpha 不匹配拒绝、view 空指针/step=0/model 非法拒绝等。
- **30 种紧排通道排列**（RGB 6 + RGBA 24）× 3 模式全枚举：view 编码与快速路径逐字节一致、view 解码字节一致。
- **4:4:4 布局/视图互换** × 3 模式：带 padding 平面、YV24、NV24/NV42（含 padding）、打包 YUV/YVU、AYUV、NV24+A（含 padding）；view 编码流等于快速平面流，解码有效样本正确且 padding 哨兵未被改写；NV24/YUVA 与快速平面 API 互相解码通过。
- 手工语义码流与编码锚点（RGB/YUV 的 DIFF/LUMA/WIDE/LUMA_A/OP_A/FE/FF/INDEX/RUN/UP_RUN 及初始像素）全部通过。

### 3.3 真实 RGB/RGBA 256 项（perf14 verify + 独立字节对比）

- `bench.py verify`：6 manifest（rgb_full59/rgb_strat/rgba_full148/rgba_strat/bear_rgba/new4_rgba）均 `failures=0 cross_failures=0`；`qpu21` 与 `qoi_plus19` 交叉解码 256/256 通过（`results/logs/bench_verify.log`、`verify_runs.json`）。
- `bench.py bytes`：**256 项 diffs=0**，RGB 457,278,833 B、RGBA 46,838,841 B、合计 **504,117,674 B** 两侧完全一致；逐项 SHA-256 对相同；`decode_failures=0`、`cross_decode_failures=0`（双向交叉解码）（`byte_equal.json`）。
- 压缩率与 exp19 完全一致：RGB 71/71 胜 QOI（−10.803%）；RGBA 184/185（−25.761%，唯一负项 `r10a50` 与 exp19 相同 +72 B）；合计相对 QOI −12.442%。

### 3.4 真实 I444/YUVA444P 74 项（results/real_yuv444.csv、real_yuv444_summary.json）

- 数据：由 `bin/data` 的 39 项真实 I420 与 35 项真实 YUVA420P 以最近邻色度上采样生成 4:4:4 输入（非原生 4:4:4 采集，原文件不改）；原始 I420/YUVA420P 不在核心范围。
- **74 项 roundtrip failures=0、NV24/AYUV 视图一致性 failures=0**。

| 组 | 项数 | raw 4:4:4 bytes | 码流 bytes | B/px | 同字节 QOI RGB 参考 | 同字节 QPU RGB 参考 |
|---|---:|---:|---:|---:|---:|---:|
| I444 | 39 | 294,709,665 | 69,716,832 | 0.70968 | 92,591,356 | 74,607,892 |
| YUVA444P | 35 | 132,049,124 | 18,328,572 | 0.55520 | 26,728,546 | 19,617,798 |

- 说明：QOI/QPU RGB 参考是把相同交错字节按 RGB24/RGBA32 模型编码（不同模型，仅同字节量级参考）；无上游 YUV444 实现基线。

## 4. 性能短筛（非最终；CPU11、public、3×80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；全部样本 `hw_ok=True`、`cpu=[11]`；短筛开始 loadavg 1.98/1.68/1.10（有并行负载；无其他 driver 进程）。**非最终、无 95% CI。**

### 4.1 RGB/RGBA：与 QOI、exp19_rgb 同台（results/timing.json、timing.csv）

| manifest | label | op | MB/s 中位 | instr/B | cyc/B | 配对 vs QOI | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 366.65 | 18.31 | 10.46 | — | — |
| rgb_strat | qoi_c | decode | 507.81 | 12.77 | 7.58 | — | — |
| rgb_strat | qoi_plus19 | encode | 392.96 | 16.68 | 9.39 | 1.089 | — |
| rgb_strat | qoi_plus19 | decode | 613.50 | 10.87 | 6.26 | 1.232 | — |
| rgb_strat | **qpu21** | encode | **411.32** | 16.70 | 8.94 | **1.122** | **1.071** |
| rgb_strat | **qpu21** | decode | **628.81** | **10.33** | 6.46 | **1.238** | **1.018** |
| rgba_strat | qoi_c | encode | 852.62 | 9.48 | 4.23 | — | — |
| rgba_strat | qoi_c | decode | 1438.63 | 5.29 | 2.63 | — | — |
| rgba_strat | qoi_plus19 | encode | 1605.13 | 4.15 | 2.23 | 1.910 | — |
| rgba_strat | qoi_plus19 | decode | 2096.35 | 2.67 | 1.78 | 1.458 | — |
| rgba_strat | **qpu21** | encode | **1753.66** | 4.15 | 2.27 | **1.987** | 0.984 |
| rgba_strat | **qpu21** | decode | **2308.92** | **2.52** | **1.67** | **1.585** | **1.101** |

中位比值（`mbps_median` 之比）与判定：

| 项 | 目标 | 配对 | 中位 | 判定 |
|---|---|---:|---:|---|
| RGB 编码 vs QOI | ≥1.05× | 1.122 | 1.122 | 达标 |
| RGB 解码 vs QOI | ≥1.05× | 1.238 | 1.238 | 达标 |
| RGB 编码 vs exp19 | ≥0.97×（目标 ≥0.99/1.00） | 1.071 | 1.047 | 达标 |
| RGB 解码 vs exp19 | ≥0.97×（目标 ≥0.99/1.00） | 1.018 | 1.025 | 达标 |
| RGBA 编码 vs QOI | >1.70× | 1.987 | 2.057 | 达标 |
| RGBA 解码 vs QOI | >1.45×（≥exp19） | 1.585 | 1.605 | 达标 |
| RGBA 编码 vs exp19 | ≥0.97× | 0.984 | 1.093 | 达标（instr 持平；短筛噪声） |
| RGBA 解码 vs exp19 | 持平/反超 | 1.101 | 1.101 | 达标 |

- RGB 解码相对 exp19 的修复证据：instr/B **10.326 vs 10.867（−5.0%）**；上一轮 exp20 的 0.934–0.971 配对已升到 1.018 配对 / 1.025 中位。独立复测 5 次（每轮 3×80 ms，seed 1607）解码配对 0.988–1.038、中位-of-paired 1.001；编码配对 1.023–1.079。短筛仍有 ±3–5% 噪声。
- RGBA 编码配对 vs exp19 0.984（中位 1.093）是噪声：instr/B 完全相同（4.147），cyc/B 2.27 vs 2.23 接近；未做 >1.5× 的无谓目标。
- 上述数字均为非最终短筛，未锁核独占，无 95% CI。

### 4.2 I444 / YUVA444P 短筛（自测；3×80 ms，CPU11；非最终）

计时夹具：I444 用 `auto_cam00_f00`（3840×2160，raw 24,883,200 B → 码流 7,568,870 B，0.304 B/px）；YUVA444P 用 `r14n05`（2700×1800，raw 19,440,000 B → 码流 3,511,067 B，0.181 B/px）。QPU 平面任务使用调用方缓冲区；QOI 参考为上游 `qoi.h` 每轮 malloc。

| 模型 | label | op | MB/s 中位 | instr/B | cyc/B | 流字节 |
|---|---|---|---:|---:|---:|---:|
| I444 | **qpu_i444** | encode | **387.88** | 19.40 | 10.09 | 7,568,870 |
| I444 | **qpu_i444** | decode | **511.05** | **13.04** | **7.53** | 24,883,200 |
| I444 | qpu_rgb_ref（同字节 RGB 模型） | encode/decode | 388.01 / 467.05 | 18.35 / 12.01 | 10.25 / 8.13 | 8,484,384 / — |
| I444 | qoi_rgb_ref（同字节 QOI RGB） | encode/decode | 343.80 / 459.88 | 19.49 / 13.54 | 11.03 / 8.57 | 10,950,028 / — |
| YUVA444P | **qpu_yuva444p** | encode | **539.54** | 14.88 | 7.25 | 3,511,067 |
| YUVA444P | **qpu_yuva444p** | decode | **732.80** | **10.00** | **5.02** | 19,440,000 |
| YUVA444P | qpu_rgb_ref（同字节 RGBA 模型） | encode/decode | 716.25 / 870.85 | 10.20 / 7.38 | 5.47 / 4.70 | 3,579,890 / — |
| YUVA444P | qoi_rgb_ref（同字节 QOI RGBA） | encode/decode | 506.29 / 745.29 | 14.92 / 9.65 | 7.52 / 5.39 | 4,246,943 / — |

**旧/新交错消融**（`results/planar_ablation.json`；old = exp20_unified 的 yuvbench，new = 本轮；同一 raw 夹具、CPU11、3×80 ms、两次交错运行，仍为非最终且受并行负载影响）：

| 模型 | 方向 | old instr/B | new instr/B | old cyc/B | new cyc/B | old MB/s | new MB/s |
|---|---|---:|---:|---:|---:|---:|---:|
| I444 | encode | 19.3982 | 19.3982 | 10.55 | 9.79 | 377–387 | 389–409 |
| I444 | decode | 15.5391 | **13.0375** | 9.00 | **7.45** | 419–424 | **525–573** |
| YUVA444P | encode | 14.8776 | 14.8776 | 7.21 | 7.54 | 519–531 | 527–533 |
| YUVA444P | decode | 11.9038 | **9.9954** | 5.86 | **5.15** | 640–643 | **743–796** |

- 编码路径未改（仅共享 hook / 选择编译期常量），指令数持平，速度持平或略升；解码指令数下降约 16%，速度/周期显著改善。
- 设计文档的 I444/YUVA444P 参考线（encode ≥350 MB/s、decode ≥550 MB/s）：最终短筛 I444 decode 511.05（略低于 550 参考线，非强制；instr/cycles 已明显改善），YUVA decode 732.80；低负载交错运行 I444 decode 525–573（一次 572.70）。夹具不同（4K 自然图 vs 2700×1800 alpha 图），两者 MB/s 不可直接横比。
- 参考行均为不同模型（把相同交错字节当 RGB/RGBA 编码），且 QOI 参考含每次调用分配；无上游 YUV444 基线，不能据此宣称相对 QOY3/QOY4 或任何 YUV444 实现的速度/压缩优势。

## 5. 复现（WSL，工作树根目录）

```sh
bash research/qoi-next/c99ref21_core/build.sh                  # 严格 C99/O2 + ASan/UBSan + aarch64 交叉/QEMU + 插件/driver/yuvbench + 行数审计 + SHA
python3 -B research/qoi-next/c99ref21_core/bench.py verify     # 6 manifest × 3 插件回环 + qoi_plus19 交叉解码
python3 -B research/qoi-next/c99ref21_core/bench.py bytes      # 256 项 qpu21 vs exp19 逐字节 + 双向解码
python3 -B research/qoi-next/c99ref21_core/bench.py time       # CPU11 3×80ms 短筛（非最终）
python3 -B research/qoi-next/c99ref21_core/bench.py yuv        # I444/YUVA444P 计时 + 真实 74 项回环/压缩
python3 -B research/qoi-next/c99ref21_core/count_lines.py      # 2 头文件组合行数/分号/字节/行宽/逗号审计
```

- 日志：`results/logs/{tests_o2.log,tests_san.log,tests_a64_qemu.log,aarch64.log,bench_verify.log,bench_bytes.log,bench_time.log,bench_yuv.log,count_lines.txt,sha256.txt,build.log}`。
- 结果：`results/{byte_equal.json,bytes_summary.json,bytes_summary.csv,bytes_per_item.csv,timing.json,timing.csv,time_runs.json,environment.json,verify_runs.json,yuv444_timing.json,yuv444_timing.csv,yuv444_timing_i444.csv,yuv444_timing_yuva444p.csv,yuv444_selection.json,yuv444_environment.json,real_yuv444.csv,real_yuv444_summary.json,planar_ablation.json}`。
- 关键输入 SHA-256（`results/logs/sha256.txt`；完整清单见 `../c99ref21_core.sha256.txt`）：
  - `qoi_unified.h` `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f`
  - `qoi_unified_core.h` `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c`
  - `qpu_plugin.c` `4a4c26d5468ee1481ee79c70fafa2f8fe9e31a20410f75c8cee486b794ee76bd`
  - `tests/tests_qpu.c` `b7cce46124523e41c5fed9641f793567af7b9e56ef0111b14e36278fe813f555`
  - `tests/yuvbench.c` `731afccf65b9485fcd99495642b1ed22a3376d7c1e914790c6ea6417a784579f`
  - `build.sh` `b3cf1d4702f19c9f3064e7b932af00b0032a05c3ed45ab311cb2d736379ee1bc`
  - `bench.py` `70e8762fc79e715d84a2f185ba7cebf667c4ef4fbf616d0192c8a92d36275bfe`
  - `count_lines.py` `9507c8a2eb2bf744974709710fb9120822a6dd58ef13c7f67ff6daeaefb66f64`
  - exp19 基线 `qoi_plus.h` `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c`

## 6. 与第 20 轮的差异/取舍

1. **头文件数 5→2**：通过共享 layout hook 组 + 每实例仅保留 5 个 trait 宏，把 5 头 748 counted 压到 2 头 **750 counted**；新增平面短游程、view 增量 x/y、解码行边界优化，同时保持 0 压行、0 逗号串行。
2. **RGB 解码修复路线**：`always_inline`（紧排组）+ `QP_LIKELY(INDEX)` 恢复 fallthrough + 解码去 x 计数；此前 exp20 的“独立 static 解码函数 + 每像素 x”在短筛中相对 exp19 为 0.93–0.97，本轮 instr/B 已低于 exp19 5%，配对/中位稳定 ≥1.0。
3. **平面优化**：短游程内联循环需用 `volatile` 目标写阻止 GCC 自动向量化；否则会产生巨型版本循环和栈溢出并使 I444/YUVA 解码变慢（本轮调优中实测到该回退后已修正）。平面/view 解码保持独立 static 函数，避免两 trait 内联到同一入口造成寄存器溢出。
4. **未做（与用户约束取舍）**：不将 4:2:0/4:2:2 纳入核心；不追 RGBA 解码 >1.5× 的无谓目标；不改哈希/位宽/预测器（保持 exp19 字节等价）；不增加 SIMD/多线程；`strip64` 可选位未纳入。

## 7. 限制与边界

1. **非最终短筛**：所有时间为 3×80 ms、public、CPU11、seed 1607 的隔离短筛，无 95% CI；并行 host 负载（loadavg ≈1–2）导致配对与中位、轮次间波动（RGB 解码配对 0.99–1.04，I444/YUVA MB/s 波动 10–20%）；正式静默 Gate 仍需独占低负载复测。指令数/周期计数比 MB/s 稳定，已给出。
2. **strip64 可选位未实现**：counted 已恰好 750，未在 `model` 字节加入高位 flag；解码器仍只接受 model 0/1 并拒绝 >1。若 T4 规范纳入 strip64，需要另省行数并补解码/编码验证；本核心当前不声称支持 strip64。
3. **通用 view 编码仍每像素除法**：`qpu_view_load_at` 以 `pos/w` 求 x/y（非热路径）；view 解码已改增量 x/y。view 编/解码未做性能承诺，仅保证正确性。
4. **4:2:0/4:2:2 不在核心**：仅逐像素 4:4:4（RGB24/RGBA32/I444/YUVA444P）；NV12/NV21/I420/YV22/I422 等采样网格不在本实现中。
5. **YUV444 无原生数据/上游基线**：I444/YUVA444P 74 项由真实 I420/YUVA420P 最近邻上采样生成；速度/压缩仅作自测与旧/新消融，不是对 QOY3/QOY4 的竞争声明；参考行是同字节 RGB 模型。
6. **无 SIMD/多线程**：纯 C99 标量；strip/多线程/SIMD 不在本轮 T1 范围。
7. **API 边界**：平面/view 解码无容量参数（调用方保证缓冲与 stride/step 有效）；`qpu_decode_view` 要求头 model/ch 与 view 一致且 w/h 相同；编码容量上界 `12 + w*h*(ch+1)`。
8. **RGBA 编码 vs exp19 配对 0.984**：instr/B 相同、中位 1.093，属短筛噪声；满足 ≥0.97× 的封板门禁，但不宣称显著反超。
9. **I444 decode 最终短筛 511 MB/s**：略低于设计文档 550 参考线（非强制），但 instr/B 13.04、cycles/B 7.53 已显著优于 exp20（15.54/9.00），低负载交错运行达 525–573 MB/s。

## 8. 结论

- 4:4:4 统一 Trait 核心在本轮完成封板：2 头 750 counted / 357 分号 / 32,552 B、tools18 7/7 PASS；RGB/RGBA 256 项字节等价 diffs=0、双向交叉解码 0 失败；O2/ASan+UBSan/aarch64 QEMU 各 28,351 checks 0 失败；30 排列与 4:4:4 布局/视图互换全过；真实 I444/YUVA444P 74 项回环 0 失败。
- 性能短筛全部达到 lead 校正后的目标：RGB 编/解 vs QOI 1.122/1.238、vs exp19 1.071/1.018（中位 1.047/1.025）；RGBA 编 1.987×QOI、解 1.585×QOI 且 vs exp19 1.101；RGB 解码 instr/B 降 5.0%，RGBA 解码降 5.5%；I444/YUVA444P 解码 instr/B 降 16%，速度/周期改善，编码持平。
- 证据边界与未决项（非最终短筛、无 strip64、无 SIMD、YUV444 派生数据、view 编码非热路径）见 §7；正式静默窗口与全量 T3/T4/T5 由后续阶段完成。
