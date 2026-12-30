# exp20_sampling REPORT：4:2:0 接口层适配代价（A 路最近邻上采样 + B 路 2×2 打包）

> **EXPERIMENTAL / NON-FINAL**：本目录为第 20 轮隔离实验，不是正式参考实现，不写规范、不跑正式静默 gate；所有计时均为**短筛（CPU9，3×80 ms，非最终）**，只作 A/B/C/D/E 裁决证据。

- 任务板：`task-110`（owner `exp20-sampling`）；Timeline 上下文树：`tree-5f918821574889c8`（「QOI Next 第20轮：Trait 统一核心与接口层适配」）；本子会话未提供 timeline 工具，未另行新建树；agent：`exp20-sampling`。
- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/exp20_sampling/` 与 ignored `bin/qoi-next-research/build-exp20-sampling/`；**未修改** `exp19_rgb/`、`exp19_yuv/`、`perf14/`、`third_party/`、`tools18/` 等目录；**未执行 git add/commit/stage**；未启动正式静默窗口。
- 结论先行：**在保持「≤800 行、4:4:4 逐像素单核」的前提下，I420 无法在压缩率上超过 QOY3**。A 路全量 I420 350 项字节比 QOY3 大 **+53.41%**（1,253,995,455 B vs 817,404,139 B，91/350 项胜、259 项负），`bear_i420` 大 **+20.64%**；速度短筛在 `i420_strat` 上仅 **0.514×/0.510×** QOY3（编/解），在 `yuva_strat` 上 **0.828×/0.901×** QOY4。YUVA420P 的 `yuva_strat` 虽以 **−4.72%** 总量略胜 QOY4（16/32 项胜），但数值上远落后于 exp19 块核（4:2:0 原生核），且逐项胜负与速度均不达标。**不应把接口适配作为击败 QOY3/QOY4 的 4:2:0 方案；若必须击败 QOY3/QOY4，应保留独立的 4:2:0 扩展核（块/采样单元编码），或把单核适用域明确收缩到 4:4:4。**

## 1. 实现说明

### 1.1 像素核 Trait：`qoi_plus_yuv.h`（413 计行）

基于 `exp19_rgb/qoi_plus.h` 复制后加入编译期 `QP_YUV` 两态：

- `QP_YUV=0`：保留 exp19 RGB/RGBA 分支（本轮未重复做 RGB 全量字节回归，仅保留原分支）；
- `QP_YUV=1`：YUV444/YUVA444 逻辑像素（字节序 `Y,U,V,A`）。
  - 关闭 RGB 绿相对变换；`DIFF` 保留逐通道 `Δ∈[-1,2]`；`LUMA` 改为 `Y:6b, U:4b, V:4b`；`WIDE_LUMA` 改为 `7/6/6`；`LUMA_A` 改为 `Y:4b, U:3b, V:3b` + alpha；
  - 初始像素/默认 alpha 改为 `(Y,U,V,A)=(0,128,128,255)`，即 `0xFF808000`；
  - 容器头 12 B 中第 3 字节（reserved）置 1 表示 YUV 模式，解码端校验模式与通道数；本实验不将此头作为规范提案；
  - 支持 `ch=3`（YUV444，无 alpha）与 `ch=4`（YUVA444）；A 路 I420 使用 `ch=3`，YUVA420P 使用 `ch=4`，故 I420/YUVA 两模式头自然区分并拒绝错误模式解码。
- RGB 默认构建与 YUV 构建均由 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译通过。

### 1.2 A 路接口适配：`qoi_420_iface.h`（130 计行）

- `qoi420_encode(raw,w,h,yuva,out,cap)`：把 I420/YUVA420P 最近邻上采样为 4:4:4 逻辑像素流（每 2×2 复制同 U/V；I420 无 alpha 为 3 通道，YUVA 为 4 通道），送入 YUV-trait 像素核；内部一次 `malloc` 临时 4:4:4 缓冲，调用结束释放。
- `qoi420_decode(in,in_size,w,h,yuva,out,cap)`：调用像素核解码出 4:4:4 流；校验流头通道/模式/宽高；从每个 2×2 组左上角取回色度样本，Y（与 YUVA 的 A）逐像素取回；返回原始 raw 布局字节。
- 无损条件：上采样复制使每个 2×2 组内色度相同，解码按原采样网格取回；合成测试中额外检查解码后 4:4:4 色度在每个 2×2 组内恒定，再比对 raw 逐字节一致。
- 内存/布局参数都在调用内（分配、上/下采样、核心编解码），与 QOY `qoy_e2e`（布局转换在调用内）在 perf14 public 模式下对比。

### 1.3 B 路（选做）：`qoi_420_pack.h`（107 计行，仅 I420）

每个 2×2 组打包为两个 4 字节逻辑像素：`P0=(Y00,Y01,Y10,255)`，`P1=(Y11,U,V,255)`；常量 alpha 字节避免触发 alpha 分支；复用同一个 `QP_YUV=1` 4 通道核，核心代码零修改。该表示**不再是 4:4:4 颜色像素**：通道混装了空间 Y 样本与 U/V 色度；每个 2×2 组产生 8 个逻辑字节（原始 I420 仅 6 字节），且需要在核内按组重新解释通道。实测字节见 §4.2。YUVA 的 B 路未实现（需每 2×2 组额外 alpha 打包，语义与开销更差），仅以 I420 实测评估其字节地板。

### 1.4 文件 SHA-256（源码与构建产物见 `results/logs/build_sha256.txt`）

| 文件 | SHA-256 |
|---|---|
| `qoi_plus_yuv.h` | `1e4310815dc3fb3733eb90b8561eb0dc2b7ae987c3f71cdc31417bb0803ccd3e` |
| `qoi_420_iface.h` | `8e5507db14d75b396791c2dc7c603a45909fc061d56e377d1565c49848923454` |
| `exp20_plugin.c` | `a24c0cdf0a83ab09f80237b32291107c76b53b38c431a4ffc5e7502bd5fdee63` |
| `qoi_420_pack.h` | `4671e9e56240be8878586a4dba18e1162cd6b3162e5b92c984480296bd6950c5` |
| `exp20_pack_plugin.c` | `52b0dfb869b1151b4d1db00a5d0b7f08d23e6736d22aebedcd79dbf4c7b9a054` |
| `tests_exp20.c` | `6ecf03a58f6b81094cccfcb2b4722eef0418d12228ab43d0d17daa370e29a8c1` |
| `tests_exp20_pack.c` | `ef44c18f9ff83273480534f7d494ec4dafde028796af2aa6c718d351242eb388` |

## 2. 行数（`tools18/count_lines18.py`，全部 7/7 PASS）

| 文件 | physical | counted | semicolons | bytes | >120 行 | 硬检 |
|---|---:|---:|---:|---:|---:|---|
| `qoi_plus_yuv.h`（像素核，含 RGB/YUV trait 两态） | 440 | **413** | **231** | **17,132** | 2 | PASS 7/7 |
| `qoi_420_iface.h`（A 路适配器） | 140 | **130** | **103** | **5,509** | 0 | PASS 7/7 |
| **A：核心+适配器合计** | 580 | **543** | **334** | **22,641** | 2 | PASS |
| `exp20_plugin.c`（perf14 插件，bench glue） | 73 | 72 | 58 | 2,849 | 0 | PASS 7/7 |
| **A：含插件合计** | 653 | **615** | **392** | **25,490** | 2 | PASS |
| `qoi_420_pack.h`（B 路 I420 打包） | 120 | 107 | 83 | 4,799 | 0 | PASS 7/7 |
| `exp20_pack_plugin.c`（B 路插件） | 68 | 66 | 55 | 2,659 | 0 | PASS 7/7 |

对照：

- exp19 RGB 像素核（`exp19_rgb/qoi_plus.h`）366 counted / 216 分号 / 15,282 B；本 YUV trait 两态核 413 / 231 / 17,132 B，**Trait 增量 +47 counted / +15 分号 / +1,850 B**。
- exp19 YUV 块核 + API：1,483 counted / 992 分号 / 57,955 B（其中 core 1,357 / 906 / 52,780 B），远超 800 行；本实验 A 路线形状（核心+适配器+插件）仅 615 counted，**说明 800 行不是 A 路的障碍，压缩率/速度才是**。
- 明细：`results/line_count_*.txt`。

## 3. 正确性

- **严格 C99 x86-64**：gcc 16.2.1，`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 `tests_exp20.c`、`tests_exp20_pack.c` 与两个插件均 0 告警；`results/logs/build.log`。
- **合成测试（O2，`results/tests_o2.txt`）**：A 路 **checks=2354, failures=0**；B 路 **checks=336, failures=0**。覆盖维度含 1×1、1×7、7×1、2×2、2×5、5×2、3×3、5×3、17×9、31×17、63×5 等奇偶组合，以及随机/常量/渐变/双值图案；含错误流头、截断、错误容量、错误宽高、错误 alpha 模式、空指针、零宽高等负向检查。
- **ASan+UBSan**：A **2354/0**（`results/tests_san.txt`）、B **336/0**（`results/tests_pack_san.txt`），`-fsanitize=address,undefined -fno-sanitize-recover=all`。
- **真实数据 ASan/UBSan 抽样**（`check.sh`，`results/real_san.txt`）：I420 7 项（含 strat、bear、full320 的 3840×2160 等）+ YUVA 4 项，共 **11 项全部 `OK`**（raw 逐字节回环 + 解码 444 色度恒定检查在合成中覆盖）。
- **真实 manifest O2 全量回环**（perf14 driver，`--modes public`，所有 5 个 YUV manifest）：
  - A 路：`i420_strat` 25、`bear_i420` 1、`new4_i420` 4、`i420_full320` 320、`yuva_strat` 32，共 **382 项 failures=0**，全部 `own_public_ok=1`；
  - B 路：I420 4 个 manifest 共 **350 项 failures=0**；
  - 逐 manifest 的 driver 日志已复制到 `results/logs/verify_*.log` / `verify_pack_*.log`，逐项结果见 `results/verify/*.json`、`results/verify_pack/*.json`。
- 注意：解码端对 I420 用 3 通道流、YUVA 用 4 通道流，流头第 3 字节固定为 1，因此错误 alpha 模式会因通道数不匹配被拒绝。A 路的 444 解码流在 2×2 组内色度恒定由合成测试逐点验证。

## 4. 字节结果（perf14 public 编码流字节，同一 driver 同批测量）

所有 `exp20` 值包含 12 B 头；QOY 值为 `qoy_e2e` 插件的完整流（包含其头与布局转换，转换在调用内）；exp19 值为本机重测的 `exp19yuv` 插件流。`bpp = 8 × bytes / (w×h)`，`B/px = bytes/(w×h)`。

### 4.1 A 路（最近邻 4:4:4 上采样）

| manifest | items | raw B | exp20 字节 | exp20 bpp | vs QOY 字节差 | vs QOY % | 胜/平/负 vs QOY | QOY 字节 (bpp) | exp19 字节 (vs QOY %) | exp19 胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---|---:|---|---|
| `i420_strat` | 25 | 95,595,682 | 50,467,764 | 6.3354 | +16,718,567 | **+49.54%** | 7/0/18 | 33,749,197 (4.2366) | 28,747,082 (−14.82%) | 25/0/0 |
| `bear_i420` | 1 | 3,145,728 | 205,669 | 0.7846 | +35,189 | **+20.64%** | 0/0/1 | 170,480 (0.6503) | 169,002 (−0.87%) | 1/0/0 |
| `new4_i420` | 4 | 1,771,814 | 969,962 | 6.5700 | +325,759 | **+50.57%** | 0/0/4 | 644,203 (4.3635) | 536,744 (−16.68%) | 4/0/0 |
| `i420_full320` | 320 | 2,078,679,780 | 1,202,352,060 | 6.9412 | +419,511,801 | **+53.59%** | 84/0/236 | 782,840,259 (4.5193) | 657,297,114 (−16.04%) | 320/0/0 |
| **I420 合计** | **350** | 2,179,193,004 | **1,253,995,455** | **6.9054** | **+436,591,316** | **+53.41%** | **91/0/259** | 817,404,139 (4.5012) | 686,749,942 (−15.98%) | **350/0/0** |
| `yuva_strat` | 32 | 52,126,010 | 5,310,164 | 2.0374 | −263,025 | **−4.72%** | 16/0/16 | 5,573,189 (2.1384) | 3,697,133 (−33.66%) | 28/0/4 |

关键点：

- I420 上 A 路实际速率为 **0.792 B/px（i420_strat）/ 0.863 B/px（I420 合计）/ 0.868 B/px（full320）**，低于设计预测的下界（设计预估 1.05–1.35 B/px、+85%～+140%）；但相对 QOY3 仍为 **+53.41%**（350 项），且 350 项中仅 91 项胜、259 项负。结论方向不变，设计对绝对字节的估计偏保守。
- `bear_i420` 仅 +20.64%（A 路 205,669 B vs QOY 170,480 B），仍未达到「bear 胜 QOY3」验收；exp19 块核为 169,002 B（−0.87%）。
- YUVA420P 在 `yuva_strat` 上 A 路总量 **−4.72%** 胜 QOY4，但 16/32 项胜、16 项负，不是逐项胜；相对 exp19 块核（3,697,133 B）仍大 **+43.63%**（A 5,310,164 B）。
- **A 路 vs exp19 块核**：I420 350 项 **1,253,995,455 vs 686,749,942 B，A 大 +82.60%**；`yuva_strat` A 大 +43.63%。放弃 4:2:0 原生块核的字节代价为 I420 +82.6%、YUVA strat +43.6%；逐项胜率由 exp19 的 350/350、28/32 降至 91/350、16/32。
- 逐项明细：`results/bytes_per_item.csv`（A）、`results/bytes_pack_per_item.csv`（B）；汇总：`results/bytes_summary.json`、`results/bytes_pack_summary.json`。

### 4.2 B 路（2×2 打包 I420，可选）

| manifest | items | raw B | pack 字节 | pack bpp | vs QOY3 % | 胜/平/负 vs QOY3 | QOY3 字节 (bpp) |
|---|---:|---:|---:|---:|---:|---|---:|
| `i420_strat` | 25 | 95,595,682 | 60,834,014 | 7.6367 | +80.25% | — | 33,749,197 (4.2366) |
| `bear_i420` | 1 | 3,145,728 | 178,283 | 0.6801 | +4.58% | — | 170,480 (0.6503) |
| `new4_i420` | 4 | 1,771,814 | 1,125,429 | 7.6231 | +74.70% | — | 644,203 (4.3635) |
| `i420_full320` | 320 | 2,078,679,780 | 1,456,853,867 | 8.4104 | +86.10% | — | 782,840,259 (4.5193) |
| **I420 合计** | **350** | 2,179,193,004 | **1,518,991,593** | **8.3647** | **+85.83%** | **20/0/330** | 817,404,139 (4.5012) |

- B 路比 A 路字节更差：I420 350 项 B 比 A 多 21.13%（1,518,991,593 vs 1,253,995,455 B），只赢 20/350 项；相对 QOY3 大 +85.83%。
- 原因是每组 8 个逻辑字节（含 2 个常量 255 填充）对应 6 个原始 I420 字节，且 4 通道逐像素核用 `DIFF`/`LUMA` 处理混装的空间样本与色度，无法实现块核的 1..8 bit 变宽/半块固定宽度/稀疏语法。
- 即使 B 路速度更好（见 §5.2），其字节代价已超过 A 路，且**已经不再满足「核心仅处理 4:4:4 `uint8_t[4]` 像素」**：通道混合空间/色度语义，属于自定义组布局，需要额外的组语法与语义约束；若继续把块级采样单元纳入核心，就回到 exp19_yuv 的块核路线（1,483 counted，超 800 行）。

## 5. 性能短筛（**非最终**；CPU9、public API、3×80 ms、20 ms warmup、seed 1607、`--hw-counters`）

环境：i9-9900K（WSL2，Linux 6.18.58.1），gcc 16.2.1，`-O2` 标量、无 `-march=native`；`results/environment.json`、`results/time_runs.json`。所有样本 `hw_ok=1`、CPU9；loadavg 约 0.77–1.03。共享机非静默窗口，**短筛不可作最终验收**。MB/s 按原始 I420/YUVA raw 字节口径；A 路的上/下采样与核心编解码均在调用内，QOY 的布局转换也在调用内，口径一致。

### 5.1 A 路 vs QOY3/QOY4 e2e vs exp19 块核

| manifest | label | op | MB/s | instr/B | cycles/B | 配对 vs QOY | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| `i420_strat` | exp20qoi444 | encode | 199.07 | 36.50 | 19.92 | **0.514×** | **0.444×** |
| `i420_strat` | exp20qoi444 | decode | 268.48 | 26.77 | 14.90 | **0.510×** | **0.339×** |
| `i420_strat` | exp19yuv（块核参照） | encode | 448.35 | 18.23 | 9.08 | 1.163× | — |
| `i420_strat` | exp19yuv（块核参照） | decode | 792.16 | 10.78 | 5.25 | 1.515× | — |
| `i420_strat` | qoy_e2e | encode | 388.41 | 19.33 | 10.40 | 1× | 0.860× |
| `i420_strat` | qoy_e2e | decode | 538.42 | 17.00 | 7.74 | 1× | 0.660× |
| `bear_i420` | exp20qoi444 | encode | 489.58 | 17.33 | 8.22 | **0.695×** | 0.377× |
| `bear_i420` | exp20qoi444 | decode | 861.43 | 8.81 | 4.42 | **1.215×** | 0.394× |
| `bear_i420` | exp19yuv | encode | 1298.02 | 6.13 | 2.99 | 1.885× | — |
| `bear_i420` | exp19yuv | decode | 2132.37 | 3.60 | 1.87 | 3.110× | — |
| `bear_i420` | qoy_e2e | encode | 701.71 | 14.68 | 5.55 | 1× | 0.530× |
| `bear_i420` | qoy_e2e | decode | 692.74 | 11.46 | 5.50 | 1× | 0.322× |
| `yuva_strat` | exp20qoi444 | encode | 610.17 | 10.26 | 6.16 | **0.828×** | 0.620× |
| `yuva_strat` | exp20qoi444 | decode | 709.02 | 8.58 | 5.52 | **0.901×** | 0.435× |
| `yuva_strat` | exp19yuv | encode | 1007.85 | 8.31 | 4.14 | 1.327× | — |
| `yuva_strat` | exp19yuv | decode | 1599.10 | 4.49 | 2.42 | 1.974× | — |
| `yuva_strat` | qoy_e2e | encode | 736.81 | 12.25 | 5.28 | 1× | 0.754× |
| `yuva_strat` | qoy_e2e | decode | 809.98 | 9.50 | 4.93 | 1× | 0.507× |

（`bear_i420` 只有 1 项、raw 3 MB，短筛抖动大，仅作参考；`i420_strat`/`yuva_strat` 为主要速度证据。exp19 的 `1.163×/1.515×` 与本轮报告 exp19 的 `1.118×/1.476×` 差异为共享机短筛噪声。）

- A 路在 I420 上编码/解码分别只到 QOY3 的 **0.514×/0.510×**，指令开销 **36.50/26.77 instr/B**（约 QOY 的 1.89×/1.57×）；比 exp19 块核慢 **2.25×（编）/2.95×（解）**。
- A 路在 YUVA 上为 QOY4 的 **0.828×/0.901×**；比 exp19 块核慢 **1.61×（编）/2.31×（解）**。
- 直接违背设计验收「I420 编/解 ≥1.0× QOY3」；仅 `bear_i420` 解码因单项小数据与 QOY 在该项的转换开销而显示 1.215×，不足以改变结论。

### 5.2 B 路短筛（`i420_strat`，单独一轮；非最终）

| label | op | MB/s | instr/B | cycles/B | 配对 vs QOY3 |
|---|---|---|---:|---:|---:|---:|
| exp20pack2x2 | encode | 421.49 | 24.67 | 10.02 | 1.035× |
| exp20pack2x2 | decode | 474.77 | 16.96 | 8.58 | 0.897× |
| qoy_e2e | encode | 410.07 | 19.33 | 10.19 | 1× |
| qoy_e2e | decode | 511.46 | 17.00 | 8.07 | 1× |

B 路速度接近/略超 QOY3，但字节（+85.83%）比 A 更差；这体现「打包可换速度、却换不回压缩率」：真正缺少的是块核的变宽/半块/稀疏语法，而非布局转换本身。

## 6. 验收判定与最终结论

设计 §5 的验收条件（仅当某无损适配同时满足 I420 总字节 < QOY3、bear_i420 胜、编/解 ≥1.0× QOY3、增量 ≤150 行才可行）：

| 条件 | A 路实测 | 判定 |
|---|---|---|
| I420 总字节 < QOY3 | 350 项 +53.41%（91/350 胜；full320 +53.59%） | **FAIL** |
| `bear_i420` 胜 QOY3 | 205,669 vs 170,480（+20.64%） | **FAIL** |
| 编/解 ≥1.0× QOY3 | i420_strat 0.514×/0.510×；yuva 0.828×/0.901×；仅 bear 解码 1.215× | **FAIL** |
| 增量 ≤150 行 | 适配器 130 counted（核心总 413，核心+适配器 543 ≤800） | PASS（但无用） |
| 回环 0 失败 | 合成 2354/0、真实 382 项 0、ASan/UBSan 0 | PASS |

**明确回答任务结论问题**：

1. **能否在保持 ≤800 行 / 4:4:4 逐像素单核的前提下，用接口适配让 4:2:0 压缩率超过 QOY3/QOY4？——I420 不能。** A 路 I420 350 项比 QOY3 大 53.41%，胜率仅 91/350，`bear_i420` 负 20.64%；B 路比 QOY3 大 85.83%，胜率 20/350。YUVA 的 `yuva_strat` 上 A 路总量以 −4.72% 略胜 QOY4，但逐项 16/32 负、速度 0.828×/0.901×；且远落后 exp19 块核（字节 +43.63%、胜率 28/32 vs 16/32）。因此不能把「4:2:0 超过 QOY3/QOY4」建立在该统一像素核+接口适配路径上。
2. **放弃 4:2:0 原生块核的代价**（相对 exp19_yuv 块核）：I420 350 项字节 **+82.60%**（1,253,995,455 vs 686,749,942 B），逐项胜率 **350/350 → 91/350**，短筛 `i420_strat` 编/解速度 **0.444×/0.339×** exp19（即块核约 2.25×/2.95× 快）；YUVA `yuva_strat` 字节 **+43.63%**、逐项 **28/32 → 16/32**、速度 **0.620×/0.435×** exp19。
3. **是否应作为独立扩展核？——是。** 如果 4:2:0 必须击败 QOY3/QOY4，应保留独立的 4:2:0 扩展核（或按既有选项 A 的块/采样单元核心），而不是在 4:4:4 像素核外叠加最近邻上采样或 2×2 打包。4:4:4 统一像素核 + Trait 仍可作为 RGB/RGBA/YUV444/YUVA444 的统一主核（行数 413 counted，加适配/插件 615 counted 仍有 ≤800 余量），但必须明确它**不覆盖 4:2:0 压缩制胜目标**；若坚持单核 ≤800，则只能接受 4:2:0 走独立的、行数超预算的扩展核，或收缩单核适用域为 4:4:4。

补充：设计 §2 预言的「字节对齐逐像素核 ≥1 B/px 地板」在本实验中的实测 A 路 I420 为 0.792–0.868 B/px（strat 0.792、合计 0.863、full320 0.868），低于其 1.05–1.35 预测（因为 QOI-Plus 的 1 B DIFF/2 B LUMA/3 B WIDE 组合和重复色度仍能摊薄一部分），但相对 QOY3 0.563 B/px 仍高 53%；B 路实测 1.046–1.051 B/px（合计 1.0456、full320 1.0513），仍高 86%，且高于设计 0.75–0.95 B/px 的打包预估。这以实测替代了设计中的估算，方向与结论一致。

## 7. 复现命令与结果索引

在 worktree 根目录 WSL 中：

```bash
bash research/qoi-next/exp20_sampling/build.sh                        # 严格编译 + 行数 + O2/ASan/UBSan 合成 + 插件
bash research/qoi-next/exp20_sampling/check.sh                        # 真实 manifest ASan/UBSan 抽样（11 项）
python3 -B research/qoi-next/exp20_sampling/bench.py verify i420_strat bear_i420 new4_i420 i420_full320 yuva_strat
python3 -B research/qoi-next/exp20_sampling/bench.py time i420_strat bear_i420 yuva_strat   # CPU9 非最终短筛
python3 -B research/qoi-next/exp20_sampling/bench_pack.py verify i420_strat bear_i420 new4_i420 i420_full320
python3 -B research/qoi-next/exp20_sampling/bench_pack.py time       # B 路 i420_strat 短筛（非最终）
```

- 源码：`qoi_plus_yuv.h`、`qoi_420_iface.h`、`qoi_420_pack.h`、`exp20_plugin.c`、`exp20_pack_plugin.c`、`tests_exp20.c`、`tests_exp20_pack.c`、`real_check_exp20.c`、`build.sh`、`check.sh`、`bench.py`、`bench_pack.py`。
- 结果：`results/line_count_*.txt`、`tests_*.txt`、`real_san.txt`、`bytes_summary.json`、`bytes_per_item.csv`、`bytes_pack_summary.json`、`bytes_pack_per_item.csv`、`timing.json`、`timing.csv`、`timing_pack.json`、`timing_pack.csv`、`time_runs.json`、`environment.json`、`verify/*.json`、`verify_pack/*.json`、`logs/build.log`、`logs/build_sha256.txt`、`logs/verify_*.log`、`logs/verify_pack_*.log`。
- ignored 构建/原始驱动输出：`bin/qoi-next-research/build-exp20-sampling/`（`perf_driver`、插件 `.so`、`run_verify/`、`run_time/`、`run_pack_verify/`、`run_pack_time/`）。

局限：短筛非最终（共享机 loadavg≈0.8–1.0、CPU9、3×80 ms、无 95% CI）；A 路使用 3 通道 I420 / 4 通道 YUVA 的实验流头，第 3 字节模式位不是正式规范；B 路仅测 I420 字节与速度，未实现 YUVA B；未重复 RGB 全量回归；未做 SIMD/多线程。