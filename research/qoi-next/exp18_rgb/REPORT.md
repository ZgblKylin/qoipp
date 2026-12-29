# QOI-Plus（exp18_rgb）实验报告：单遍 RGB24/RGBA32 快核

范围：仅写入 `research/qoi-next/exp18_rgb/` 与 ignored 的 `bin/qoi-next-research/build-exp18-rgb/`；未修改其他目录，未执行 git add/commit/stage；未启动正式静默窗口，所有计时均为非最终短筛。

## 1. 源码 SHA 与行数口径

| 文件 | SHA-256 |
|---|---|
| qoi_plus.h | `4fcc12aac93ef1bbf953484602bbbac72970e70026def4081e1eb35dc329dfc9` |
| qoi_plus_plugin.c | `05d7290523225de2d631b66c51e7f6dfa3477646a95c446cae49b2800c8e6c2c` |
| tests/tests_qoi_plus.c | `7260205fd3501cfee411ef98e2c7a3435abe4643bbbcb7a3d89685c77e57cc4b` |
| build.sh | `83fe21ea8153f1c75fa13a9dad1f9e1011531e6c6b14d77d37b2ae1f4f0bfef5` |
| bench.py | `1a55f727eb533234a74e7180270d162d09797b29faae8d8e4f662eb235ca6289` |
| count_lines.py（tools18 包装） | `52355704319919c0391d2a3a92de474a3b9b8d16c2a66ef4d8d49135e02d1b9c` |

权威审计（lead 的 `research/qoi-next/tools18/count_lines18.py`，日志见 `results/logs/count_lines.txt`）：

- physical 361 / **counted 339** / bytes **14072** / semicolons **203**；
- line width max **126**，>120 共 **2** 行（L10 API 声明、L162 UP_RUN 扫描条件），>140 **0**；
- comma-chain statements **0**，3+ semicolon lines **0**，2+ semicolon lines **0**（无逗号串行/压行）；
- 静态硬检（≤800/≤800/≤44KiB/0 comma chain/宽行）**PASS 7/7**。
- **Track 1 软目标 counted≤200 未达**（339，超 139 行）。未用压行/逗号串行凑数；11 个操作码编解码 + 严格边界校验 + AVG/AVG-Edge 编译期双实现 + 字节对齐辅助函数在正常格式下即为 339 计行。若集成 `c99ref18` 需 ≤800 计行，需由 lead 重新分配 Track 1/2/容器行数预算，或削减操作码（如 WIDE_LUMA，需先量化字节损失）。

### 格式摘要（本次实现并验证的码流）

- 容器：`"QP"`(0x51,0x50) + fmt(3=RGB24/4=RGBA32) + reserved=0 + LE32 width + LE32 height，共 **12 B**；无 trailer/CRC；解码必须恰好消费完输入（尾随/截断/坏头/保留位/像素数>400,000,000 均拒绝）。
- 像素状态 `uint32_t`：R|G<<8|B<<16|A<<24；`prev=(0,0,0,255)`；`cache[64]` 先清零再 `cache[h(prev)]=prev`；`h(px)=((px^(px>>16))*0x45D9F3B)>>26`。
- 预测器：最终格式冻结为 **AVG**（`QOI_PLUS_EDGE=0`）。`y==0` 时 `P=L_rgb`；`y>0` 时 `P_rgb = floor((L_rgb+U_rgb)/2)`（SWAR 无跨字节进位）。`AVG-Edge`（`P=(U==UL)?L:(L==UL)?U:avg(L,U)`，行首 UL=L）仅为编译期消融变体，不写入码流、与 AVG 流不互操作。
- 操作码：`00..3F INDEX`（不刷 cache）；`40..7F DIFF`（dr,dg,db∈[-1,2] 相对 P，A=L.a）；`80..BF LUMA`（2B，dg∈[-32,31]、drg/dbg∈[-8,7]）；`C0..DE RUN 1..31` / `DF+ext 32..287`（不刷 cache，可跨行）；`E0..EE UP_RUN 1..15` / `EF+ext 16..271`（仅 y>0、受行内剩余限制、非重叠 memcpy、不刷 cache）；`F0..F7 WIDE_LUMA`（3B，dg∈[-64,63]、drg/dbg∈[-32,31]）；`F8..FB LUMA_A`（3B，仅 RGBA：dg∈[-8,7]、drg/dbg∈[-4,3]+8b A）；`FC OP_A`（2B，仅 RGBA：RGB=L.rgb+8b A）；`FD` 保留拒绝；`FE RGB`（4B，保持 L.a）；`FF RGBA`（5B，RGB 流拒绝 F8..FC 与 FF）。
- 编码顺序：RUN → UP_RUN → INDEX → P/差分阶梯（DIFF→LUMA→WIDE_LUMA→字面量；RGBA 变 alpha 时 OP_A→LUMA_A→RGBA 字面量）。cache 仅在非 INDEX 且非 RUN/UP_RUN 的操作后按 h(px) 写入。
- 解码对 UP_RUN 做行内剩余校验；RGB24 末像素严格 3B 读写（`qp_load_at`/`qp_store` 对 total-1 特判；4B 重叠写只用于非末像素）。

## 2. 正确性

- **严格 C99**：x86-64 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警；aarch64 `aarch64-linux-gnu-gcc`（GCC 16.2.0）同选项零告警（仅交叉编译，未跑 QEMU）。
- **O2 合成/负向/spec 语义测试**（`tests/tests_qoi_plus.c`，AVG 与 AVG-Edge 各一份）：
  - AVG：**checks=84,578, failures=0**；AVG-Edge：**checks=83,636, failures=0**（检查数不同来自不同码流的截断前缀数量）。
  - **ASan/UBSan**（`-fsanitize=address,undefined -fno-sanitize-recover=all`）：AVG 与 Edge 均 **0 失败**（日志 `results/logs/tests_san*.log`）。
  - 覆盖：30 个尺寸 × 11 种图样 × RGB/RGBA = 660 个回环（1×1、奇宽高、2×2、31/32/33、271/272、287/288、300、400×3、129×65、513×1、1×513、255×3、随机等）；图样含纯色、逐行相同（UP_RUN）、渐变/漂移、随机、调色板、A=0 隐藏 RGB、alpha 步进、条纹、上行拷贝+噪声、长 RUN。逐项校验 encode→decode 逐字节、容器头、编码确定性、out_cap 边界、尾随字节、以及对每个流前缀（≤400B 全前缀，大流抽样首尾+中点）解码必须失败。
  - 负向：坏 magic/fmt/reserved、宽高 0、像素数溢出、维度溢出、保留 `FD`、y0 `UP_RUN`、长 `UP_RUN` y0、`RUN` 越界、长 `RUN` 越界、各 op 截断、UP_RUN 跨行、RGB 流拒绝 `F8..FB/FC/FF`、输出容量不足、尾随 0/非 0、空指针、非法 channels/维度/encode 容量。
  - 手工码流语义：DIFF/LUMA/WIDE 边界值、LUMA_A/OP_A、FE 保持 L.a、RGBA 字面量、INDEX 预置槽与未初始化槽（RGB 归一化 A=0xFF）、预测器行首与 `U==UL`/`L==UL` 规则（按编译变体断言）、借助哈希碰撞构造验证 UP_RUN 与 RUN **不刷 cache**、编码器逐字节验证 RUN/LUMA/UP_RUN/OP_A/LUMA_A/WIDE/FE。
- **真实集回环**：perf14 `perf_driver` 对下列 6 个 manifest 的 256 条记录（71 RGB + 185 RGBA）执行 public+prealloc 编码/解码校验：**failures=0**（`results/bytes_summary.json` 中每个 manifest 的 failures 均为空；qoi_plus 的 own_public_ok/own_prealloc_ok 全为 1，二进制由 `build.sh` 从最终头文件重编译）。
- 未做：随机字节变异 fuzz、独立 Python 解码器、QEMU 运行（仅交叉编译）。

## 3. 压缩率（对上游 QOI C；全码流字节，含各自头/尾）

| manifest | items | QOI bytes | final AVG bytes | vs QOI | wins/ties/worse | AVG-Edge vs QOI | Edge wins |
|---|---:|---:|---:|---:|---|---:|---|
| rgb_full59 | 59 | 445,288,855 | 399,878,127 | **−10.198%** | 59/0/0 | −10.364% | 59/59 |
| rgb_strat | 12 | 67,372,146 | 57,400,706 | **−14.801%** | 12/0/0 | −14.942% | 12/12 |
| rgba_full148 | 148 | 54,569,269 | 41,389,261 | **−24.153%** | 147/0/1 | −24.267% | 148/148 |
| rgba_strat | 32 | 5,891,328 | 3,593,152 | **−39.010%** | 32/0/0 | −39.147% | 32/32 |
| bear_rgba | 1 | 287,187 | 245,956 | **−14.357%** | 1/0/0 | −16.068% | 1/1 |
| new4_rgba | 4 | 2,343,840 | 1,610,472 | **−31.289%** | 4/0/0 | −31.394% | 4/4 |
| **RGB 合计** | **71** | **512,661,001** | **457,278,833** | **−10.803%** | **71/0/0** | −10.966% | 71/71 |
| **RGBA 合计** | **185** | **63,091,624** | **46,838,841** | **−25.761%** | **184/0/1** | −25.884% | 185/185 |

目标核对（final AVG）：

- **RGB ≤−14%：未达**（合计 −10.803%；`rgb_full59` 仅 −10.198%，`rgb_strat` −14.801%）。AVG-Edge 也只到 −10.966%，说明差距是单遍 QOI-Plus RGB 语法本身的熵上限，不是预测器选择。71/71 逐项严格小于 QOI，但总字节目标仍差约 3.6%（需再省约 16.4 MB）。
- **RGBA ≤−24%：达标**（−25.761%）。
- **Bear 1/1 胜：达标**（245,956 vs 287,187，−14.357%）。
- **各 100% 逐项严格小：AVG 未达**，255/256 严格小，唯一失败项 **`r10a50`（120×120 RGBA，category=new_reaction_small）：21,740 B vs QOI 21,668 B，+72 B（+0.33%）**；AVG-Edge 为 256/256（185/185 RGBA）。逐项结果见 `results/bytes_per_item.csv`、`results/bytes_summary.json`。
- rgba_full148 失败清单：仅 `r10a50`（AVG +72 B）；RGB 无逐项失败（但总目标未达）。

## 4. 性能短筛（非最终；CPU11、public、3 轮×80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量，无 `-march=native`；`perf_event_open` 用户态 instructions/cycles；全部 **hw_ok=1、CPU 11**；无其他 perf_driver；loadavg `0.99/1.27/1.13` → `0.99/1.26/1.13`（环境快照 `results/environment.json`）。**非静默窗口、非最终验收证据。**

| manifest | label | op | MB/s | instr/B | cycles/B | 配对 MB/s vs qoi_c |
|---|---|---|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 404.22 | 18.31 | 9.74 | — |
| rgb_strat | qoi_c | decode | 540.59 | 12.77 | 7.37 | — |
| rgb_strat | **qoi_plus (final AVG)** | encode | 423.67 | **17.45** | 9.52 | **1.024** |
| rgb_strat | **qoi_plus (final AVG)** | decode | 516.97 | **11.80** | 7.81 | **0.952** |
| rgb_strat | qoi_plus_avg（同代码） | encode | 407.76 | 17.45 | 9.54 | 1.023 |
| rgb_strat | qoi_plus_avg（同代码） | decode | 526.14 | 11.80 | 7.64 | 0.973 |
| rgb_strat | qoi_plus_edge | encode | 406.05 | 20.47 | 9.62 | 1.019 |
| rgb_strat | qoi_plus_edge | decode | 473.11 | 13.82 | 8.64 | 0.874 |
| rgba_strat | qoi_c | encode | 995.09 | 9.48 | 4.09 | — |
| rgba_strat | qoi_c | decode | 1567.82 | 5.29 | 2.52 | — |
| rgba_strat | **qoi_plus (final AVG)** | encode | 1806.77 | **4.30** | 2.29 | **1.810** |
| rgba_strat | **qoi_plus (final AVG)** | decode | 1907.56 | **2.93** | 2.07 | **1.273** |
| rgba_strat | qoi_plus_avg（同代码） | encode | 1837.86 | 4.30 | 2.28 | 1.873 |
| rgba_strat | qoi_plus_avg（同代码） | decode | 1999.16 | 2.93 | 2.02 | 1.327 |
| rgba_strat | qoi_plus_edge | encode | 1490.35 | 4.72 | 2.69 | 1.547 |
| rgba_strat | qoi_plus_edge | decode | 1848.13 | 3.12 | 2.12 | 1.179 |

- 最终插件 `qoi_plus`（默认 AVG）达到 **编/解 4/4 ≥0.95× QOI**：RGB 编 1.024、解 0.952；RGBA 编 1.810、解 1.273。
- 冲刺 **≥1.00×：3/4**；RGB 解码 0.952（同代码 `qoi_plus_avg` 为 0.973）在 0.95 阈值附近波动，**不应当作静默窗口证据**；此前同选项复跑 RGB 解码配对值在 0.94–1.02 间波动，反映 3×80ms 短筛噪声，也说明 RGB 解码余量很小。
- 指令数层面（更稳定）：RGB 编 17.45 < QOI 18.31，RGB 解 11.80 < 12.77；RGBA 编 4.30 < 9.48，RGBA 解 2.93 < 5.29。RGB 解码 cycles/B 7.81 vs 7.37 仍略高，是余量不足的主因（上行预测读取/分支）。

## 5. 关键消融（AVG vs AVG-Edge；以及实现取舍）

预测器消融（同一语法/同一编码顺序，仅编译期 `QOI_PLUS_EDGE` 不同；两变体码流不互操作）：

| 指标 | AVG（final） | AVG-Edge | 差异 |
|---|---:|---:|---:|
| RGB 71 项总字节 | 457,278,833 | 456,443,011 | −835,822 B（−0.183%） |
| RGBA 185 项总字节 | 46,838,841 | 46,760,930 | −77,911 B（−0.166%） |
| RGBA 逐项胜 QOI | 184/185 | **185/185** | 修复 r10a50 |
| RGB 编 instr/B | 17.45 | 20.47 | +17.3% |
| RGB 解 instr/B | 11.80 | 13.82 | +17.1% |
| RGBA 编 instr/B | 4.30 | 4.72 | +9.8% |
| RGBA 解 instr/B | 2.93 | 3.12 | +6.5% |
| RGB 编/解 配对 MB/s | 1.024 / 0.952 | 1.019 / 0.874 | RGB 解码 Edge 失败 |
| RGBA 编/解 配对 MB/s | 1.810 / 1.273 | 1.547 / 1.179 | AVG 更快 |

选择：**AVG**。理由：Edge 只带回 0.18%/0.17% 总字节和 `r10a50` 一项，但使 RGB 解码配对降到 0.874（未达 4/4 ≥0.95）且各项指令数增加 6–17%；AVG 保住 4/4 速度门，RGBA 压缩率目标与 Bear 仍达标。若未来更看重 100% 逐项胜出，可评估只对 RGBA 采用 Edge（但 RGBA 解码速度会从 1.27–1.33× 降到 1.18×，并增加规范分支）。

实现取舍（无 B1 块核/B2R/转置，按方案 A 从零实现）：

- 编译期通道特化：`qp_encode_core`/`qp_decode_core` 用强制内联分派到 ch=3/4，常量化消除每像素通道分支；RGB 非末像素与上行读取用 4B 加载，末像素单独 3B；写路径 4B 重叠写（仅非末像素）+ RUN 的成对 32-bit 写。
- 哈希单乘 `((px^(px>>16))*0x45D9F3B)>>26`；编码按 RUN→UP_RUN→INDEX→差分阶梯；差分范围判定用打包无符号测试；解码按 b0 区间分派，INDEX 不刷 cache，UP_RUN 用 `memcpy` 非重叠拷贝。
- 与 200 行目标的冲突：上述编码热循环（含 RUN/UP_RUN 批扫、AVG/Edge 双版本、严格边界校验）在正常格式下计 339 行；进一步压行/宏化/逗号串行被明确禁止，故未做。若要 ≤200 行，建议在集成阶段决定删 WIDE_LUMA 或把部分校验/容器外移，并重新验收字节/速度。

## 6. 风险、限制与复现

**未达项/风险（如实）**

1. **行数**：339 counted > 200 目标；静态硬检 PASS 仅针对 lead 的 800/44KiB 上限口径。
2. **RGB 压缩率**：合计 −10.803%，未达 ≤−14%；`rgb_full59` −10.198%。单遍语法在 RGB 全量照片集上的熵不足；Edge 也只能到 −10.966%。
3. **RGBA 逐项**：AVG 唯一 `r10a50` +72 B；100% 严格小未达成（255/256）。
4. **RGB 解码速度**：仅 0.952×（同代码另一份 0.973×），在 0.95 阈值边缘，需静默窗口复核；RGB 解码 cycles/B 7.81 仍高于 QOI 7.37。
5. **性能非最终**：3 轮×80ms、非静默窗口，配对值受短筛噪声影响；无 95% CI；不能替代 `gate18`。
6. **格式互操作**：预测器是格式级选择（不写入码流）；AVG 与 AVG-Edge 流不可交叉解码；集成 `c99ref18` 只能采用一个默认（本报告建议 AVG=1 时 `QOI_PLUS_EDGE=0`），并需在规范正文写明。RGB 流状态 A 恒为 0xFF（INDEX 未初始化槽按 0,0,0,255 归一化）；RGBA 流 A 可为 0 并保留隐藏 RGB。
7. **测试边界**：未做随机单字节/多字节变异 fuzz、未做独立 Python 解码器交叉、未做 QEMU 运行（仅 aarch64 严格交叉编译）、未测 400M 像素极值真实分配；`qoi_plus_encode` 要求 `out_cap ≥ 12 + w*h*(ch+1)`（最坏上界），`qoi_plus_decode` 要求 `out_cap ≥ w*h*ch`。
8. **容器**：无 CRC/trailer，严格依赖恰好消费；对第三方解码器需要规范明确这些拒绝条件。

**复现（WSL，工作树根目录）**

```sh
bash research/qoi-next/exp18_rgb/build.sh          # 严格 C99/O2/ASan+UBSan/Edge/aarch64/插件/driver
python3 -B research/qoi-next/exp18_rgb/bench.py all  # verify（6 manifest×4 插件）+ CPU11 短筛 + 消融
python3 -B research/qoi-next/exp18_rgb/count_lines.py research/qoi-next/exp18_rgb/qoi_plus.h
# 单测：build-exp18-rgb/tests（AVG）、tests_edge、tests_san、tests_san_edge
```

产物：`qoi_plus.h`、`qoi_plus_plugin.c`（perf14 ABI：p14_mask=0x33、public/prealloc、无 workspace）、`tests/tests_qoi_plus.c`、`build.sh`、`bench.py`、`count_lines.py`、`results/bytes_summary.json|csv`、`results/bytes_per_item.csv`、`results/timing.json|csv`、`results/ablation.json|csv`、`results/environment.json`、`results/verify_runs.json`、`results/time_runs.json`、`results/logs/*`。

**下次建议**

1. 让 lead 先裁定 RGB 总字节目标与 800 行集成预算：若必须 −14%，在现有语法上需再加约 3.6% 的 RGB 熵压缩（例如更廉价 RGB 短码或 WIDE/INDEX 组合），并重新走字节+速度+行数三门槛；若放宽到“逐项胜 + RGBA/Bear 达标”，当前 AVG 已可进入集成验证（同时记录 −10.80% 的 RGB 总量事实）。
2. 行数：若要 ≤200，优先评估删除 WIDE_LUMA 或 RBG 专用校验外移，并量化字节损失；不要用压行/逗号串行。
3. 速度：RGB 解码只剩约 5–9% 余量，先做静默 `gate18` 复核；若不过，优先减少预测器上行读取（携带 U/UL 状态或减少重复 load）与分支（b0 分派按频率重排），再考虑为 RGB 单独减指令。
4. 正确性收口：集成时补独立 Python 解码器与 ≥10k 差分 fuzz；固定 AVG 预测器并冻结 `qoi_plus.h` SHA。
