# QOI-Plus（exp19_rgb）实验报告：RUN 除法消除 / 解码指针化 / SWAR 差分打包

> **EXPERIMENTAL_OVER_BUDGET**：本副本为第 19 轮 Track 1 隔离实验（`exp19_rgb` 单轨 366 计行）；若与 Track 2 合入统一头将超过 800 正常行硬约束。本轮不集成、不写规范、不跑正式静默 gate，所有计时均为**非最终短筛**，仅作用户 A/B/C/D 裁决证据。

范围：仅写入 `research/qoi-next/exp19_rgb/` 与 ignored 的 `bin/qoi-next-research/build-exp19-rgb/`；未修改其他目录，未执行 git add/commit/stage；`exp18_rgb` 原样未动（SHA 见 §1）；未启动正式静默窗口。

## 1. 源码 SHA 与行数口径

| 文件 | SHA-256 |
|---|---|
| exp19 `qoi_plus.h` | `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c` |
| exp19 `qoi_plus_plugin.c`（与 exp18 相同） | `05d7290523225de2d631b66c51e7f6dfa3477646a95c446cae49b2800c8e6c2c` |
| exp19 `tests/tests_qoi_plus.c`（与 exp18 相同） | `7260205fd3501cfee411ef98e2c7a3435abe4643bbbcb7a3d89685c77e57cc4b` |
| exp19 `build.sh` | `460feb15da1d5ec0c77ddcd550dc792d8c53d8f0e2adf3838a9572ed2408412f` |
| exp19 `bench.py` | `94ec22474f37c300020932a63258a54958cf3d17b23e5b78baefd2eb7f80ef23` |
| exp19 `byte_compare.py` | `6928686229c9e26aabf60114ff123875e34e1a60d18aae5b3d9c08e4cbfe7fd2` |
| exp19 `count_lines.py`（tools18 包装） | `52355704319919c0391d2a3a92de474a3b9b8d16c2a66ef4d8d49135e02d1b9c` |
| exp18 `qoi_plus.h`（未动基线） | `4fcc12aac93ef1bbf953484602bbbac72970e70026def4081e1eb35dc329dfc9` |

权威审计（lead 的 `research/qoi-next/tools18/count_lines18.py`，日志 `results/logs/count_lines.txt`）：

- physical 390 / **counted 366** / bytes **15282** / semicolons **216**；
- line width max **126**，>120 共 **2** 行（L10 API 声明、L170 UP_RUN 扫描条件），>140 **0**；
- comma-chain statements **0**，2+ semicolon 语句行 **0**，3+ **0**（无压行/逗号串行）；
- 静态硬检 **PASS 7/7**。
- 相比 exp18（339 计行）**+27 计行**：来自 `WIDE_LUMA`/`LUMA_A` 分支拆分、`QOI_PLUS_DIFF_G` 隔离条件编译、SWAR 差分打包解码与 RUN 快加分支。未压行凑数；行数软目标（若按 exp18 口径 ≤200）仍未达，且与 pre-round 预计 ~339 略有偏差，如实记录。

### 本轮实现内容（主变体 `QOI_PLUS_DIFF_G=0` 零语法/零字节变化）

- **RUN 消除 64 位除法**：编码/解码 RUN 末列更新由 `pos % w` / `pos / w` 改为行内快加 `x += n; if (x >= w) { if (x < 2u*w) x -= w; else x %= w; }`（`w ≤ 400M` 无 32 位溢出；`w=1` 跨行 RUN 正确）；删除循环内 `y` 维护，改用 `pos >= width` / `dp < row1`（`row1 = dst + stride`）判首行。
- **解码字节指针化**：维护 `dp`、`dend`、`last_px = dend - ch`、`stride = (size_t)w * ch` 与输入 `sp`/`send`；上行预测直接 `qp_get32(dp - stride)`（`w≥1` 保证在界内；AVG 下 alpha 位被 SWAR 掩码丢弃，RGB 不再做多余 alpha 归一化）；`qp_store` 末像素用 `dp == last_px`，RGB 末像素仍走 3B 写；RUN 用 `n * ch > (size_t)(dend - dp)` 判越界；UP_RUN 末尾仅 `if (dp < dend) prev = qp_load(dp - ch, ch)`，避免 RGB 末像素 `dp+4` 越界读。
- **拆分 `WIDE_LUMA`/`LUMA_A`**：`b0 < 0xF8` 与 `else if (b0 < 0xFC)` 分离，`ch==3` 专化版把 `LUMA_A`/`OP_A`/`FF` 的 alpha 分支编译期消除。
- **无跨字节进位 SWAR 加**：`qp_pack_add(a,b) = ((a & 0x7F7F7F) + (b & 0x7F7F7F)) ^ ((a ^ b) & 0x808080)`；解码端直接把 DIFF/LUMA/WIDE_LUMA/LUMA_A 字段按原始位打包成字节差分（不逐通道符号化再重组），再减通道偏置（如 DIFF `(raw + 0x7F7F7F) ^ 0x808080`、LUMA `(raw + 0x586058) ^ 0x808080`、WIDE `qp_pack_add(raw, 0xA0C0A0)`、LUMA_A `(raw + 0x747874) ^ 0x808080`），与 `qp_pred` 并行计算后合并，缩短 `prev` 依赖链。
- **DIFF_G 消融严格隔离**：`#ifndef QOI_PLUS_DIFF_G` 默认 `0`；仅 `QOI_PLUS_DIFF_G=1` 时编码端提前算 `dgr/dgb` 供 DIFF_G/LUMA/WIDE_LUMA 复用，主变体保持 exp18 的 `dgr/dgb` 就地计算位置（不混入主变体）。DIFF_G 码流格式不兼容主变体，仅由 `qoi_plus_diffg.so` 独立构建/测量。

## 2. 正确性与字节等价

- **严格 C99**：x86-64 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警（主变体、`-DQOI_PLUS_DIFF_G=1`、Edge 变体、全部插件）；aarch64 `aarch64-linux-gnu-gcc`（GCC 16.2.0）同选项零告警（主变体与 DIFF_G=1 TU，仅交叉编译，未跑 QEMU）。日志 `results/logs/build.log`、`aarch64.log`。
- **O2 单测**（与 exp18 相同的完整合成/负向/spec 测试，未放宽）：AVG `checks=84578, failures=0`；AVG-Edge `checks=83636, failures=0`。
- **ASan/UBSan**（`-fsanitize=address,undefined -fno-sanitize-recover=all`）：AVG 与 Edge 均 0 失败（`results/logs/tests_san*.log`）。
- **全集回环**（perf14 `perf_driver`，6 manifest = 256 项：RGB 71 + RGBA 185，public+prealloc，`--cross-decoder qoi_plus18 --cross-labels qoi_plus`）：**failures=0，cross_failures=0**；`qoi_plus` 流可被 exp18 解码器跨解码（256/256 OK）。`results/verify_runs.json`、`bytes_summary.json`。
- **主变体逐字节等于 exp18**：`byte_compare.py` 对 256 项用独立 ctypes 插件编码后逐字节比较（同时 fresh 编译 exp18 参考插件）：**diffs=0**；RGB 总字节 457,278,833、RGBA 总字节 46,838,841，合计 504,117,674 B 两侧完全一致，逐项 SHA-256 相同（`results/byte_equal.json`、`logs/byte_compare.log`）。

压缩率（主变体，与 exp18 完全相同）：RGB −10.803%（71/71 胜 QOI）、RGBA −25.761%（184/185，`r10a50` +72 B）、Bear −14.357%。

## 3. DIFF_G 消融（仅消融，未混入主变体）

DIFF_G=1 将 1B DIFF 语义改为绿通道相关差分（`dg∈[-1,2]`，`dr-dg`、`db-dg∈[-2,1]`）；LUMA/WIDE_LUMA 不变。256 项逐字节统计（对 exp18/主变体）：

| 组 | items | exp18/主变体 bytes | DIFF_G bytes | 差值 | 相对 | 逐项 胜/平/负（对主变体） |
|---|---:|---:|---:|---:|---:|---|
| RGB | 71 | 457,278,833 | 456,047,943 | −1,230,890 | **−0.269%** | 53/1/17 |
| RGBA | 185 | 46,838,841 | 46,771,354 | −67,487 | **−0.144%** | 103/60/22 |
| 合计 | 256 | 504,117,674 | 502,819,297 | −1,298,377 | **−0.258%** | 156/61/39 |

- RGB 仅省 0.269%，**未达“多省 ≥1%”**；`r10a50` 由 21,740 B → 21,542 B（−198 B），相对 QOI 21,668 B 从 +72 B 翻正为 **−126 B**，RGBA 对 QOI 逐项变为 **185/185**（RGB 68/71，3 项变差）。
- 指令数（同台 3×80ms，public）：DIFF_G vs 主变体 instr/B = RGB 编 16.68 vs 16.68、解 11.00 vs 10.87；RGBA 编 4.18 vs 4.15、解 2.70 vs 2.67 —— **无指令收益**。
- 结论：DIFF_G 需改格式/规范且仅换 −0.26% 总量，**不采纳**，主变体保持零字节变化。

## 4. 性能短筛（非最终；CPU11、public、3 轮×80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；`perf_event_open` 用户态 instructions/cycles；全部 **hw_ok=1、CPU 11**；`other_driver=""`。主测窗口 loadavg **1.39/1.60/1.08 → 1.39/1.60/1.08**（`results/environment.json`）；仍有同机其他会话的编译/测试负载，但无 `perf_driver` 并行。此前一次 3×80ms 运行与 Track 2（exp19-yuv）在 CPU9 的 perf_driver 同机并发（loadavg≈1.9），已弃用并重测。**全部为非静默短筛，不构成最终验收证据。**

### 4.1 标准短筛：3×80 ms（主表，`results/timing.json|csv`）

| manifest | label | op | MB/s | instr/B | cycles/B | 配对 vs qoi_c | 配对 vs exp18 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 379.13 | 18.31 | 9.90 | — | — |
| rgb_strat | qoi_c | decode | 541.55 | 12.77 | 7.45 | — | — |
| rgb_strat | qoi_plus18（exp18 基线） | encode | 398.82 | 17.45 | 9.73 | 1.141 | — |
| rgb_strat | qoi_plus18（exp18 基线） | decode | 500.72 | 11.80 | 7.86 | 0.925 | — |
| rgb_strat | **qoi_plus（exp19 主变体）** | encode | 419.14 | **16.68** | 9.21 | **1.106** | **1.000** |
| rgb_strat | **qoi_plus（exp19 主变体）** | decode | 643.61 | **10.87** | 6.23 | **1.181** | **1.278** |
| rgba_strat | qoi_c | encode | 1046.63 | 9.48 | 4.08 | — | — |
| rgba_strat | qoi_c | decode | 1560.43 | 5.29 | 2.54 | — | — |
| rgba_strat | qoi_plus18（exp18 基线） | encode | 1718.74 | 4.30 | 2.31 | 1.663 | — |
| rgba_strat | qoi_plus18（exp18 基线） | decode | 1984.85 | 2.93 | 2.03 | 1.274 | — |
| rgba_strat | **qoi_plus（exp19 主变体）** | encode | 1692.75 | **4.15** | 2.35 | **1.721** | **1.010** |
| rgba_strat | **qoi_plus（exp19 主变体）** | decode | 2322.57 | **2.67** | 1.77 | **1.472** | **1.175** |

### 4.2 补充降噪短筛：5×120 ms（`results/time5.json|csv`，仍非最终）

| manifest | label | op | MB/s | instr/B | cycles/B | 配对 vs qoi_c | 配对 vs exp18 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_plus | encode | 428.28 | 16.68 | 9.12 | 1.076 | 1.024 |
| rgb_strat | qoi_plus | decode | 651.80 | 10.87 | 6.19 | 1.201 | 1.237 |
| rgba_strat | qoi_plus | encode | 1883.35 | 4.15 | 2.16 | 1.869 | 1.023 |
| rgba_strat | qoi_plus | decode | 2363.03 | 2.67 | 1.74 | 1.484 | 1.212 |

### 4.3 目标核对（如实）

- **RGB 解码 ≥1.05× QOI 且 instr/B ≤11.2：达标**。3×80ms 配对 **1.181×**、5×120ms **1.201×**；instr/B 由 11.80 → **10.87**（−7.9%）；cycles/B 由 7.86 → **6.23**（QOI 7.45）；配对 vs exp18 **1.278×**（3×80）/ **1.237×**（5×120）。
- **RGB 编码不退化：达标**。instr/B 17.45 → **16.68**；配对 vs exp18 **1.000×**（3×80）/ **1.024×**（5×120）；配对 vs qoi_c 1.106× / 1.076×。
- **RGBA 解码不退化：达标**。instr/B 2.93 → **2.67**；配对 vs exp18 **1.175×** / **1.212×**；配对 vs qoi_c 1.472× / 1.484×。
- **RGBA 编码：相对 exp18 不退化**（instr/B 4.30 → **4.15**；配对 vs exp18 1.010× / 1.023×；5×120 配对 vs qoi_c **1.869×**）。但 3×80ms 本轮配对 vs qoi_c 为 **1.721×**（低于 exp18 历史报告的 1.810×），同轮 qoi_c 自身偏快（1046.63 MB/s）；同代码 5×120ms 回到 1.869×。此单项属短筛噪声/阈值边缘，**不应当作最终 95% CI 结论**，但明确记录：3×80 口径下未保持 ≥1.8×。
- 四操作指令数 **4/4 全降**（vs exp18：RGB 编 −4.4%、解 −7.9%；RGBA 编 −3.5%、解 −8.9%），且配对 MB/s 在两种口径下对 exp18 均 ≥1.00×。

## 5. 风险、限制与复现

1. **非最终短筛**：3×80ms 与 5×120ms 均非静默窗口、无 95% CI、受同机其他会话负载影响（loadavg≈1.4）；RGBA 编码配对值在 1.72–2.02× 间波动，最终 gate 需独占静默窗口复核。
2. **行数**：exp19_rgb 单轨 366 计行（exp18 339，+27），仍远超 200 软目标；若与 Track 2 合入统一头则超 800 硬约束（EXPERIMENTAL_OVER_BUDGET）。
3. **DIFF_G 未采纳**：仅 −0.258% 总字节且改格式；如未来要修 `r10a50` 需独立走规范/兼容/测试（DIFF_G 流与主变体不互操作）。
4. **测试边界同 exp18**：未做随机变异 fuzz、未做独立 Python 解码器、未跑 aarch64 QEMU（仅严格交叉编译）、未测 400M 像素极值真实分配。
5. **格式不变**：主变体与 exp18 完全同语法、同编码顺序、同预测器 AVG（`QOI_PLUS_EDGE=0`），码流逐字节相同，exp18 解码器可 100% 解码 exp19 主流。

**复现（WSL，工作树根目录）**

```sh
bash research/qoi-next/exp19_rgb/build.sh                              # 严格 C99/O2/ASan+UBSan/Edge/DIFF_G/aarch64/插件/driver
python3 -B research/qoi-next/exp19_rgb/byte_compare.py                 # 256 项 vs exp18 逐字节 + DIFF_G 字节
python3 -B research/qoi-next/exp19_rgb/bench.py verify                 # 6 manifest×4 插件全集回环 + exp18 交叉解码
python3 -B research/qoi-next/exp19_rgb/bench.py time                   # CPU11 3×80ms 短筛（非最终）
python3 -B research/qoi-next/exp19_rgb/time5.py                        # 补充 5×120ms 稳定性短筛
python3 -B research/qoi-next/exp19_rgb/count_lines.py research/qoi-next/exp19_rgb/qoi_plus.h
```

产物：`qoi_plus.h`、`qoi_plus_plugin.c`、`tests/tests_qoi_plus.c`、`build.sh`、`bench.py`、`byte_compare.py`、`time5.py`、`count_lines.py`、`results/{bytes_summary.json,csv,bytes_per_item.csv,byte_equal.json,timing.json,csv,time5.json,csv,ablation.json,csv,environment.json,verify_runs.json,time_runs.json}`、`results/logs/*`（含 build/tests/san/aarch64/bench/byte/count_lines 日志与 sha256 清单）。

## 6. 后续建议

1. **冻结 usage**：`exp19_rgb` 可作为“纯 C99 标量 RGB 解码 ≥1.05× QOI”的已复现短筛证据（指向 lead 裁决），集成时优先取用 `exp19_rgb/qoi_plus.h` 取代 `exp18_rgb`（语法/字节完全兼容，可直接替换）。
2. **RGBA 编码阈值**：在最终静默 gate 中重点复核 RGBA 编码 ≥1.8×；如需工程余量，可评估编码端保留 exp18 的 `dgr/dgb` 位置已做，剩余仅为短筛噪声，无代码退化证据。
3. **DIFF_G**：不采用；`r10a50` 的 +72 B 留作已知折中，若用户要求 256/256 严格胜再立项做格式增强。
4. **行数**：本轨 +27 计行用于可证明的指令消除；若集成 800 行预算仍紧，可先评估删去 `WIDE_LUMA`/合并解释分支的字节代价，但会破坏主变体与 exp18 的零字节等价，需重测。
