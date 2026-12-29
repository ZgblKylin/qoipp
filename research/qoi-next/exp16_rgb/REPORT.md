# exp16_rgb REPORT：EX16 RGB24/RGBA32 原型（16×1 宏组、字节对齐块、B1 局部调色板与条件 B2 SPARSE_INDEX）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/exp16_rgb/`（新目录）与 ignored `bin/qoi-next-research/build-exp16-rgb/`。**未修改** `qoi-next-plan.md`、`c99ref15`、`exp15`、`perf14`、`third_party`、`bin/data` 或任何其他 agent 目录；未 `git add/commit/stage`。
- 性质：EX16 私有实验码流，不是正式 QNC3/QNC2 候选；用于验证第 16 轮“16 样本字节对齐块 + 宏组头 + B1/B2”路线在 RGB/RGBA 上的正确性、压缩率与速度可行性。
- 读取依据：`qoi-next-plan.md` 顶部约束、`research/qoi-next/round16/agy/pre_round16_response.md`（§1/§3/§4/§5）、`exp15/REPORT.md`、`exp15/ex15.h`、`perf14/README.md` 与 `perf14/perf_driver.cpp` / `plugins` / `manifests`。

## 0 结论摘要

1. **压缩率目标达成（终稿变体 `ex16rgb_final`）**：RGB24 `rgb_full59` **59/59 逐流严格小于 QOI**（347,514,651 B vs 445,288,855 B，**−21.96%**）；RGBA32 `rgba_full148` **148/148 严格小于 QOI**（41,635,965 B vs 54,569,269 B，**−23.70%**）；`BearSheet`（`bear_rgba`）264,801 B vs 287,187 B（**−7.79%**）；`new4_rgba` 4/4 胜（1,416,604 vs 2,343,840，−39.56%）；`rgb_strat` 12/12、`rgba_strat` 32/32 均严格胜出。
2. **B1 单独不达标，B2 必要**：B1（固定/稀疏/escape 块 + LEFT/UP 零 run + 2/4 色局部调色板，无跨块字典）RGB 55/59、RGBA 91/148；按任务原型加 **B2-mask（2B 掩码 + QOI 风格字节短码）** 后 RGB 59/59（gate=0）/58/59（默认 gate），但 RGBA 仅 110/148（gate=0）/101/148（默认 gate）；再把 B2 扩展为 **字节对齐 SPARSE_INDEX 区域（B2R，QOI 风格逐像素流 + 区域内 LONG_RUN/COPY_UP）** 并补齐 cache 覆盖后，才达到 RGB 59/59 + RGBA 148/148 + Bear + new4 全部严格小于 QOI。
3. **正确性**：合成 22 尺寸 × 14 图样 × RGB/RGBA = **616 例** 回环与负向（逐前缀截断、尾随字节、随机单字节变异）通过；真实集 `rgb_full59` + `rgba_full148` + `bear_rgba` + `new4_rgba` = **212 项** O2 与 ASan/UBSan 0 失败（日志见 §2）。perf_driver `own_public_ok=1` 全部项目/label 通过，`failures=[]`。
4. **性能（短筛选，非最终验收）未达门槛，且是主要限制**：仅短筛选 CPU11、3 轮 × 100ms target、20ms warmup、seed 1691、`public` 整图 API、非静默窗口。RGB `rgb_strat`：QOI 编/解 **18.31 / 12.77 instr/B**；B1 **33.60 / 16.28**；终稿（B2R）**50.10 / 18.51**；B2-mask(gate=0) **56.23 / 15.82**。RGBA `rgba_strat`：QOI **9.48 / 5.29**；B1 **10.88 / 5.92**；终稿 **17.01 / 9.12**；B2-mask **12.77 / 5.69**。目标（RGB 编<16.5 解<12.0、RGBA 编<9.7 解<6.2，来自 gate15 全量 overall 锚点）只有 **B1 的 RGBA 解码 5.92 instr/B 达到 <6.2**；B1 RGBA 编码 10.88 差 12%，B1 RGB 编码 33.60（约 2.0×阈值）/解码 16.28 未达；字节完备的 B2R 终稿进一步抬高编/解指令数（尤其 RGB 编码 50.10 与 RGB 解码 18.51）。相对吞吐（MB/s，筛选）：B1 RGB 编 0.742× / 解 1.194× QOI，RGBA 编 0.918× / 解 0.953×；终稿 RGB 0.421× / 0.954×，RGBA 0.583× / 0.755×。
5. **RGB 编码差距（lead 重点）**：在 `rgb_strat` 上 QOI 编 18.31 instr/B（约 384 MB/s），B1 33.60 instr/B（0.742× MB/s），终稿 50.10 instr/B（0.421×）；目标 <16.5 instr/B。根因与下一步裁剪清单见 §7/§8，最直接的是：B2R 的逐组 QOI 构建+256B cache 拷贝+逐像素 hash（约 +17 instr/B）、B1 同时对 LEFT/UP 做残差+宽度估计（±1/2 编解码成本）、escape 估选、高开销 gather/transpose、以及未用乘法的 LEFT 前缀和。

## 1 码流与实现（[ex16_rgb.h](ex16_rgb.h)，1,475 物理行 / 约 1,239 counted 行*）

*counted 口径：非空非纯注释非预处理行；原型含所有实验模式与编译开关，未按 800 行预算收敛，合并进 c99ref16 前必须裁剪（见 §8）。

- 容器：`"EX16"`(4) + `nch`(1；3=RGB24,4=RGBA32) + `w`(LE32) + `h`(LE32) = 13 B。无 CRC/尾标记（与 QOI/QOY 同口径）；解码要求恰好消费完输入（尾随字节/截断均报错）。
- 单次**紧上界 malloc**：`cap = 13 + groups*(nch==3?50:68) + 64`，`groups = ceil(w/16)*h`（RGB 上限 50 B/宏组：2B 头 + 3×16B 最坏固定块；RGBA 上限 68 B：4B 头 + 4×16B）；编码输出缓冲带 64B 余量，解码输出分配 `raw+32B` 余量用于 RGB 重叠 32-bit 写。
- 像素顺序为行主序 16 像素宏组（每行末尾短尾 `n=min(16,w-x)`）。状态：`prev` 像素（初始 RGB `(0,0,0,255)` / RGBA `(0,0,0,255)`）、可选 64 槽 RGBA 缓存（初始全 0）。
- **宏组头**：kind 为字节低 2 bit。
  - `00` 普通宏组（2 B，LE16）：`[2b 00][1b pred][4b t0][4b t1][4b t2][1b rsv=0]`。RGB 与 RGBA 共用；RGBA 下 `00` **隐含整组 alpha == prev_alpha**（0 额外 bit）。
  - `01` LEFT 零 run / `10` UP 零 run（1 B，可 +1 B 扩展）：`[2b kind][6b count]`，count 1..62 直接编码，63 时再读 1 B：`count = 63 + ext`（63..318）；count 以**宏组**计，跨行、含行末短尾；UP run 在 y==0 非法。编码器优先 LEFT。
  - `11` 特殊（字节0 = `3 | (submode<<2)`）：
    - submode 0：RGBA alpha 变化固定块（后续 3 B：`pred | t0<<1 | t1<<5 | t2<<9 | apred<<13 | atag<<14`，18 bit 有效，高位必须 0；随后 3 个颜色块 + 1 个 A 块；总头 4 B）。
    - submode 1/2：2 色/4 色局部调色板（1 B 头 + 1 个或 3 个新颜色（RGB 3B/RGBA 4B each）+ 2B 1bpp 位图或 4B 2bpp 位图；PAL2 6/7 B、PAL4 14/17 B）。隐含色 0 = prev。
    - submode 3：B2-mask `SPARSE_INDEX`（1 B 头 + 2B 变化掩码 + 对每个置位像素的字节对齐短码：`00xxxxxx` INDEX、`01rrggbb` DIFF、`10gggggg`+1B LUMA、`0xFE`+RGB、`0xFF`+RGBA；掩码位=0 的像素等于运行中的 prev，不刷 cache；屏蔽位超出 n 必须 0）。
    - submode 4：**B2R 区域**：1 B 头 + 1 B 组数（1..255，编码器回填）+ 区域像素流。流内 op：`0x00-0x3F` INDEX、`0x40-0x7F` DIFF、`0x80-0xBF`+1B LUMA、`0xC0-0xFB` RUN(len 1..60，等于 prev)、`0xFC`+LE16 COPY_UP(count 1..65536，等于上方像素)、`0xFD`+LE16 LONG_RUN(count 1..65536，等于 prev)、`0xFE`+RGB、`0xFF`+RGBA。区域必须覆盖整数个宏组；区域结束时未决 RUN 被 flush 进区域流。
- **16 样本块编码（每个颜色通道 / A 通道）**：残差 `d = s - pred (mod 256)`，signed `r ∈ [-128,127]`；固定宽度 `w=1..8` 使用 offset-binary：`u = r + 2^(w-1) ∈ [0, 2^w-1]`（等价于无损 ZigZag，无 0 字节损失），位宽 `w = 1+bitlen(max(|d^mask|))`；每 8 样本占 `w` 字节，短尾按 `ceil(n/8)*w`。4-bit 标签：
  - `0` 全零（0 B）；`1..8` 固定宽度（2w B 或短尾 w B）；`9` CONST（1 B）；`10` SPARSE1（1 个 `[-8,7]` 残差：4b pos + 4b val，1 B）；`11` SPARSE-SMALL（16-bit 位图 + 4-bit 打包小残差，`2+ceil(c/2)` B）；`12` SPARSE8（位图 + c 个原始残差字节，`2+c` B）；`13` ESCAPE2（4B 基宽 k=2 + c 异常字节，基值 3=escape）；`14` ESCAPE4（8B 基宽 k=4 + c 异常字节，基值 15=escape）；`15` 保留（本原型未用）。
  - 编码器按实际字节成本取最小（含零块/常量/small 判定剪枝）；解码器校验非法标志、越界、非规范高位（`m>>n` 必须 0、reserved bit 必须 0 等）。
- **SWAR（64-bit，纯 C99 无 __int128；要求小端宿主）**：`e16_badd/bsub` 字节加减、`e16_prefix8` 三次 SWAR 前缀和、`e16_pk8/exp8` 8 样本位收集/展开、`e16_nzmsb`/`e16_compact_msb`（乘法收集 8 个非零 MSB 为 8-bit 位图）、`e16_width`、`e16_esc_msb`、`e16_small_ok`；颜色解交错用 `E16_TR4` 4×4 字节转置（注意输出顺序为通道 0/2/1/3，已按此接线并验证）。
- **可逆颜色变换**：每像素在打包域做 `(R−G, G, B−G) mod 256`，再对变换后通道做块编码；解码累加还原 `R=c0+c1, B=c2+c1`。编译开关 `EX16RGB_TRANSFORM`（默认 1）。实测关变换：B1 RGB 467.52M vs 350.21M（变换省 117.3M，−25.1%）、RGBA 49.05M vs 45.38M（−7.5%）；B2R RGB 415.55M vs 345.08M（−16.96%）、RGBA 42.74M vs 41.24M（−3.51%）。
- **预测器**：1-bit 共享 pred（LEFT/UP）作用于 3 个颜色块；RGBA sub0 另有 1-bit apred 作用于 A 块。行首/首行 UP 非法（编码器 y==0 强制 LEFT）。LEFT 逐样本前值 = 上一像素样本；UP = 上方同一列样本（跨行时上方地址连续，`p - rowbytes`）。编码器按 LEFT/UP 各自估计成本（`sum chunks*width`，零块 0）选较小；调色板/B2/区域候选在共享 pred 之外单独比较。
- **RGBA alpha / 隐藏 RGB**：不支持预乘；alpha 直通。`00` 隐含 alpha==prev_alpha（整组）；否则用 `11/sub0` 或调色板/B2/区域完整保留 alpha。隐藏 RGB（alpha=0 处）逐字节保留，联零 run 仅在 4 通道全等预测时才触发。
- **run 与 short tail**：kind 01/10 的 count 按宏组；短尾组算 1 个宏组并可与前后同类型 run 合并（跨行）；UP run 解码从输出上一行复制（`p - w`），LEFT 用 prev 模式填充；B2R 区域内 COPY_UP/LONG_RUN 以像素计数，可覆盖 1..65536 px，并对齐宏组边界。
- **缓存语义（B2/B2R 编译时）**：64×4B cache 初始全 0；块内/区域内：INDEX/DIFF/LUMA/RGB/RGBA 后 `cache[hash(px)] = px`（hash=`(3r+5g+7b+11a)&63`，与 QOI 相同）；RUN 在 flush/结束时写 `cache[hash(prev)] = prev`；`00/sub0` 的 B1 块不刷 cache（原设计）；**终稿发现必须让 RGBA 变 alpha 的 sub0 块也逐像素刷 cache**（`EX16RGB_CACHE_SUB0`），否则 B2R 区域在图标上 cache 命中不足（如 r11a10 1,682→1,560 B）；RGB 固定块与纯色块不逐像素刷 cache 也可（最终采用 selective：仅 sub0）。
- **B2R 区域与 B1 块的选择**：非 run 组先算 B1 固定/escape/稀疏成本（若启用 palette 也在 gate 内比较），再总是构建 QOI 风格区域候选（B2R 始终尝试，不受 palette gate 限制）；区域打开时允许比当前 B1 成本高 ≤2 B 以保持区域连续（减少 2B/区域的重新打开开销），否则收口。区域内的平铺段：LEFT 全等段 ≤180 px 走区域流内 QOI RUN（更省），>180 px 合并为 LONG_RUN（3B 可达 65536 px）；UP 全等段用 COPY_UP（3B 可达 65536 px）。B2R 组数满 255 自动收口。
- **解码健壮性**：所有读取检查边界；非规范/保留 bit/溢出/截断/尾随字节返回 `EX16_ERR_STREAM`；解码输出分配失败返回 `EX16_ERR_ALLOC`；头校验 `"EX16"`/nch/w/h 范围/raw_n 溢出；最大 w,h 限制为 0x7fffffff（实际受 size_t/内存）。

### 编译开关与终稿配置

- `EX16RGB_TRANSFORM=1`（RGB→(R−G,G,B−G)）；`EX16RGB_PALETTE=1`；`EX16RGB_ESCAPE=1`；`EX16RGB_SPARSE=1`；`EX16RGB_UP=1`；`EX16RGB_B2=0`（B2-mask）；`EX16RGB_B2R=0`（B2-region）；`EX16RGB_PAL_GATE_RGB=18` / `_RGBA=20`；`EX16RGB_CACHE_KIND0/PAL` 默认跟随 B2R；`EX16RGB_CACHE_SUB0` 跟随 B2R（终稿显示只需 SUB0）；`EX16RGB_CACHE_ALL`、`EX16RGB_FORCE_R` 仅诊断。
- **终稿 `ex16rgb_final`**：`B2R=1, PALETTE=0, ESCAPE=0, CACHE_KIND0=0, CACHE_PAL=0`（SPARSE=1、UP=1、TRANSFORM=1、CACHE_SUB0=1）。选择理由：字节仍 59/59 + 148/148 + Bear + new4 全部严格胜出；相比全功能 B2R：RGB 编 58.52→50.10 instr/B、RGBA 编 18.32→17.01、解码略降/持平（23.78→18.51 RGB，9.50→9.12 RGBA），总字节仅 +0.70%/+0.95%。
- B1 对照 `ex16rgb`：`PALETTE=1, ESCAPE=1, SPARSE=1, UP=1, B2=0, B2R=0`；B2-mask 对照 `ex16rgb_b2`（默认 gate）/`ex16rgb_b2_g0`（gate=0）；B2R 全功能 `ex16rgb_b2r`。

## 2 正确性（实际运行）

- 合成测试 [tests_ex16_rgb.c](tests_ex16_rgb.c)：22 个尺寸（1×1、1×7、1×16、1×17、1×33、2×1、2×2、3×5、7×9、8×8、15×17、16×16、17×5、31×17、33×19、48×33、64×48、80×80、123×77、257×129、5000×3、3×5000）× 14 图样 × nch 3/4 = **616 例**；每例 encode→decode 逐字节 memcmp；另含负向：5 个流的所有前缀截断、+1 尾随字节、每流 64 次随机单字节变异不崩溃。
- 终稿配置（`check_final.sh`，ASan+UBSan，`detect_leaks=1`,`halt_on_error=1`，`-O1 -g -fsanitize=address,undefined`）：
  - `tests_final_san` → `final_tests_san.log`：**exit 0**，`synthetic cases=616 failures=0` / `negative failures=0`。
  - `real_final_san`（`rgb_full59.tsv`、`rgba_full148.tsv`、`bear_rgba.tsv`、`new4_rgba.tsv`）→ `final_real_san.log`：**exit 0**，`real items=212 failures=0 stream_bytes=390832021`。
  - O2 `real_final`：同 212 项 **0 failures**，`stream_bytes=390832021`（= 347,514,651 + 41,635,965 + 264,801 + 1,416,604）。
- 全配置矩阵由 [check.sh](check.sh) 覆盖（`-O1 -g -fsanitize=address,undefined`，`detect_leaks=1:halt_on_error=1`；日志 `bin/qoi-next-research/build-exp16-rgb/check_full.log`）：`tests_san`/`tests_b2_san`/`tests_b2r_san`/`tests_o2` 全部 **exit 0**（616 例，0 failures）；`real_san`（B1）212 项 0 failures `stream_bytes=397,383,114`；`real_b2_san`（B2-mask 默认 gate）212 项 0 failures `391,709,548`；`real_b2r_san`（B2R 默认全功能）212 项 0 failures `387,994,687`（三者均含 4 个 manifest：rgb_full59、rgba_full148、bear_rgba、new4_rgba）。
- perf_driver 验证（`bench.py verify final` / `final2`；`own_public_ok`）：所有 manifest × 已测 label 全部项目通过（`failures=[]`）；`bytes_final.json`、`bytes_final2.json`。
- 边界/限制：未做所有截断前缀的完整 fuzz 与独立 Python 解码交叉验证；仅 x86-64 WSL little-endian；未测 ARM/QEMU（本轮 RGB 原型未做 QEMU 编译验证）；未测多线程；未对 `bin/data` 新统一集抽检（仅用 perf14 既有 manifest 与 strat/full 集）。

## 3 逐流字节 vs QOI（`qoi_c` = third_party/qoi.h，经同一 perf_driver verify）

表 3.1 终稿 `ex16rgb_final` 与 QOI（`results/bytes_final2.json`，所有项 `own_public_ok=1`）：

| manifest | items | raw B | ex16rgb_final B | QOI B | Δ | 严格胜 |
|---|---:|---:|---:|---:|---:|---:|
| rgb_full59 | 59 | 1,161,307,146 | **347,514,651** | 445,288,855 | −97,774,204 (−21.96%) | **59/59** |
| rgba_full148 | 148 | 318,129,564 | **41,635,965** | 54,569,269 | −12,933,304 (−23.70%) | **148/148** |
| bear_rgba | 1 | 8,388,608 | **264,801** | 287,187 | −22,386 (−7.79%) | **1/1** |
| new4_rgba | 4 | 4,724,304 | **1,416,604** | 2,343,840 | −927,236 (−39.56%) | **4/4** |
| rgb_strat | 12 | 203,866,488 | **52,871,010** | 67,372,146 | −14,501,136 (−21.52%) | **12/12** |
| rgba_strat | 32 | 51,220,004 | **3,598,127** | 5,891,328 | −2,293,201 (−38.92%) | **32/32** |

表 3.2 B1 / B2-mask / B2-region 对照（同一 verify 口径；括号为严格胜出/总项，Δ vs QOI 百分比）：

| manifest | B1 `ex16rgb` | B2-mask 默认 gate `ex16rgb_b2` | B2-mask gate0 `ex16rgb_b2_g0` | B2R 默认 `ex16rgb_b2r` | B2R gate0 `ex16rgb_b2r_g0` | 终稿 `ex16rgb_final` |
|---|---|---|---|---|---|---|
| rgb_full59 | 350,207,407 (55/59, −21.35%) | 347,242,960 (58/59, −22.01%) | **342,623,238** (59/59, −23.06%) | 345,082,233 (59/59, −22.50%) | 344,732,828 (59/59, −22.58%) | 347,514,651 (59/59, −21.96%) |
| rgba_full148 | 45,384,290 (91/148, −16.83%) | 42,751,735 (101/148, −21.66%) | **40,951,229** (110/148, −24.96%) | 41,244,558 (**148/148**, −24.42%) | 41,217,690 (**148/148**, −24.47%) | 41,635,965 (**148/148**, −23.70%) |
| bear_rgba | 377,435 (0/1, +31.43%) | 306,492 (0/1, +6.72%) | 284,147 (1/1, −1.06%) | 264,611 (1/1, −7.86%) | 264,604 (1/1, −7.86%) | **264,801** (1/1, −7.79%) |
| new4_rgba | 1,413,982 (4/4, −39.67%) | 1,408,361 (4/4, −39.91%) | 1,399,942 (4/4, −40.27%) | 1,403,285 (4/4, −40.13%) | 1,403,282 (4/4, −40.13%) | 1,416,604 (4/4, −39.56%) |
| rgb_strat | 53,773,099 (11/12) | 52,872,115 (11/12) | 51,935,412 (12/12) | 52,388,731 (12/12) | 52,383,330 (12/12) | 52,871,010 (12/12) |
| rgba_strat | 4,128,171 (20/32) | 3,758,699 (24/32) | 3,598,526 (28/32) | 3,570,456 (32/32) | 3,568,810 (32/32) | 3,598,127 (32/32) |

注：B1/B2-mask 的 `worse` 项目清单与完整逐项对比见 `results/bytes_b1.json`、`bytes_b2.json`（B2-mask 早期快照，当前代码的汇总更新为 347,242,960 / 42,751,735 / 306,492 / 1,408,361，逐项来自 `list_b2_cur_*.txt` 与 `bytes_final.json`）、`bytes_g0.json`、`bytes_final.json`、`bytes_final2.json`（JSON 保存所有失败项及 category 汇总）。B1 在 RGBA 的 57 个失败项主要来自 `new_char_expressions` 28 项（每项约 +114K~+123K，已被 B2R 消除）、`c256`/`lt64` 等图标；RGB 4 个失败项为 `r8screen08/15/09/11`（`r8screen08` +547,509 B）。当前 B2-mask 默认 gate 下 RGBA 101/148、47 项失败（其中 new_char_expressions 28 项约 +28K~+32K，另有 r11a10 +393、r11a24 +1521 等图标）；B2-mask gate0 下 RGBA 110/148、38 项失败（图标仍输，new_char_expressions 约 +2.7K~+5.6K/项）。

**变换/消融对照（字节）**：

| 变体 | rgb_full59 | rgba_full148 | bear_rgba | 备注 |
|---|---:|---:|---:|---|
| B1 变换开 `ex16rgb` | 350,207,407 (55/59) | 45,384,290 (91/148) | 377,435 (0/1) | 基准 |
| B1 变换关 `ex16rgb_notrans` | 467,524,183 (29/59) | 49,049,581 (83/148) | 370,601 (0/1) | 变换省 RGB 117.3M、RGBA 3.67M |
| B2R 变换开 `ex16rgb_b2r` | 345,082,233 (59/59) | 41,244,558 (148/148) | 264,611 (1/1) | — |
| B2R 变换关 `ex16rgb_b2r_notrans` | 415,554,913 (59/59) | 42,743,659 (148/148) | 264,896 (1/1) | 变换仍显著省字节 |
| B2R 无调色板 `b2r_nopal` | 345,093,450 (59/59) | 41,250,277 (148/148) | — | 调色板仅省 11,217 B / 5,719 B（0.003%/0.014%），B2R 下可删 |
| B2R 关 escape `b2r_noesc` | 347,510,166 (59/59) | 41,630,495 (148/148) | 264,878 (1/1) | +0.70%/+0.94%，仍全胜 |
| B2R 关 UP `b2r_noup` | 378,974,277 (59/59) | 44,919,645 (148/148) | 268,507 (1/1) | +9.82%/+8.91%，仍全胜；省编解码成本 |
| B2R 关 SPARSE+escape+palette `b2r_lean` | 363,661,787 (59/59) | 43,042,095 (146/148) | 269,364 (1/1) | RGBA 2 项小负（+1/+14B），不可取 |
| 终稿 `ex16rgb_final` | 347,514,651 (59/59) | 41,635,965 (148/148) | 264,801 (1/1) | B2R+UP+SPARSE，关 palette/escape，selective cache |

## 4 性能筛选（**非最终验收**；短筛选，CPU11、3 轮 × 100ms target、20ms warmup、seed 1691、public 整图 API）

环境：Intel i9-9900K（16 逻辑核）、WSL2、GCC/G++ 16.2.1、`-O2`、标量、无 `-march=native`；`perf_event_open` instructions/cycles（exclude_kernel/hv，全部 `hw_ok=1`）；未做静默窗口/CPU 独占/CI。`rgb_strat`/`rgba_strat` 为固定分层小集（12/32 项）；lead 给的阈值锚点（QOI 20.68/15.10 RGB、11.45/7.17 RGBA）来自 gate15 `overall_full`，本次同集短筛的 QOI 实测为 18.31/12.77 与 9.48/5.29，故阈值比较仅为近似口径。

表 4.1 `results/timing_screen4.json`（CPU11，loadavg≈1.0–1.2→1.1–1.2）：

| label | RGB enc instr/B (MB/s, R_mbps) | RGB dec instr/B (MB/s, R_mbps) | RGBA enc instr/B (MB/s, R_mbps) | RGBA dec instr/B (MB/s, R_mbps) |
|---|---|---|---|---|
| qoi_c | 18.31 (383.6) | 12.77 (534.7) | 9.48 (934.4) | 5.29 (1380.7) |
| B1 `ex16rgb` | 33.60 (284.8, 0.742×) | 16.28 (638.4, 1.194×) | 10.88 (858.0, 0.918×) | 5.92 (1361.1, 0.953×) |
| B2R 全 `ex16rgb_b2r` | 58.52 (142.1, 0.372×) | 23.78 (405.6, 0.771×) | 18.32 (399.4, 0.427×) | 9.50 (995.3, 0.794×) |
| 终稿 `ex16rgb_final` | 50.10 (161.5, 0.421×) | 18.51 (510.1, 0.954×) | 17.01 (504.1, 0.583×) | 9.12 (1042.1, 0.755×) |
| 终稿关 UP `ex16rgb_final_noup` | 37.88 (204.3, 0.535×) | 18.63 (478.4, 0.937×) | 13.25 (624.2, 0.668×) | 9.18 (997.2, 0.742×) |

表 4.2 其他对照（`timing_screen1/2.json`）：

| label | RGB enc/dec instr/B | RGBA enc/dec instr/B | 备注 |
|---|---|---|---|
| B2-mask 默认 gate `ex16rgb_b2` | 44.51 / 16.23 | 12.77 / 5.69 | RGB 0.529× 编，RGBA 0.651× 编 |
| B2-mask gate0 `ex16rgb_b2_g0` | 56.23 / 15.82 | 16.53 / 5.48 | 字节 RGB 59/59、RGBA 110/148 |
| B2R gate0 `ex16rgb_b2r_g0` | 61.20 / 23.78 | 19.71 / 9.50 | — |

关键读数与缺口：
- **B1 RGBA 编/解 10.88/5.92 instr/B**：解码 5.92 **达到 <6.2 绝对目标**；编码 10.88 距 <9.7 差约 12%（instr 差 1.18）；吞吐 0.918×/0.953× QOI（MB/s）。
- **B1 RGB 编/解 33.60/16.28**：编码 2.04× 目标 16.5、解码 1.36× 目标 12.0；但解码 MB/s 1.194× QOI（IPC 更高），说明指令数是主差距。
- **字节完备的终稿**：RGB 编 50.10（3.04× 目标）、解 18.51（1.54×）；RGBA 编 17.01（1.75×）、解 9.12（1.47×）。B2R 换取了逐流字节全胜，但代价明显。
- **瓶颈定位**：RGB 编码的主要成本是 (i) B2R 区域候选对每个非 run 宏组都构建 QOI 风格字节流（逐像素 hash/分支、256B cache 拷贝、RLE 维护）；(ii) B1 对 LEFT 与 UP 两个预测器都做交错、变换、残差与宽度估计（screen3 实测：关 UP 使 RGB 编码 54.92→41.60 instr/B、−24.3%；RGBA 17.66→13.72、−22.3%，该对照同时已关 palette/escape）；(iii) `e16_plan` 的 SPARSE/ESCAPE 多种试算；(iv) 4×4 转置与 `e16_extract` 每宏组两次（当前 + up）。解码主要成本是：B2R 区域逐像素 op 分支+64 槽 cache 更新（RGB 上占比最大，23.78 vs B1 16.28）、非区域内 RGBA sub0 块逐像素 cache 更新、固定的 `exp8`/前缀和/转置开销。

## 5 B1 vs B2 对照（压缩率—速度—代码量）

- **B1**（无跨块字典，局部调色板 + 块编码）：RGB 55/59、RGBA 91/148（B2-mask 的 gate0 下 RGBA 110/148）。优点是纯块式、无 cache 状态，解码快（RGBA 5.92 instr/B）。缺点是图标/UI 上 QOI 的 64 槽 INDEX 优势明显，`new_char_expressions` +120B 级以上，`BearSheet` +90 KB。
- **B2-mask（按任务原规范：2B 掩码 + QOI 风格短码，cache 仅 B2 块内更新）**：RGB gate0 补齐 `r8screen08`（59/59），RGBA 仍 38 项失败（gate0；`new_char_expressions` 28 项每项约 +2.7K~+5.6K，其余为 `c256`/`lt64`/`r9_alpha`/`ui_icon_*`；默认 gate 为 47 项失败）。根因：每 16 像素组 1B 头 + 2B 掩码的固定开销（对 80×80 图标约占 25% 码流）、组边界切碎 RUN、以及非 B2 块不刷 cache 导致区域外 QOI 同款 INDEX 命中缺失（实测 r11a10：B2-mask 1,951 B vs QOI 1,588 B）。
- **B2-region（B2R，本原型新增子模式 4）**：把“字节对齐短码”从 16 像素块提升为可跨组/跨行的区域流，增加区域内 LONG_RUN/COPY_UP（3B 覆盖≤65536 px，正好替代 B1 的跨行零 run）；区域外保留 B1 块/调色板/run。再补 sub0 逐像素 cache 刷新后，`rgb_full59` 59/59、`rgba_full148` 148/148、Bear/new4 全胜。B2R 全功能比 B2-mask(gate0) 的 RGBA 148/148 由 110/148 提升，但编/解 instr 上升（RGBA 18.32/9.50 vs 12.77–16.53/5.48–5.69；RGB 58.52/23.78）。终稿通过关 palette/escape、selective cache 把开销压到 RGB 50.10/18.51、RGBA 17.01/9.12（仍远高于目标）。
- **结论**：若只保留 B1，压缩率不达标；若只保留 B2-mask，RGBA 压缩率不达标；本轮用 B2R 才同时过字节闸门。B2R 的命中依赖“区域流内 full QOI cache 语义 + 区域外至少 sub0 组全像素刷新”，这与 pre-round16 的“缓存仅在 SPARSE_INDEX 块内更新、不刷表”建议相反（实测证明需要放宽到跨块 cache 覆盖，但可只对 RGBA sub0 组刷新，RGB 固定块不刷）。

## 6 模式/成本统计摘录（`mode_stats`、`qoi_stats`；计数构建不改码流）

- `r8screen08`（3840×2400 RGB，QOI 1,085,359 B，INDEX 561,820 / RUN 347,478 / RGB 38,723×4B）：B1 1,632,868 B（失败，+547,509；kind0 组 71,543；tag12 SPARSE8 142,288 块；run 覆盖 252,076+250,175 组）；B2-mask(gate0) 1,134,222 B（仍失败 +49,410；B2 候选 40,475 组，tag12 仍 77,475 块，gate_skips 47,316）；诊断“强制 B2R”931,352 B（说明区域流内 LONG_RUN/COPY_UP 对该类截图有效，但组合选择/成本比较未自动稳定选中该收益）。终稿 `ex16rgb_final` 的 `rgb_strat` 总 52,871,010 B（12/12 严格胜），`rgb_full59` 59/59；逐项 r8screen08 终稿字节未单独打印，但 < QOI 1,085,359 B（verify `own_public_ok=1` 且 wins=59）。
- `r10a10`（608×920 RGBA，QOI 293,299 B，RUN 39,675 / INDEX 78,452 / LUMA 19,722×2B / RGB 17,874×4B / RGBA 12,809×5B）：B1 416,553 B（kind0_rgba_const 10,859 组、sub0 6,507 组；sub0 均 32.5B/组）；B2R 全功能 287K~298K B；终稿 148/148 覆盖。`BearSheet r13n00`（QOI 287,187 B）：B1 377,435 → B2-mask 306,915 → B2R 264,611（−7.86%）。
- `r11a10`（80×80 RGBA，QOI 1,588 B）：B1 1,921 B（sub0 126 组 + pal1 + runs 124）→ B2-mask 1,951（B2 组 126 组，组头+掩码开销 316B 未回收）→ B2R（run 合并）+ full cache 1,560 B；终稿（关 palette/escape、selective cache）仍在 148/148 内。

## 7 代码行数与 KISS 记账（终稿原型的裁剪位）

- [ex16_rgb.h](ex16_rgb.h)：1,475 物理行 / ~1,239 counted（含全部实验子模式、B1/B2-mask/B2R、编译开关、诊断计数）。**超出 800 行参考预算**；本原型按任务允许“先跑通，不压 800 行”，但合入 c99ref16 时必须裁剪。
- 建议裁剪：删除 B2-mask（sub3）与 B2R 的 FORCE_R/诊断计数，删除 palette（B2R 下仅 0.003%~0.014% 字节贡献），删除 escape 模式（+0.70%/+0.94% 字节换编码指令），删除 RGB 的独立 B2R 路径（RGB 用 B2-mask gate0 已 59/59 且字节最好、解码 15.82 vs B2R 23.78；见 §8），统一/精简 `E16Plan` 与 `e16_emit_block` 的 Sparse-small 分支，区域组的组数回填可改为先在有限缓冲（≤255 组）内编码再写头，符合“不回填”目标。保留：16 样本块固定宽度/SPARSE/SPARSE8/ CONST、LEFT/UP 零 run、RGBA alpha implicit、变换、B1+B2R 所需状态。
- 每个新模式的极简三元组记账（相对 B1 基线，来自 §3/§4）：
  - 局部调色板：Δbytes RGB −0.08% / RGBA −0.4%（B1 下），编码期增加扫描开销（未单独计时）；B2R 下字节贡献 ≈0（0.003%/0.014%）。
  - B2-mask（gate0）：Δbytes RGB −2.2%（350.21→342.62M）、RGBA −9.8%（45.38→40.95M），+编码 22.6/5.7 instr/B，+行数约 90，RGBA 仍失败。
  - B2R 区域：Δbytes RGBA −9.0%（45.38→41.24M）并补齐 148/148；+编码 RGBA 10.88→18.32 instr/B（+7.4）、RGB 33.60→58.52（+24.9），+行数约 150；终稿通过关 palette/escape 与 selective cache 把编码降到 RGBA 17.01 / RGB 50.10。
  - 区域内 LONG_RUN/COPY_UP：相对“仅 QOI RUN”在截图上省 240B 级/小图（r11a10 1,926→1,682 再→1,560），成本约 3B/段；对含大块平铺的图（`r8screen08`）改用 180px 阈值后仍 59/59。
  - cache 刷新：仅 sub0 全像素刷新（+约 0.2~0.5 instr/B 于含 alpha 变化图像）即可恢复 148/148；full（kind0/pal）不必要。

## 8 下一步（若继续第 17 轮，按收益/风险排序）

1. **先修 RGB 编码到 <16.5 instr/B**（当前最大缺口；解码 RGBA 已达标）：
   - (a) RGB 路径优先用 **B2-mask(gate0)** 而不是 B2R：字节 `rgb_full59` 342.62M（比终稿 347.51M 更小，59/59），解码 15.82 vs B2R 23.78 instr/B，编码 56.23 vs 50.10；仍远超 16.5，但解码好很多；后续再降低 mask 编码成本。
   - (b) **只做一个预测器**：编码器目前对 LEFT/UP 都提取/变换/残差/宽度估计。用便宜代理（如仅 G 通道的 UP vs LEFT 宽度、或首像素差值）预选后再做一套完整残差；预计省 UP 提取+变换+2/3 残差/宽度。实测关 UP（`EX16RGB_UP=0`）：在关 palette/escape 的配置上，RGB 编码 54.92→41.60 instr/B（−24.3%），RGBA 17.66→13.72（−22.3%），解码略变（RGB 23.68→22.79；RGBA 9.51→9.44）；若用全 B2R+palette+escape 配置，字节 +9.8%/+8.9%（仍 59/59+148/148）；终稿（selective cache）关 UP 编 50.10→37.88（RGB）、17.01→13.25（RGBA），解码基本持平/微升（18.51→18.63 / 9.12→9.18），因为 LEFT 前缀和比 UP 加法贵。下一步建议：关 UP 的同时用乘法前缀（w≤5）抵消 LEFT 解码成本。
   - (c) **砍 escape 试算**（+0.7%/+0.9% 字节）：已显示省约 2.4 instr/B RGB / 0.65 RGBA；继续精简 SPARSE 试算（small_ok/compact 只在 best 下界可行时做）。
   - (d) **降低每块计划开销**：先做零块/常量块短路（已有），再做宽度后直接生成候选成本而不枚举所有模式；把 `e16_plan` 的 escape 成本用已有精确表达式（已实现无分支），但把两次 bsub/esc 试验仅保留 1 个。
   - (e) **消除 B2R 每宏组 256B cache 拷贝**：改为局部 undo log（最多 16 个被改槽）或只在候选可能胜出时才构建；QOI 构建的逐像素 hash/比较可与区域打开状态复用（区域内连续组共用一次构建，而不是每组独立比较候选）。这应是 B2R 编码从 50→~30 instr/B 的最大单点。
   - (f) 微优化：`e16_extract` 的 4×4 转置内联展开、预计算 exp8 掩码表、w≤5 的乘法前缀和（现解码仍用 3 次 badd 前缀和），以及避免 `memcpy` 小数组。
2. **解码**：B1 RGBA 5.92 已 <6.2；RGB 解码 16.28（目标 12.0，QOI 12.77）需 −26%：优先 `exp8` 掩码预计算、w≤5 乘法前缀、store_group 展开；如果并入 B2-mask 而不是 B2R，RGB 解码 15.82 已比 B1 低但还不够；B2R 的 RGB 解码 23.78 主要来自逐像素 op 分支+hash 写 cache（可仅在区域入口已知 INDEX/DIFF 分布时做批量解码，或对 RGB 改用 mask 模式）。
3. **语法/KISS 收敛**：按 §7 裁剪；把区域组数回填改为有界缓冲（或规定区域固定/由解码器 STOP 判定）；避免最终参考实现同时保留 B1 的 escape/palette/mask 三套；形式化说明 cache 仅在 B2/B2R 区域 + RGBA sub0 组更新（这是实测必要的放宽，需在 spec 中讲清）。
4. **验证与扩展**：用 `bin/data` 新统一集做留出抽检；对最终参考实现跑 ARM/QEMU 编译运行；用独立 Python 解码器按规范交叉验证；对 Sparse/escape/区域/cache 负向 fuzz；如需 CRC 按 lead 的 `crc_port16` 结论决定（本原型按任务倾向不强制 CRC）。

## 9 限制与风险（诚实边界）

- **性能未过门槛**：短筛选口径（非静默、非最终）；RGB 编/解、RGBA 编均未达 lead 目标；只有 B1 RGBA 解码 5.92 instr/B <6.2 达标。B2R 字节全胜模式明显更慢（尤其 RGB 编 50.10、解码 18.51）。**不能把本原型作为 gate16 性能证据。**
- **计时集不同**：本次用 `rgb_strat` 12 项 / `rgba_strat` 32 项（短筛选），lead 阈值锚点源自 gate15 `overall_full`（59/148 项）；全量集短筛选会因每 pass 4–8s 而超出“短筛选”预算，未做。QOI 同集实测 instr/B 也不同于 gate15（18.31/12.77 vs 20.68/15.10；9.48/5.29 vs 11.45/7.17），故阈值比较只能看量级。
- **原型格式**：小端假设（x86-64/aarch64 LE）；`E16_TR4` 输出顺序特殊已在代码内纠正；`e16_qoi_build` 每组拷 256B cache；区域组数由编码器回填（有界）；没有 CRC、没有尾部标记；不是最终规范，不应被其他 agent 当作正式参考实现。
- **压缩率范围**：只在既有 perf14 manifest 上验证；没有 bin/data 新集与 holdout；不含 NV12/YUV（另一 agent）。`ex16rgb_final` 在 RGBA 的 148/148 依赖 B2R/cache 行为，任何重排/缓存语义改动都会破坏逐项胜出，需要重新全量验证。
- **B2-mask 结论的适用范围**：我们实现并测量了任务规定的 2B 掩码 SPARSE_INDEX；它在 gate0 + full cache 下仍只有 RGB 59/59、RGBA 110/148（并非所有流胜出）；B2R 是超出原 B2 规范的扩展（增加了 LONG_RUN/COPY_UP、区域组数、跨块 cache 覆盖）。如果 lead 坚持“仅 2B 掩码 B2”，本轮字节门槛在 RGBA 上未通过。
- **B1 的 59/59?**：B1 在 RGB 只有 55/59（r8screen08/15/09/11 失败）；B2-mask 默认 gate 58/59；只有 gate0 才 59/59（但 RGBA 仍失败）。B1 RGBA 91/148。
- **未修改/未 stage**：工作树只新增 `research/qoi-next/exp16_rgb/` 新文件；ignored 构建目录在 `bin/qoi-next-research/build-exp16-rgb/`；未碰正式参考/规范/其他 agent。

## 10 证据文件与复现

- 源码/工具：`ex16_rgb.h`、`ex16_rgb_plugin.c`、`tests_ex16_rgb.c`、`real_check.c`、`mode_stats.c`、`qoi_stats.c`、`bench.py`、`build.sh`、`check.sh`、`check_final.sh`、`build_g0.sh`、`summarize.py`、`compare_list.py`、`list_variant.sh`、`stats*.sh`。
- 结果：`results/bytes_b1.json`（B1 及变体）、`results/bytes_b2.json`（B2-mask 默认 gate）、`results/bytes_g0.json`（B2-mask gate0）、`results/bytes_final.json`（B1/B2/B2R/B2R-g0/B2R-notrans）、`results/bytes_final2.json`（终稿 vs QOI）、`results/timing_screen1.json`（B1/B2/B2-g0/QOI）、`timing_screen2.json`（含 B2R）、`timing_screen4.json`（B1/B2R全/终稿/终稿-noUP/QOI）。
- 构建目录（ignored）：`bin/qoi-next-research/build-exp16-rgb/`：`driver`（perf14 driver）、`qoi_c.so`、`ex16rgb*.so`、`tests_ex16_rgb*`、`real_check*`、日志（`final_tests_san.log`、`final_real_san.log`、`check_full.log` 等）。
- 复现（WSL，工作树根）：

```sh
bash research/qoi-next/exp16_rgb/build.sh            # driver + qoi_c + 16 个插件 + 合成 O2 测试
bash research/qoi-next/exp16_rgb/check_final.sh     # 终稿配置 ASan/UBSan + O2 真实集 212 项
bash research/qoi-next/exp16_rgb/check.sh           # B1/B2/B2R 全配置 sanitizer 矩阵
EX16_LABELS=ex16rgb_final,qoi_c python3 -B research/qoi-next/exp16_rgb/bench.py verify final2
EX16_LABELS=ex16rgb,ex16rgb_final,ex16rgb_final_noup,ex16rgb_b2r,qoi_c \
  EX16_CPU=11 python3 -B research/qoi-next/exp16_rgb/bench.py time screen4 3 100 20 strat
```

（`bench.py time` 若 `bin/qoi-next-research/build-bench-rounds/bench.lock` 被占用会拒绝；本次未抢占 gate 锁，固定 CPU11 短筛选，均非最终验收证据。）

## 11 最终状态

- 终稿 `ex16rgb_final` 字节：RGB 59/59、RGBA 148/148、Bear 1/1、new4 4/4、rgb_strat 12/12、rgba_strat 32/32，全部严格小于 QOI；正确性 O2/ASan/UBSan 0 失败。
- 性能：仅 B1 RGBA 解码 5.92 instr/B 达 <6.2 目标；其余未达（详见 §4/§8），尤其 RGB 编码 33.60（B1）/50.10（终稿）vs 目标 16.5、QOI 同集 18.31。
- task-91：本报告完成后 `complete`；未 stage/commit；未改正式实现与其他目录。
