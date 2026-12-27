# QOI Next 第十二轮：RGBA11 b8 两个负项逐块 / 逐 opcode 成本分析（r11a10、r11a23）

- 共享任务：`task-65`（`alpha-rgba12`）；Timeline tree：`tree-12baf26830d48f66`；分支 `feat-qoi-next`；基线提交 `c7fd824`。
- 写入范围：仅 `research/qoi-next/alpha-rgba12/` 与 ignored `bin/qoi-next-research/build-alpha-rgba12/`。未修改任何码字、压缩器、上游 RGBA11 源码或别家 scope；未 `git add/commit/stage`。
- **数据口径**：旧119项与 round11 新25项都是设计集，不是新留出；25项全部是本地软件随附/开源图形，没有自然透明照片或独立角色立绘。本报告只解释用户指定的两个负项（r11a10：80×80、K_RGBA=210、c256；r11a23：96×96、K_RGBA=29、lt64），不向其余23项或总体外推。raw 由 `newdata11` 恢复到 `build-round11-newdata/raw/<id>/rgba32.raw`，长度/SHA 与 tracked `r11_items.csv` 一致。
- **实际 vs 假设**：第1–4、6–8节的字节、位数、计数都来自实际完整码流或 byte-exact 重放；第5节把“若可逐像素 RUN”明确标为理论诊断计数器，不是现有格式能力，也不是本轮提出的新语法。没有性能/SIMD/CUDA 结论。

## 1. 实际核验（先核对，再分解）

未改动地重编译 `research/qoi-next/rgba11/rgba11_tool.cpp`（与 `qn_rgba11.hpp`、`FORMAT.md` 一起只读）；二进制 SHA-256 = `04a46a5e529f2e21e906c544c4702fdd24a9cc4421dd1eb786a04e6c81fbb586`，与 round11 冻结工具哈希一致，工具输出如下。

| 项 | raw bytes / SHA-256 | QOI RGBA32 实际 B / SHA-256 | b6 实际 B | **b8 实际 B / SHA-256** | b10 实际 B | b8−QOI |
|---|---|---|---:|---|---:|---:|
| r11a10 | 25,600 / `7eac8cb4143d9bc621319101c93a2c74248d4f8f4ff5cb62f6b203acbd20e41a` | 1,588 / `6b9274ad68706152bb3cc003e2e27d23f1fdd801e085ff15a9c6d2743423b380` | 1,695 | **1,672 / `824451cefda3909ee9e63cf915314be82afb421b05cad5b1e57cd81873b7716a`** | 1,667 | **+84 B** |
| r11a23 | 36,864 / `0463639ed04ea1fe09c946f12eee8122e471cacb2bd5c5c29b08116f4ca3b2ab` | 701 / `509f8a09d7f1321802cf796cf32ac541c830ed063ca2438581aa1287ff4bb3e2` | 797 | **798 / `0143c8a81512710872aac3dc043998b5b02a8764384f36bc7386c45b20703273`** | 798 | **+97 B** |

- b6/b8/b10 的完整流 SHA、字节数、`delta_bytes_vs_qoi` 与 tracked `r11_candidates_actual.csv` 逐项一致；QOI 字节/SHA 与 `r11_upstream_actual.csv` 一致。
- 对两项、四个 profile（0x04 base + b6/b8/b10）实际 encode→显式 profile decode→AUTO decode 全部精确回到 raw；r11a10/r11a23 的 b8 均 FAIL 于 QOI（即候选更大），b6/b10 也均为负。
- 另用独立 Python 模型逐字节重建了所有 10 条 QNC2 流和 2 条 QOI 流：**12/12 与真实工具输出完全相同**；C++ 工具 JSON stats 每一字段与模型相等，QOI 模型逐 opcode 解码也精确认回 raw。以下逐块/逐 opcode 账是以此验证过的重放为依据。
- base 0x04 仅作对照：r11a10=1,717 B（+129 B），r11a23=800 B（+99 B）。

## 2. 实际总账（全部按 bits；括号内为字节）

### 2.1 QOI RGBA32 实际账本（完整流）

r11a10：header 14 B=112 bit，payload 1,566 B=12,528 bit，end marker 8 B=64 bit，合计 **1,588 B=12,704 bit**。

| QOI opcode | 次数 | 总 bits | 总 bytes |
|---|---:|---:|---:|
| INDEX (8b) | 368 | 2,944 | 368 |
| DIFF (8b) | 7 | 56 | 7 |
| LUMA (16b) | 47 | 752 | 94 |
| RGB (32b) | 77 | 2,464 | 308 |
| RGBA (40b) | 122 | 4,880 | 610 |
| RUN (8b/op，1..62 重复像素/op) | 179 | 1,432 | 179 |
| 非 RUN word 合计 | 621 changed pixels | 11,096 | 1,387 |

r11a23：header 112 bit，payload 679 B=5,432 bit，end marker 64 bit，合计 **701 B=5,608 bit**。

| QOI opcode | 次数 | 总 bits | 总 bytes |
|---|---:|---:|---:|
| INDEX (8b) | 294 | 2,352 | 294 |
| LUMA (16b) | 2 | 32 | 4 |
| RGB (32b) | 4 | 128 | 16 |
| RGBA (40b) | 23 | 920 | 115 |
| RUN (8b/op) | 250 | 2,000 | 250 |
| 非 RUN word 合计 | 323 changed pixels | 3,432 | 429 |

两图 `DIFF` 在 r11a23 为 0；QOI RUN 覆盖的重复像素数=5,779（r11a10）与 8,893（r11a23），与 raw 中 `v==prev`（初始 prev=`0x000000FF`）的像素数完全相等。

### 2.2 候选 b8 / 0x24 实际格式账本

r11a10（H=7 B、CRC=4 B、payload 13,281 bit→1,661 B，pad=7 bit）合计 **13,376 bit=1,672 B**：

| 区段/操作 | 次数 | bits | bytes |
|---|---:|---:|---:|
| QNC2 header | 1 (7 B) | 56 | 7 |
| RUN 2-bit prefix（值01） | 175 codes | 350 | 43.75 |
| RUN 8-bit count_minus_1 | 175 codes | 1,400 | 175 |
| COPY_UP 3-bit 前缀 | 1 group | 3 | 0.375 |
| GW8 1-bit 前缀 | 9 groups | 9 | 1.125 |
| GW8 4×3-bit width codes | 9 groups | 108 | 13.5 |
| GW8 pixel-interleaved residual | 9 groups | 592 | 74 |
| MASK 3-bit 前缀 | 178 groups | 534 | 66.75 |
| MASK mask=1 位（changed） | 589 位 | 589 | 73.625 |
| MASK mask=0 位（repeat） | 835 位 | 835 | 104.375 |
| MASK words: INDEX 8b | 363 | 2,904 | 363 |
| MASK words: INDEX2 12b | 27 | 324 | 40.5 |
| MASK words: DIFF 8b | 7 | 56 | 7 |
| MASK words: LUMA 16b | 39 | 624 | 78 |
| MASK words: RGB 32b | 74 | 2,368 | 296 |
| MASK words: RGBA 40b | 54 | 2,160 | 270 |
| MASK words: REF17 17b | 25 | 425 | 53.125 |
| CRC32 trailer | 1 (4 B) | 32 | 4 |
| 末字节零补齐 | — | 7 | 0.875 |
| TAIL | 0 | 0 | 0 |
| **合计** | 800 groups | **13,376** | **1,672** |

r11a23（同样 H=7 B、CRC=4 B，payload 6,289 bit→787 B，pad=7 bit）合计 **6,384 bit=798 B**：

| 区段/操作 | 次数 | bits | bytes |
|---|---:|---:|---:|
| QNC2 header | 1 (7 B) | 56 | 7 |
| RUN 2-bit prefix | 262 codes | 524 | 65.5 |
| RUN 8-bit count_minus_1 | 262 codes | 2,096 | 262 |
| COPY_UP 3-bit 前缀 | 109 groups | 327 | 40.875 |
| GW8 1-bit 前缀 | 1 group | 1 | 0.125 |
| GW8 width codes | 1 group | 12 | 1.5 |
| GW8 residual | 1 group（四宽均0） | 0 | 0 |
| MASK 3-bit 前缀 | 85 groups | 255 | 31.875 |
| MASK mask=1 位（changed） | 213 位 | 213 | 26.625 |
| MASK mask=0 位（repeat） | 467 位 | 467 | 58.375 |
| MASK words: INDEX 8b | 184 | 1,472 | 184 |
| MASK words: INDEX2 12b | 1 | 12 | 1.5 |
| MASK words: LUMA 16b | 2 | 32 | 4 |
| MASK words: RGB 32b | 3 | 96 | 12 |
| MASK words: RGBA 40b | 17 | 680 | 85 |
| MASK words: REF17 17b | 6 | 102 | 12.75 |
| CRC32 trailer | 1 (4 B) | 32 | 4 |
| 末字节零补齐 | — | 7 | 0.875 |
| TAIL | 0 | 0 | 0 |
| **合计** | 1,152 groups | **6,384** | **798** |

**模式/常量汇总（实际）**：

| 项 | r11a10 | r11a23 |
|---|---:|---:|
| groups（=W×H/8） | 800 | 1,152 |
| RUN groups / codes / bits | 612 / 175 / 1,750 | 957 / 262 / 2,620 |
| COPY_UP groups / bits | 1 / 3 | 109 / 327 |
| GW8 groups / bits | 9 / 709 | 1 / 13 |
| MASK groups / bits（b8） | 178 / 10,819 | 85 / 3,329 |
| raw tail pixels / tail bits | 0 / 0 | 0 / 0 |
| changed pixels / of which emitted in MASK | 621 / 589 | 323 / 213 |
| internal picks inside GW8/COPY_UP（不写入流） | 32 | 110 |
| header / CRC / padding | 7 B / 4 B / 7 bit | 7 B / 4 B / 7 bit |

b6/b8/b10 的模式（每个 8-pixel group 的 mode 决策）在两图上都**逐块完全相同**；变化只在 MASK 中选出的词及其位数。r11a10：base1717→b6 1695→b8 1672→b10 1667 B（MASK bits 11182→11008→10819→10781）；r11a23：base800→b6 797→b8 798→b10 798 B（MASK bits 3349→3327→3329→3331）。完整字段见 [`results/profile_summary.csv`](results/profile_summary.csv)、[`results/profile_t2_savings.csv`](results/profile_t2_savings.csv)、[`results/format_ledger.csv`](results/format_ledger.csv)。

## 3. b8 净差距的精确可加桥（核心结果）

定义（对每图，单位 bits）：

- `W_qoi` = QOI 所有非 RUN word 的实际总位数（11,096 / 3,432）；`Q_run` = QOI RUN 实际总位数（1,432 / 2,000）。`P_qoi=W_qoi+Q_run`（12,528 / 5,432）。
- `W_pick` = 对**所有 changed pixels**（621 / 323，包含在 GW8/COPY_UP 组内部计算但不写入流的32/110个 picks）选用候选码字后的位数和（9,588 / 3,274）。
- **分组代价 `G`** = 候选实际 payload − (`W_pick` + `Q_run`)：r11a10 `13281−(9588+1432)=2261`；r11a23 `6289−(3274+2000)=1015`。这一步把“保留 QOI 式逐像素 RUN 字节、所有 changed pixel 发自己的候选词”作为记账基线，再测实际整组模式替代它的净变化。
- **词替换节省 `S=W_qoi−W_pick`**：1,508 / 158。于是 `P_cand−P_qoi = G − S = 753 / 857 bit`；再加 QNC2 相对 QOI 的 header/CRC/末字节补齐差 `−81 bit`，得到总差距 `672 / 776 bit = 84 / 97 B`。
- 对每个 repeat pixel，把 QOI RUN 的 8 bit 按该 RUN opcode 覆盖的 n 个像素均摊 `8/n`（例如 n=62 时 0.129 bit/px）；所有 `Q_run` 恰好分配完。因此 `G` 的拆分是精确可加、与分配习惯无关的；逐块表另给 opcode-start 分配作为敏感性对照。

### 3.1 r11a10：QOI 12,704 bit → b8 13,376 bit，净 +672 bit（+84 B）

| 项 | bits | bytes | 占净差距 |
|---|---:|---:|---:|
| **MASK 改变侧组开销**（3-bit prefix×178=534 + mask=1×589） | **+1,123.000** | +140.375 | +167.11% |
| **RUN 模式净超 QOI RUN 份额**（1,750 − 1,029.117） | **+720.883** | +90.110 | +107.27% |
| **MASK 内重复 mask=0 位 − 其 QOI RUN 份额**（835 − 381.754539） | **+453.245** | +56.656 | +67.45% |
| GW8 净变化（709 − picks719 − QOI份额17.128438） | −27.128 | −3.391 | −4.04% |
| COPY_UP 净变化（3 − picks8 − QOI份额4） | −9.000 | −1.125 | −1.34% |
| 词替换总节省（REF17 / INDEX2 对 QOI word，反号计为 offset） | **−1,508.000** | −188.500 | −224.40% |
| 其中：REF17 保留 32 picks（40→17 bit，各−23） | −736 | −92.000 | |
| 其中：INDEX2 替代 REF17 15 picks（40→12，各−28） | −420 | −52.500 | |
| 其中：INDEX2 替代 RGBA 10 picks（40→12，各−28） | −280 | −35.000 | |
| 其中：INDEX2 替代 RGB 3 picks（32→12，各−20） | −60 | −7.500 | |
| 其中：INDEX2 替代 LUMA 3 picks（16→12，各−4） | −12 | −1.500 | |
| Header 差：QNC2 7 B − QOI 14 B | −56 | −7.000 | |
| CRC 4 B − QOI end marker 8 B | −32 | −4.000 | |
| 末字节补齐 +7 bit | +7 | +0.875 | |
| 常量/补齐小计 | −81 | −10.125 | −12.05% |
| **合计** | **+672** | **+84** | **100%** |

校核：payload 桥 12,528 −1,508 +2,261 =13,281 bit；加 header56+CRC32+pad7 =13,376 bit。正成本项共 2,297.128 bit，负抵消项共 1,625.128 bit，净672 bit。**单个正项占比可超过100%，因为词替换、GW8、COPY_UP、容器常量形成大额抵消。**

### 3.2 r11a23：QOI 5,608 bit → b8 6,384 bit，净 +776 bit（+97 B）

| 项 | bits | bytes | 占净差距 |
|---|---:|---:|---:|
| **RUN 模式净超 QOI RUN 份额**（2,620 − 1,565.030822） | **+1,054.969** | +131.871 | +135.95% |
| **MASK 改变侧组开销**（3-bit prefix×85=255 + mask=1×213） | **+468.000** | +58.500 | +60.31% |
| **MASK 内重复 mask=0 位 − 其 QOI RUN 份额**（467 − 183.431339） | **+283.569** | +35.446 | +36.54% |
| GW8 净变化（13 − picks8 − QOI份额0.903226） | +4.097 | +0.512 | +0.53% |
| COPY_UP 净变化（327 − picks872 − QOI份额250.634613） | **−795.635** | −99.454 | −102.53% |
| 词替换总节省（反号 offset） | **−158.000** | −19.750 | −20.36% |
| 其中：REF17 保留 6 picks（40→17，各−23） | −138 | −17.250 | |
| 其中：INDEX2 替代 RGB 1 pick（32→12，各−20） | −20 | −2.500 | |
| Header 差 −56 / CRC−end −32 / pad +7 = 常量小计 | −81 | −10.125 | −10.44% |
| **合计** | **+776** | **+97** | **100%** |

校核：payload 5,432 −158 +1,015 =6,289 bit；加 88+pad7=95 bit 得6,384 bit。正成本项1,810.635 bit，负抵消项1,034.635 bit，净776 bit。

### 3.3 emitted-only 复核（不要把内部 picks 的假设节省当成全部实际写入）

| 项 | r11a10 | r11a23 |
|---|---:|---:|
| 实际写入 MASK 的 changed words 数 | 589 | 213 |
| 这些像素的 QOI word bits → 候选候选 bits | 10,144 → 8,861（省1,283） | 2,552 → 2,394（省158） |
| 未写入的内部 changed picks 数 | 32 | 110 |
| 内部 picks 的 QOI word bits → 候选候选 bits | 952 → 727（省225） | 880 → 880（省0） |
| 全部 picks 词替换节省 | 1,508 | 158 |

**可证事实**：在这两图上，b8 的实际词成本（含 REF17/INDEX2）低于 QOI 在相同 changed pixels 上的旧词成本；“候选 literal 发得比 QOI 更多”不是净负的原因。内部 picks 只用于选模式和状态/成本比较，不写入流；桥中的 `-1508` 是全 picks 的记账基线差值，而 `+2261` 的分组代价把内部 picks 的基线替换也一并计入，两个数字相加才是真实 payload 差。实际 MASK 词节省是 r11a10 的1,283 bit与 r11a23的158 bit。

## 4. ① QOI 逐像素 RUN（1..62） vs 候选整组 8 像素 RUN

### 4.1 覆盖与总码数

| 指标 | r11a10 | r11a23 |
|---|---:|---:|
| raw 中 `v==prev` 的重复像素（=全部 QOI RUN 覆盖像素） | 5,779 | 8,893 |
| 极大连续重复段（maximal repeat runs）数 | 150 | 177 |
| QOI RUN opcodes / bits（8 bit/op，1..62 像素/op） | 179 / 1,432 | 250 / 2,000 |
| QOI RUN opcode 跨行数 | 60 | 95 |
| 候选 RUN groups / 覆盖像素 | 612 / 4,896（84.72%） | 957 / 7,656（86.09%） |
| 候选 RUN codes / bits（10 bit/code=2-bit prefix+8-bit count−1） | 175 / 1,750 | 262 / 2,620 |
| 候选 RUN 未覆盖的重复像素 | **883（15.28%）** | **1,237（13.91%）** |
| ↳ 落在 MASK 的 mask=0 位 | 835 | 467 |
| ↳ 落在 GW8 的重复像素 | 41（其实际残差位合计303 bit，不含组头/宽度码） | 7（该组 residual=0） |
| ↳ 落在 COPY_UP 的重复像素 | 7（1组，组成本3 bit） | 763（109组，组成本327 bit） |
| 按整段 RUN 码单独比：候选 RUN bits − QOI RUN bits（覆盖不完整，仅码账） | 1,750−1,432=**+318** | 2,620−2,000=**+620** |
| 其中候选 RUN 码更便宜的段 / 相等的段 / 更贵的段 | 49 / 0 / 101 | 24 / 0 / 153 |
| 完全被候选 RUN 覆盖的段数（lost=0） | **0**（0 px） | 5（248 px；QOI56 bit→候选90 bit） |
| 有≥1个候选 RUN 组的段数 / 完全没有 RUN 组的段数 | 129 / 21（103 px，QOI168 bit） | 167 / 10（76 px，QOI80 bit） |

注意“RUN 码账 +318/+620”只比较 QOI 对整段重复的 RUN 字节与候选实际写出的 RUN 码；候选还有883/1,237个重复像素没进 RUN、要在别的模式付账，所以它小于第3节按“覆盖到的重复像素的 QOI RUN 份额”计算的 RUN 净成本 `+720.883/+1,054.969`。两个口径都在表中标明，不能混用。

QOI RUN 长度分布（实际 opcodes；长度即重复像素数）：

| 长度范围 | r11a10 codes / pixels / bits | r11a23 codes / pixels / bits |
|---|---:|---:|
| 1–7 | 21 / 71 / 168 | 21 / 49 / 168 |
| 8–15 | 30 / 380 / 240 | 31 / 439 / 248 |
| 16–31 | 16 / 410 / 128 | 93 / 2,403 / 744 |
| 32–62（含满62） | 112 / 4,918 / 896 | 105 / 6,002 / 840 |
| 合计 | 179 / 5,779 / 1,432 | 250 / 8,893 / 2,000 |

候选 RUN codes 的 `n_groups` 分布：r11a10 = {1:5, 2:96, 3:7, 4:34, 6:4, 8:28, 10:1}（最大10组=80 px/code）；r11a23 = {1:66, 2:100, 3:14, 4:17, 5:12, 6:9, 7:12, 11:1, 12:31}（最大12组=96 px/code）。**两图均远未触及256组/码的上限（单段最多覆盖196组），因此额外 RUN 码全部来自行尾强制 flush，而不是256上限。** 完整 opcode/分段见 [`results/qoi_run_ops_r11a10.csv`](results/qoi_run_ops_r11a10.csv)、[`results/qoi_run_ops_r11a23.csv`](results/qoi_run_ops_r11a23.csv)、[`results/candidate_run_codes_r11a10.csv`](results/candidate_run_codes_r11a10.csv)、[`results/candidate_run_codes_r11a23.csv`](results/candidate_run_codes_r11a23.csv)、[`results/run_length_hist.csv`](results/run_length_hist.csv)。

### 4.2 逐段例证（完整327段见 [`results/run_attribution_b8.csv`](results/run_attribution_b8.csv)）

`run_only` 是“候选该段的 RUN 码总位数 − QOI 该段的 RUN 码总位数”；它是 RUN 码会计，不包含 lost 重复像素在 MASK/GW8/COPY_UP 中的费用（该费用在第3/5节）。像素/坐标均为0-based。

| 图/run_id | 像素区间；起止 (y,x) | 重复像素 L | QOI codes→bits | 候选 RUN groups/codes→bits | 覆盖 px / lost（角色） | run_only Δ | 说明 |
|---|---|---:|---:|---:|---|---:|---|
| r11a10 #22 | p882–958；(11,2)→(11,78) | 77 | 2→16 | 8 / 1→10 | 64 / 13（MASK0 13） | **−6** | QOI 77重复需2个8b码；候选1个10b码覆盖8组，但13个头尾重复落MASK0，10+13=23b，直接合计比QOI16b仍多7b |
| r11a10 #1 | p18–62；(0,18)→(0,62) | 45 | 1→8 | 4 / 1→10 | 32 / 13（MASK0 7、GW8 6） | **+2** | 典型长度<62：QOI一个8b RUN byte，候选一个10b码且覆盖不全 |
| r11a10 #121 | p4937–5039；(61,57)→(62,79) | 103 | 2→16 | 12 / 2→20 | 96 / 7（MASK0 7） | **+4** | 跨行：若允许跨行只需1个码（见第6节），实际2码多10b |
| r11a10 #4 | p153–166；(1,73)→(2,6) | 14 | 1→8 | 0 / 0→0 | 0 / 14（COPY_UP7、MASK0 7） | −8（仅因没发RUN码，不代表省8b） | 短段跨行，无完整对齐组；费用在COPY_UP/MASK |
| r11a23 #0 | p1–1581；(0,1)→(16,45) | 1,581 | 26→208 | 196 / 17→170 | 1,568 / 13（MASK0 6、GW8 7） | **−38** | 超长段：候选17个10b码比QOI26个8b码省38b；但行切分额外16码=160b（见第6节） |
| r11a23 #176 | p7661–9215；(79,77)→(95,95) | 1,555 | 26→208 | 194 / 17→170 | 1,552 / 3（MASK0 3） | **−38** | 同上，行切分额外16码 |
| r11a23 #12 | p2073–2149；(21,57)→(22,37) | 77 | 2→16 | 8 / 2→20 | 64 / 13（MASK0 6、COPY_UP7） | **+4** | 2个码因跨行；7个重复由COPY_UP一并3b处理 |
| r11a23 #147 | p6969–6990；(72,57)→(72,78) | 22 | 1→8 | 1 / 1→10 | 8 / 14（COPY_UP7、MASK0 7） | **+2** | 同段1个完整组+两侧不完整重复 |

**为什么总体 RUN 仍贵**：两图QOI RUN码分别占1,432/2,000 bit（每重复像素平均0.248/0.225 bit），候选10b/RUN码且只覆盖整对齐组，平均每个被覆盖的重复像素花费0.357/0.342 bit；覆盖不到的部分还要另付mask/literal/残差。只有超长段（QOI需要多个62上限的RUN byte）候选RUN码才明显便宜（两图合计49+24段）。

## 5. ② 不足完整组的重复落在 MASK 的额外成本 vs 可逐像素 RUN 理论

### 5.1 MASK 的实际组成与相对逐像素RUN基线的超额

| 指标（bits，除计数） | r11a10 | r11a23 |
|---|---:|---:|
| MASK groups | 178 | 85 |
| MASK changed pixels（mask=1） / emitted words | 589 / 8,861 | 213 / 2,394 |
| MASK repeats（mask=0） | 835 | 467 |
| MASK 实际总 bits = 3×groups + mask=1 + mask=0 + words | 534+589+835+8,861=**10,819** | 255+213+467+2,394=**3,329** |
| 同批 changed picks 的 QOI word bits | 10,144 | 2,552 |
| 同批 repeated pixels 的 QOI RUN 均摊份额（8/n） | 381.754539 | 183.431339 |
| 记账基线 = emitted picks + 重复的QOI RUN份额 | 9,242.754539 | 2,577.431339 |
| **MASK 相对基线的超额** | **+1,576.245461** | **+751.568661** |
| ↳ 重复侧：mask=0位 − QOI RUN份额 | **+453.245461（835−381.754539）** | **+283.568661（467−183.431339）** |
| ↳ 改变侧组开销：3×groups + mask=1 | **+1,123** | **+468** |
| 实际 emitted words 相对 QOI同批words | **−1,283（更省）** | **−158（更省）** |

因此“不足完整组的重复落MASK”的直接代价不是literal更贵，而是：① 每个这样的重复像素付1个mask=0位，而QOI只需按其较长的RUN字节均摊（r11a10 835 vs 381.755；r11a23 467 vs 183.431，分别多453.245/283.569 bit）；② 夹带这些短重复的MASK组还必须付prefix+mask位和changed词（尽管词本身比QOI省）。在GW8中的lost repeats，r11a10实际写出的残差位合计303bit（41个重复；组头/宽度分摊未计），r11a23为7个重复、所在GW8 residual=0；COPY_UP中的lost repeats则被3bit/组一次覆盖（r11a10 7个/1组，r11a23 763个/109组）。

### 5.2 若允许 QOI 式逐像素 RUN 的理论对照（仅诊断，不是实际格式）

理论模型：保留候选对全部 changed pixels 已选择的码字（`W_pick`），把所有重复像素改按 QOI 实际的最大连续段 / ≤62 / 8-bit RUN 规则计费（恰等于实际 QOI 的 `Q_run`），不写 MASK prefix/mask 位，不强制整8组。它是“候选码字 + QOI逐像素RUN”的混合计数器，不是本轮的码流、不实现、不算新语法。

| 指标 | r11a10 | r11a23 |
|---|---:|---:|
| 候选全 picks `W_pick` | 9,588 | 3,274 |
| QOI RUN `Q_run` | 1,432 | 2,000 |
| 理论混合 payload bits（=W_pick+Q_run） | **11,020**（1,377.5 B） | **5,274**（659.25 B） |
| 实际候选 b8 payload bits | 13,281（1,660.125 B） | 6,289（786.125 B） |
| 实际 − 理论 = 分组代价 G | **+2,261 bit = +282.625 B** | **+1,015 bit = +126.875 B** |
| 理论混合 payload 相对 QOI payload（只计词替换节省 S） | −1,508 bit（−188.5 B） | −158 bit（−19.75 B） |

按5.1，MASK路径本身相对逐像素基线的超额是r11a10 1,576.245 bit、r11a23 751.569 bit；其余分组超额主要来自 RUN 模式（+720.883 / +1,054.969），被 GW8/COPY_UP 的小额负项部分抵消（见第3节）。**所有这些都是假设性的可逆诊断数字；不能据此声称现有b8可少282.625/126.875 B，也不能声称新语法可行/已验证。**

## 6. ③ 行边界截断连续重复的代价

- 两图宽度80/96均被8整除；实际 `raw_tail_pixels=0`、`tail_bits=0`；groups=800/1,152=W×H/8。短尾因素确实排除。
- **覆盖损失为0（纯行边界效应）**：因为W%8=0，线性8像素组边界与每行组边界重合；我们逐像素核对，按线性全局8组包含于重复段得到的组集合与候选实际 RUN groups 完全相同（612/612、957/957）。所以lost883/1,237全部来自段首尾不足8的对齐部分或短段（以及落在GW8/COPY_UP的重复），不是行边界把完整组切坏。
- **但候选RUN码不能跨行**（实测所有候选 RUN code `rows_spanned=1`），每行尾强制flush；QOI RUN byte可跨行（实际跨行QOI RUN opcode 60/95个）。

| 行边界代价（仅候选RUN码；非实际格式改动） | r11a10 | r11a23 |
|---|---:|---:|
| 有RUN组的极大重复段数 | 129 | 167 |
| 若RUN可跨行、每段1码（所有段覆盖组数≤256）时的最少码数 | 129 | 167 |
| 实际候选 RUN codes | 175 | 262 |
| **额外因行flush的码数 / bits** | **46 / 460** | **95 / 950** |
| 额外码占候选RUN bits | 26.29% | 36.26% |
| 额外码相当于净差距 | +460/672=**68.45%** | +950/776=**122.42%** |
| 跨行（rows>1）重复段：段/像素；QOI bits；候选bits；覆盖/丢失 | 60段/1,774px；QOI488；候选940；覆盖1,552/丢222 | 65段/5,793px；QOI1,008；候选1,600；覆盖5,376/丢417 |
| 单行段：段/像素；QOI bits；候选bits；覆盖/丢失 | 90段/4,005px；QOI944；候选810；覆盖3,344/丢661 | 112段/3,100px；QOI992；候选1,020；覆盖2,280/丢820 |
| 最长的两例 | #121 L103：QOI16→候选20，覆盖96/丢7，extra1码 | #0 L1581：QOI208→候选170，覆盖1,568/丢13，extra16码；#176 L1555：QOI208→候选170，丢3，extra16码 |

若**假设**允许RUN码跨行（仅诊断，不存在此实际格式）：r11a10候选RUN bits可由1,750降到129×10=1,290（−460）；r11a23由2,620降到167×10=1,670（−950）。相对QOI对已覆盖重复的份额1,029.117/1,565.031，RUN净项仍为+260.883/+104.969 bit；即行切分解释约460/950 bit成本，但即使去掉它，候选整组RUN 10b/码相对QOI逐像素RUN份额仍有正差，且lost重复、MASK头等仍存在。

## 7. ④ 64槽颜色表 / hint 冲突，t2 / INDEX2 / REF17 实际命中与扩表帮助小的原因

### 7.1 哈希空间占用与冲突（按唯一值，不是频次相关）

| 图；空间 | distinct values | 槽/桶总数 | occupied | multi-value slots | 多值槽里的值数 | 单槽最多值 |
|---|---:|---:|---:|---:|---:|---:|
| r11a10 color64（RGBA，qoi_slot） | 210 | 64 | 63 | 58 | 205 | 6 |
| r11a10 hint64（RGB key） | 181 RGB | 64 | 63 | 57 | 175 | 7 |
| r11a10 t2 b6 / b8 / b10 | 210 | 64 / 256 / 1024 | 63 / 156 / 201 | 60 / 44 / 9 | 207 / 98 / 18 | 7 / 5 / 2 |
| r11a23 color64（RGBA） | 29 | 64 | 27 | 2 | 4 | 2 |
| r11a23 hint64（RGB key） | 22 RGB | 64 | 18 | 3 | 7 | 3 |
| r11a23 t2 b6 / b8 / b10 | 29 | 64 / 256 / 1024 | 25 / 28 / 29 | 4 / 1 / 0 | 8 / 2 / 0 | 2 / 2 / 1 |

r11a10是210色、64槽的高冲突图：58/64槽承载多值，205/210色在冲突槽；其三个最高频色也都与其它色共享槽（`0000004d`:slot15/2色、`ffffff00`:slot49/5色、`555753ff`:slot44/3色）。r11a23只有29色/64槽，槽冲突极少。完整表 [`results/hash_collision_summary.csv`](results/hash_collision_summary.csv)、每色 [`results/color_frequency.csv`](results/color_frequency.csv)。

### 7.2 高频色与直接命中（b8 全 picks；高频色未必 t2 eligible）

r11a10 前10高频：

| value RGBA hex | pixels (%) | changed | slot（该槽颜色数） | INDEX8 | INDEX2 | REF17 final | t2 hit | t2 eligible | collision miss / cold miss | QOI word bits→final |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0000004d | 4,130 (64.53%) | 80 | 15（2） | 78 | 1 | 1 | 76 | 1 | 1 / 1 | 704→653 |
| ffffff00 | 184 (2.88%) | 24 | 49（5） | 22 | 1 | 0 | 23 | 1 | 1 / 1 | 256→228 |
| 555753ff | 135 (2.11%) | 75 | 44（3） | 73 | 1 | 0 | 73 | 1 | 1 / 1 | 656→636 |
| edededff | 78 (1.22%) | 8 | 24（2） | 7 | 0 | 0 | 6 | 0 | 1 / 0 | 88→88 |
| dededeff | 68 (1.06%) | 4 | 55（6） | 3 | 0 | 0 | 3 | 0 | 1 / 0 | 56→56 |
| ddddddff | 64 (1.00%) | 2 | 40（3） | 1 | 0 | 0 | 1 | 0 | 1 / 0 | 16→16 |
| e3e3e3ff | 43 (0.67%) | 4 | 2（2） | 3 | 0 | 0 | 3 | 0 | 0 / 1 | 56→56 |
| ecececff | 43 (0.67%) | 4 | 9（3） | 3 | 0 | 0 | 2 | 0 | 1 / 0 | 56→56 |
| e4e4e4ff | 42 (0.66%) | 3 | 17（1） | 2 | 0 | 0 | 2 | 0 | 0 / 1 | 48→48 |
| e8e8e8ff | 42 (0.66%) | 3 | 13（2） | 2 | 0 | 0 | 2 | 0 | 1 / 0 | 48→48 |

r11a23 前8高频：

| value RGBA hex | pixels (%) | changed | slot（该槽颜色数） | INDEX8 | INDEX2 | REF17 final | t2 hit | t2 eligible | collision miss / cold miss | QOI word bits→final |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 00000000 | 5,858 (63.56%) | 65 | 0（1） | 65 | 0 | 0 | 65 | 0 | 0 / 0 | 520→520 |
| 5c626eff | 2,842 (30.84%) | 87 | 53（1） | 86 | 0 | 1 | 86 | 0 | 0 / 1 | 728→705 |
| f4f7fbff | 368 (3.99%) | 24 | 1（1） | 23 | 0 | 0 | 23 | 0 | 0 / 1 | 200→200 |
| 5c626ed5 | 18 (0.20%) | 18 | 39（1） | 17 | 0 | 0 | 17 | 0 | 0 / 1 | 176→176 |
| 5d636ef5 | 14 (0.15%) | 14 | 15（1） | 13 | 0 | 0 | 13 | 0 | 0 / 1 | 144→144 |
| 5e636e5f | 14 (0.15%) | 14 | 32（1） | 13 | 0 | 0 | 13 | 0 | 0 / 1 | 144→144 |
| 6167732a | 14 (0.15%) | 14 | 25（2） | 13 | 0 | 0 | 13 | 0 | 0 / 1 | 144→144 |
| 6666800a | 14 (0.15%) | 14 | 30（1） | 13 | 0 | 0 | 13 | 0 | 0 / 1 | 144→144 |

**关键事实**：两图最高频色绝大多数都先落入旧64槽 INDEX8（r11a10第1高频 t2 hit 76次但只有1次 eligible；r11a23 00000000 65次t2 hit全部eligible=0、5c626eff 86次t2 hit全部eligible=0、f4f7fbff 23次全不eligible）。r11a23唯一 eligible 的是仅4像素的冷门色 `6c737dff`（slot35与`e9ecf1ff`两像素冲突；旧词RGB32→INDEX2 12b，省20bit）。

### 7.3 颜色表状态：INDEX8 命中 / 冲突重写 / 冷槽（b8，互斥划分）

| 状态 | r11a10 changed / QOI word bits / final pick bits / 省 | r11a23 changed / QOI word bits / final pick bits / 省 |
|---|---:|---:|
| INDEX8 旧色槽命中 | 368 / 2,944 / 2,944 / 0（t2 hit357，eligible0） | 294 / 2,352 / 2,352 / 0（t2 hit294，eligible0） |
| collision miss（槽曾被别的色占用，重写） | 190 / 6,080 / 4,940 / **1,140**（t2 hit=eligible=31，全部INDEX2 final31） | 3 / 104 / 84 / **20**（t2 hit=eligible=1，INDEX2 final1） |
| cold miss（该槽尚未写） | 63 / 2,072 / 1,704 / **368**（t2 hit0；REF17 16个省23 each） | 26 / 976 / 838 / **138**（t2 hit0；REF17 6个） |
| 合计 | 621 / 11,096 / 9,588 / 1,508 | 323 / 3,432 / 3,274 / 158 |

**解读**：r11a10的旧64槽表冲突重写事件190个像素花掉QOI word 6,080bit（占全部QOI words的54.8%），候选靠REF17/INDEX2省1,140bit；新t2的31个eligible命中全部来自这些 collision miss，没有一个来自INDEX8命中或cold miss。r11a23只有3个collision miss、26个cold miss，全部t2 eligible仅1个；其大头的294个changed像素已是INDEX8（占91.0%），t2无论多大都替换不了8b旧词。

### 7.4 hint / REF17 实际收益与冲突

| 项 | r11a10 | r11a23 |
|---|---:|---:|
| QOI RGBA literal（A变化且旧表未命中） | 122 | 23 |
| 旧 best=REF17（hint的color[h].RGB匹配） | 47（其中默认/冷匹配1，warm46） | 6（cold0） |
| 最终 REF17（all picks） | 32（emitted25 + internal7） | 6（emitted6） |
| oldbest REF17 被 INDEX2 替代 | 15 | 0 |
| 最终 RGBA 字面量（all picks） | 65 | 17 |
| REF17保留的QOI word节省（40→17, 23 each） | 32×23=736 bit | 6×23=138 bit |
| hint64多值key（最大同key值数） | 57 keys multi，max7 | 3 keys multi，max3 |

hint key只按RGB `(3R+5G+7B)&63`，A不同但RGB相同的像素才可能REF17；A变化像素在r11a10有122、r11a23仅23。r11a10 hint warm/cold命中47/122=38.5%，省下1,081 bit（若INDEX2再从REF17 oldbest替换15个，则QOI RGBA40→新12共省28×15，其中REF17本身的贡献23×15与INDEX2的额外5×15可分开看）；r11a23 6/23=26.1%，省138bit。hint冲突（尤其r11a23 key0有000000/5c626e/808080三RGB）使其余A变化像素仍发RGBA40；这是旧hint通道的容量限制，**不是**增大t2能修的对象（t2的eligible全来自旧词>INDEX2的像素）。

### 7.5 分档实际：为什么扩大第二表帮助小

| 图 | profile | 总B | vs QOI | payload bits | t2 hits | old8 hits | eligible | INDEX2 emitted / internal | 词替换省 bits vs QOI words | 分组代价 bits |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| r11a10 | base0x04 | 1717 | +129 | 13,644 | 0 | 0 | 0 | 0 / 0 | 1,081（全REF17） | 2,197 |
| r11a10 | b6 | 1695 | +107 | 13,470 | 339 | 324 | 15 | 13 / 2 | 1,267 | 2,209 |
| r11a10 | **b8** | **1672** | **+84** | **13,281** | **388** | **357** | **31** | **27 / 4** | **1,508** | **2,261** |
| r11a10 | b10 | 1667 | +79 | 13,243 | 402 | 363 | 39 | 35 / 4 | 1,538 | 2,253 |
| r11a23 | base0x04 | 800 | +99 | 6,309 | 0 | 0 | 0 | 0 / 0 | 138（全REF17） | 1,015 |
| r11a23 | b6 | 797 | +96 | 6,287 | 289 | 288 | 1 | 1 / 0 | 160 | 1,015 |
| r11a23 | **b8** | **798** | **+97** | **6,289** | **295** | **294** | **1** | **1 / 0** | **158** | **1,015** |
| r11a23 | b10 | 798 | +97 | 6,291 | 295 | 294 | 1 | 1 / 0 | 156 | 1,015 |

- r11a10：b6→b8 t2 hits +49、eligible +16、实际写 INDEX2 +14（13→27），词替换再多省241bit；但分组代价反增52bit（部分块GW8/MASK权衡/新词长度变化），净 payload −189bit，bytes −23。b8→b10 hits仅+14、eligible+8、实际写+8（27→35），词替换只再多省30bit，分组改善8bit，净 payload −38bit，bytes只−5（含pad）。**收益递减非常直接：b8时388次t2命中里357次（92.0%）是已经更短的旧8b词；b10时402次里363次（90.3%）仍是旧8b。**
- r11a23：唯一eligible的`6c737dff` INDEX2 在b6/b8/b10分别为10/12/14bit，因此该词省22/20/18bit；其他所有词和分组代价完全不变，payload 6,287→6,289→6,291bit。b6因payload少2bit且pad少（1 vs7）比b8小1B；b8→b10 payload再多2bit但pad由7→5，字节同为798。**增大表在此图明确不改善，甚至逐bit变差。**
- t2直接映射冲突：r11a23 b10已经29色占29桶、零冲突，仍只有1个eligible；r11a10 b10也有201/1024桶、仅9个多值桶/18色冲突，eligible仍只有39。故主要限制不是桶冲突/表容量，而是选择规则：仅当`t2[idx]==v`且`4+b < 旧best位数`才替代；旧INDEX8/DIFF8永远8bit胜出（两图t2命中中旧DIFF8命中为0，全部是INDEX8），并且大量高频色早已在INDEX8直接命中。
- 备注：r11a23 b8 t2 hits295 vs seen_before294；多出的1次是零初始槽0对v=0的合法命中，但该像素旧INDEX8=8b更短，所以eligible仍1；不改变任何实际节省。

## 8. 逐块对齐、模式签名与前几大成本来源

- 块编号0-based：`block = y×(W/8)+g`，覆盖像素 `[p0,p1] = [block×8, block×8+7]`；逐块表 [`results/blocks_r11a10_b8.csv`](results/blocks_r11a10_b8.csv)、[`results/blocks_r11a23_b8.csv`](results/blocks_r11a23_b8.csv) 同时给 `candidate_bits_amortized`（RUN 10/n按覆盖组均摊）、`candidate_bits_start`（RUN 整码记首组）、`qoi_bits_amortized`与`qoi_bits_start`（QOI RUN按像素均摊或记opcode首块）、逐块 word/pick bits、QOI RUN share、grouping delta、Δ vs QOI和起点/终点坐标。两种分配各自总和都与总账闭合；聚合账本第3节不依赖分配。
- 全流按模式汇总（实际b8，见 [`results/block_sums_by_mode_r11a10_b8.csv`](results/block_sums_by_mode_r11a10_b8.csv)、[`results/block_sums_by_mode_r11a23_b8.csv`](results/block_sums_by_mode_r11a23_b8.csv)）与第3节的表一致。

按 block 签名（mode, changes, repeats）汇总的 top 贡献（`delta_vs_qoi` = cand_bits − QOI比例份额；`Δpayload`分母是 payload 净差753/857 bit，完整见 [`results/block_signature_summary_r11a10_b8.csv`](results/block_signature_summary_r11a10_b8.csv)、[`results/block_signature_summary_r11a23_b8.csv`](results/block_signature_summary_r11a23_b8.csv)）：

**r11a10**

| mode / changes / repeats | blocks | cand bits | QOI比例 bits | Δ vs QOI bits | 占payload净差 | grouping Δ bits |
|---|---:|---:|---:|---:|---:|---:|
| RUN / 0 / 8 | 612 | 1,750 | 1,029.117 | **+720.883** | +95.73% | +720.883 |
| MASK / 4 / 4 | 59 | 4,316 | 4,011.535 | **+304.465** | +40.43% | +589.465 |
| MASK / 1 / 7 | 25 | 492 | 311.789 | **+180.211** | +23.93% | +203.211 |
| MASK / 6 / 2 | 11 | 1,333 | 1,238.633 | +94.367 | +12.53% | +114.367 |
| MASK / 7 / 1 | 4 | 537 | 520.922 | +16.078 | +2.14% | +43.078 |
| MASK / 5 / 3 | 17 | 1,770 | 1,755.949 | +14.051 | +1.87% | +167.051 |
| MASK / 2 / 6 | 37 | 1,185 | 1,287.988 | −102.988 | −13.68% | +287.012 |
| MASK / 3 / 5 | 25 | 1,186 | 1,398.939 | −212.939 | −28.28% | +172.061 |
| GW8 / 5 / 3 | 2 | 226 | 403.443 | −177.443 | −23.56% | −6.443 |
| COPY_UP / 1 / 7 | 1 | 3 | 12.000 | −9.000 | −1.20% | −9.000 |

**r11a23**

| mode / changes / repeats | blocks | cand bits | QOI比例 bits | Δ vs QOI bits | 占payload净差 | grouping Δ bits |
|---|---:|---:|---:|---:|---:|---:|
| RUN / 0 / 8 | 957 | 2,620 | 1,565.031 | **+1,054.969** | +123.10% | +1,054.969 |
| MASK / 3 / 5 | 43 | 1,908 | 1,592.130 | **+315.870** | +36.86% | +384.870 |
| MASK / 1 / 7 | 13 | 247 | 134.374 | **+112.626** | +13.14% | +112.626 |
| MASK / 2 / 6 | 23 | 844 | 732.433 | +111.567 | +13.02% | +200.567 |
| MASK / 4 / 4 | 5 | 279 | 236.107 | +42.893 | +5.01% | +42.893 |
| MASK / 5 / 3 | 1 | 51 | 40.387 | +10.613 | +1.24% | +10.613 |
| GW8 / 1 / 7 | 1 | 13 | 8.903 | +4.097 | +0.48% | +4.097 |
| COPY_UP / 1 / 7 | 109 | 327 | 1,122.635 | **−795.635** | −92.84% | −795.635 |

**逐块集中度**：r11a10 单块最大正 Δ为 **+10.778 bit**（block567：y56,g7,x56–63,p4536–4543,MASK，7 changes/1 repeat：cand171 vs QOI比例160.222）；r11a23 单块最大 **+10.613 bit**（block957：y79,g9,x72–79,p7656–7663,MASK，5 changes/3 repeats：cand51 vs40.387）。正Δ最大10块合计仅106.105bit（占净差距15.79%，r11a10）/102.929bit（13.26%，r11a23）。**差距并不是由少数异常块造成，而是许多块上同类结构性超额的累积**：r11a10 MASK的 group overhead / RUN 10b码 / 短重复mask；r11a23 RUN码与MASK，部分被COPY_UP抵消。精确块表同时说明没有靠计数相关：同签名的多块与逐位成本一起汇总，且 sum(delta_vs_qoi)=753/857bit，正好等于payload差。

## 9. 可证事实、假设与边界

### 9.1 可证事实（由实际流与 byte-exact 模型核验）

1. r11a10 b6/b8/b10=1,695/1,672/1,667 B vs QOI 1,588 B（+107/+84/+79）；r11a23=797/798/798 vs701（+96/+97/+97）。b8 FAIL于QOI属实，b6/b10也均FAIL；`+84/+97`不是算错。
2. b8总账闭合到bit：r11a10 12,704→13,376（+672 bit=+84B）；r11a23 5,608→6,384（+776=+97B）。payload净差753/857bit，容器/CRC/pad反向抵消81bit。
3. 候选词替换对两图都是净节省：b8 all-pick词替换省1,508/158 bit（实际emitted词省1,283/158）；不存在“候选literal比QOI同批changed像素更贵”的实际流证据。
4. 净负来自结构性分组成本：r11a10按位大小前三正项为MASK改变侧组头+1,123、RUN模式净+720.883、MASK短重复mask位超其QOI RUN份额+453.245；r11a23为RUN+1,054.969、MASK改变侧+468、MASK重复+283.569。COPY_UP在r11a23反向省795.635（r11a10仅1组省9）；GW8、词替换、容器常量是其余抵消。
5. QOI逐像素RUN以8bit覆盖1..62重复像素；候选RUN仅整8组、10bit/码且行尾flush，r11a10覆盖4,896/5,779（丢883），r11a23覆盖7,656/8,893（丢1,237）。W%8=0使行边界造成0覆盖损失，但造成46/95个额外RUN码=460/950 bit；最大单码组数10/12远低于256。
6. r11a10有190个旧色槽冲突重写、63个冷miss；t2 b8命中388次但357次（92.0%）旧8b已胜、仅31 eligible、实际流只写27个INDEX2；r11a23 t2命中295次但294次旧8b已胜、仅1 eligible/实际1个INDEX2（仅4px的`6c737dff`，旧RGB32→12b省20bit）。扩表到b10：r11a23仍仅1 eligible且INDEX2变14b，payload b6→b8→b10=6,287→6,289→6,291bit；r11a10边际明显递减（payload13,470→13,281→13,243，收益189→38bit）。
7. REF17与hint确实贡献：r11a10保留32个最终REF17（25 emitted+7 internal）按23bit each省736；另有15个oldbest REF17被INDEX2替代；r11a23保留6个emitted REF17省138。hint/颜色表冲突统计见7.1/7.4。

### 9.2 假设/反事实（不是实际格式、不是本轮改动）

- “候选全 picks + QOI式逐像素RUN（1..62，8b）”的理论混合 payload 为11,020/5,274 bit；与b8实际相比低2,261/1,015 bit（282.625/126.875B）。仅用于量化分组与短重复/组尾的结构性成本，不是可用码流、不实现、未做回环、不能当成实际可获收益。
- “RUN码允许跨行合并”的460/950bit是纯反事实；本轮没有改变RUN跨行规则，也没有提出新语法。
- 逐块/按模式归因依赖记账基线（全 picks + QOI RUN按像素均摊8/n）；第3节的可加总账对分配不敏感，但把某个块/模式称为“主因”是按该基线的归因，不等于改变一个语法就一定线性获得该位数。
- 估计/外推：无。两图是用户指定的 design-set 负项（r11a10 c256软件应用图、r11a23 lt64软件UI图），不是随机/盲留出；不推断其余23项、25项总体、自然透明素材或任何性能/SIMD/CUDA结论。
- 不新增通用压缩机制；未实现packed/hybrid或新码字；未改码流、未删任何raw、未修改其他agent目录；未stage/commit。

## 10. 复现与产物索引

复现（WSL/Linux，GCC16.2.1、Python3.14 stdlib，均只需读写本scope与ignored raw/build）：

```bash
bash research/qoi-next/alpha-rgba12/scripts/run_all.sh
```

- [`scripts/rgba12_model.py`](scripts/rgba12_model.py)：独立QOI RGBA32与QNC2 RGBA11 b6/b8/b10/base逐位编码模型，附trace；无新增语法。
- [`scripts/qoi_upstream_tool.cpp`](scripts/qoi_upstream_tool.cpp)：只读调用 `third_party/qoi.h`（经 `benchmark/qoi_ref.cpp`）生成实际QOI流并解码回验。
- [`scripts/run_encode.sh`](scripts/run_encode.sh)、[`scripts/run_upstream.sh`](scripts/run_upstream.sh)：编译未改动RGBA11工具/上游QOI小工具并生成实际流到 ignored build。
- [`scripts/analyze_rgba12.py`](scripts/analyze_rgba12.py)：先做字节/SHA/回环/stats断言，再输出全部结果与精确闭合断言。
- 结果：[`results/summary.json`](results/summary.json)、[`results/verification.json`](results/verification.json)、[`results/cost_bridge_b8.csv`](results/cost_bridge_b8.csv)、[`results/grouping_breakdown_b8.csv`](results/grouping_breakdown_b8.csv)、[`results/profile_t2_savings.csv`](results/profile_t2_savings.csv)、[`results/t2_hits.csv`](results/t2_hits.csv)、[`results/pixel_status_b8.csv`](results/pixel_status_b8.csv)、[`results/color_frequency.csv`](results/color_frequency.csv)、[`results/hash_collision_summary.csv`](results/hash_collision_summary.csv)、[`results/run_attribution_b8.csv`](results/run_attribution_b8.csv)、[`results/format_ledger.csv`](results/format_ledger.csv)、[`results/qoi_summary.csv`](results/qoi_summary.csv)、逐块/逐签名/逐码表同目录。
- ignored build（临时/实际流/编译物）：`bin/qoi-next-research/build-alpha-rgba12/{bin,streams,tmp,logs}`；原 `build-alpha9`、`build-round10-newdata`、`build-round11-newdata` 未改未删。
