# 第17轮 QNC3 v2 语法原型（exp17-grammar）报告

日期：2026-12-30。基线：[c99ref16/qoi_next.h](../c99ref16/qoi_next.h)（SHA-256 `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`）。产出：[qoi_next_v2.h](qoi_next_v2.h)（SHA-256 `fe8b6e58c3ec3d5e92210dbbd486c908fd629837156b146c4fc856459c192a19`）及可应用补丁 [qoi_next_v2.patch](qoi_next_v2.patch)。本目录以外的文件均未修改（只读引用 c99ref16/、perf14/、third_party/、bin/data/）；未执行 git add/commit；未启动正式静默窗口。

## 1 结论

- 四项语法改动均已实现并通过回环：HALF_FIXED 替换 SPARSE2（tag 12，RGB/YUV/A 共享）、YUV kind=2 稀疏组头（sub=1/2）、A 子头 am=0 1B 单槽快捷码 + am=1 低频模式重排 + am=3 严格化、B2R 挂起 RUN 代价修正（仅编码器）。解码线格式除上述语法替换外未改动 B2R 区域语义。
- 14 个 perf14 manifests（762 项）O2 全量回环 0 失败；ASan/UBSan 抽样 116 项（四 strat + bear + new4）0 失败；合成/手写流测试 5050 例 + 89 条非法流全过。
- 相对 c99ref16 总字节：762 项 **1,162,703,497 → 1,146,144,941 B（−1.4241%）**；四布局总计严格更小（RGB −1.3384%、RGBA −1.5142%、I420 −1.4663%、YUVA −1.4574%），但逐项 602 胜 / 12 平 / 148 负。
- 相对上游 QOI/QOY：762 项中 **755 严格胜 / 1 平 / 6 负**；但 YUVA full119 仅 **114/119 严格胜（1 平 4 负）**，未达到 119/119 目标；I420 相对 c99ref16 仅 −1.47%（目标 2.5–4%），RGBA −1.51%（目标 1.5–2.5% 下限附近）。原因与量化见 §5。

## 2 交付物与可复现命令

| 文件 | 说明 |
|---|---|
| [qoi_next_v2.h](qoi_next_v2.h) | c99ref16 副本上的完整 v2 原型头（827 计行） |
| [qoi_next_v2.patch](qoi_next_v2.patch) | 相对 c99ref16/qoi_next.h 的 unified diff（344 行；WSL /tmp 中 `patch -p1` 验证可干净应用且结果与 v2 头逐字节相同） |
| [tests/tests_v2.c](tests/tests_v2.c) | 合成尺寸/图样回环、HALF_FIXED 直接块测试、手写合法/非法流、A 子头 16 项表、B2R 用例 |
| [tests/bench_v2.c](tests/bench_v2.c) | 14 manifests 回环 + 字节 compare bench（同时编码上游 QOI/QOY）；`-DBENCH_HEADER=...` 分别编译 v2 与 c99ref16 |
| [scripts/build.sh](scripts/build.sh) | WSL 构建（O2 tests、ASan/UBSan tests、两版 bench） |
| [scripts/run_bench.sh](scripts/run_bench.sh) | 14 manifests 跑两版 bench → results/bench/ |
| [scripts/run_san.sh](scripts/run_san.sh) | ASan/UBSan 抽样 10 manifests（116 项，跳过上游以隔离第三方 UB） |
| [scripts/compare.py](scripts/compare.py) | 生成逐布局/逐清单对比与 strict wins |
| [scripts/count_stats.py](scripts/count_stats.py)、[scripts/fn_delta.py](scripts/fn_delta.py) | 计行/分号与逐函数 delta |
| [scripts/validate_tsv.py](scripts/validate_tsv.py) | 校验 bench TSV 的 roundtrip/upstream 标志 |
| results/bench/ | 28 个 TSV（14 manifests × v2/ref16） |
| results/bench_san/ | 10 个 ASan/UBSan 抽样 TSV |
| [results/compare_summary.md](results/compare_summary.md) | 完整逐清单对比表 |
| [results/compare_items.json](results/compare_items.json) | 逐项字节 JSON |
| [results/tests_o2.log](results/tests_o2.log)、[results/tests_san.log](results/tests_san.log) | 测试日志 |
| [results/tsv_validation.log](results/tsv_validation.log)、[results/count_stats.log](results/count_stats.log)、[results/fn_delta.log](results/fn_delta.log)、[results/b2r_probe.log](results/b2r_probe.log)、[results/sha256_inputs.txt](results/sha256_inputs.txt) | 证据/计数/探针/哈希 |

复现（在 worktree 根的 WSL 中）：

```sh
bash research/qoi-next/exp17_grammar/scripts/build.sh
bash research/qoi-next/exp17_grammar/scripts/run_bench.sh
python3 -B research/qoi-next/exp17_grammar/scripts/compare.py
bash research/qoi-next/exp17_grammar/scripts/run_san.sh
bash research/qoi-next/exp17_grammar/scripts/collect_evidence.sh
```

## 3 规范 delta（供 QNC3 v2 spec 使用）

`QNC3` 容器、14 B 头、hflags=0、四 fmt flag、raw 布局、错误码与头检查顺序、cache 更新规则、B2R op 字节语义、其余 block tag 0..11/13..15 语义均不变。**v2 与 v1 明文不兼容**（不以 hflags 或 magic 区分，应作为协议版本/头 SHA 区分）：v1 流的 tag12、YUV kind2 bits7:5、A 子头 am=0/1/3 语义在 v2 下会被不同解释或拒绝。

### 3.1 §2 共享残差块：tag 12 = HALF_FIXED（替换 SPARSE2）

- tag 12 仅当 **n>8** 合法；`n≤8` → `ERR_GRAMMAR`。1 B 头：低 nibble `w0`、高 nibble `w1`；`w0,w1∈[0..8]`，任一 `>8` → `ERR_GRAMMAR`。
- 载荷：前 8 样占低半块，若 `w0=0` 则这 8 个残差全 0；否则每样 w0 bit 有符号二进制补码码 `c`，`d=(c−2^(w0−1)) mod 256`，LSB-first 紧排，恰 `w0` B（8·w0/8）。后 `n−8` 样同法，`w1=0` 表示该半块全 0；否则 `ceil((n−8)·w1/8)` B，末字节未用高位忽略。总载荷 `1 + w0 + ceil((n−8)·w1/8)` B。
- **严格项**：n≤8、w0>8、w1>8、载荷截断均 GRAMMAR。**宽松项**：不要求 w0/w1 最小（全零半块也可用 w>0 表示，码取 bias）；末字节未用高位任意；未选中的 tag 不要求最短表示。
- RGB/RGBA 与 YUV（含 A 块）共享 tag 12；`qn_plan`/`qn_emit`/`qn_get_block` 实现复用 `qn_pack8`/`qn_unpack8`。基线 c99ref16 无 `w≤5` 乘法前缀和路径（那是 Step B/c99ref17 的优化），本原型未引入。
- 编码器 E：先按 signed width 计算两半宽度（全零半块宽度 0），成本 `1+w0+ceil((n−8)·w1/8)`；仅当 `n>8` 且该成本严格小于当前 best 时选 tag12。当前候选顺序为 FIXED → SPARSE1 → SPARSE-SMALL → HALF_FIXED → SPARSE8 → ESCAPE（YUV），平手保留更早 tag。

### 3.2 §3 YUV kind=2 稀疏组头（bits7:5 = sub）

token 位域：`[1:0]=10`，bit2 `yconst`，bit3 `achg`，bit4 `yup`，bits7:5 `sub`。

- `sub=0`：v1 短组不变。
- `sub=1/2`：稀疏组。要求 `yconst=0` 且 `yup=0`（任一置位 → GRAMMAR）；`achg` 语义同 v1（仅 YUVA，I420 achg=1 → GRAMMAR）；若 achg=1 则在稀疏块载荷之后跟 A 子头，否则 YUVA 的 A 行按 `pa0/pa1` 常量填充（与 kind=2 v1 的 achg=0 相同）。
- `sub=1`：总组头 **2 B** = token + 1 B `idx(3b) | f(5b)`；`sub=2`：总组头 **3 B** = token + 2 B 两对 `idx|f`，必须 `idx0<idx1<6`。`sub≥3` → GRAMMAR。`idx` 越界（>5）、sub2 乱序或相等、pair 截断 → GRAMMAR。
- idx 映射：`0=Y0`（行 y0，x0 起，n0）、`1=Y1`（行 y0，x0+16，n1）、`2=Y2`（行 y0+1，n0，rows==2 时）、`3=Y3`（行 y0+1，x0+16，n1，rows==2&&n1 时）、`4=U`、`5=V`，几何与块首 LEFT/UP 基值同本规范 §3 normal 组。
- 字段 `f = pred | (tag<<1)`，pred=0 LEFT、pred=1 UP，tag 为 §2 块 tag（YUV 语义，13/14/15 为 ESCAPE）。选中槽按 §2 解码；**未选中槽按 LEFT-zero 填充**（等价 tag0/pred0）。六槽按 0..5 顺序处理：后面的 LEFT 基值/UP 基值使用前面槽刚解码/填充的结果（Y1 的 LEFT=Y0 末样、Y3 的 LEFT=Y2 末样、Y2/Y3 的 UP=本组行 y0，同 normal 组）。`n=0` 槽不读载荷；即使被选中，其字段也忽略（pred=1 也不报错）。n>0 且 pred=1 无 UP（`gy==0`）→ GRAMMAR。
- 选中槽的载荷按 idx 升序（即槽序）拼接在 pair 字节之后。
- 编码器 E（本原型）：对非 lz/yup 组先算六块 field/payload；`field==0` 等价 LEFT-zero；`ns=非零 field 块数`。若 `lz_yuv` 或 `yup` 仍走 v1 1B 短组；若是 yconst 短组，当且仅当 `1+ns+Σpayload < 7`（严格小于 token+6 B）时改发稀疏组；否则普通组在 `ns∈{1,2}` 时改发 sub=ns 稀疏头（严格省 2/1 B）。解码器不检查最小性，接受选中 field=0、任意合法 idx 选择等非最短表示。

### 3.3 §3 A 子头：am=0 1B 单槽快捷码、am=1 低频模式、am=3 严格化

读 a0，`am=a0&3`：

- **am=0（1 B 单槽快捷码）**：`slot=(a0>>2)&3`，`code4=a0>>4`（0..15）。16 项只读表 `qn_am0_tab = {2,4,6,8,18,20,22,24, 3,5,7,9,19,21,23,25}`，即 `code4 = pred*8 + mode`，mode 0..7 依次映射 FIXED w1..w4、SPARSE1(tag9)、SPARSE-SMALL(tag10)、SPARSE8(tag11)、HALF_FIXED(tag12)；表值为字段 `f=pred|(tag<<1)`。选中槽用该字段按 §2/YUV 块语义解码；其余三槽按槽序填充其 LEFT 基值（等价 tag0/pred0，与 am=3 未置位槽相同）。四槽几何同 v1 am=3；`n=0` 选中槽无载荷且字段忽略；n>0 且 pred=1 无 UP 指针 → GRAMMAR。全部 64 个 am=0 字节（16 code4 × 4 slot）均合法，无保留值。
- **am=1**：`a0==0x01` 为 A-UP-zero（要求 `have_up`；行 y0 复制上一行 y0-1 的 pw 字节，rows==2 时行 y0+1 复制新行 y0）；`a0==0x05` 为 A-CONST，随后读 1 B v，两行全部填 v。其余 am=1 的 a0 值（0x09/0x0D/0x11/…）→ GRAMMAR。原 v1 的 0x00/0x01 编码不再表示 UP-zero/CONST。
- **am=2**：不变（3 B 头，四字段在 bit2,7,12,17；bit22..23 忽略）。
- **am=3**：`mask=(a0>>2)&15` **仅 bits2..5** 作四槽掩码；bits6..7 属于第一个 5-bit 字段（仍与 b1 组成 `ah=a0+b1<<8`，字段位于 bit6/bit11）。`k=popcount(mask)` 必须 `1..2`，否则 GRAMMAR（**v1 中 bits2..5 全 0 且 bits6..7 非零的 k=0 过接受被移除**）。未置位槽填 LEFT；k=1 未用高位忽略。
- 其余几何/填充顺序/`pa0/pa1` 定义不变。
- 编码器 E：UP-zero 写 `0x01`；CONST 写 `0x05`+v；恰好 1 个槽偏离（k=1）且该槽字段的 tag∈{1..4,9..12}（pred 任意）时，写 1 B am=0 头 `((pred*8+mode)<<4)|(slot<<2)` 后直接跟该块载荷；k=1 但 tag 不在表内（如 ESCAPE13..15、FIXED5..8）回退 am=3 2 B 头；k=2 用 am=3；k=0 或 k>2 用 am=2。编码器不产生 am=3 k=0。

### 3.4 §4 B2R：仅编码器 E 的挂起 RUN 代价修正

- 线格式、op 字节、cache/prev 更新、解码校验全部不变。
- 编码器区域候选代价由 `rqc = rqlen + (rq_open ? 0 : 2)` 改为 `rqc = rqlen + (rq_open ? 0 : 2) + (rqrun_next ? 1 : 0)`：若采纳该组后区域仍有挂起 RUN（关闭时 `QN_RQ_CLOSE` 会多写 1 B RUN），把该 1 B 计入估计。本原型对已打开区域也按该式计费（偏保守；若 lead 希望只在开区时计费，可把条件改为 `(!rq_open && rqrun_next)`，语义仍为 E-only）。
- 证据：RGB 16×1 全像素 (5,5,5)：c99ref16 输出 19 B（payload `13 01 a5 88 ce`，开区后关闭时补挂起 RUN），v2 输出 17 B（payload `80 04 50`，普通组）。

### 3.5 §5/§6 校验与 E 规则更新摘要

- 严格拒绝新增/变化：tag12 n≤8、w0>8、w1>8；YUV kind2 sub≥3、sub1/2 置 yconst/yup、pair 越界/乱序/相等/截断；am=1 非 0x01/0x05、0x05 缺 v、0x01 无上行；am=3 k=0 或 k>2。
- 容忍点：am=0 全部 64 值合法；am=0 选中 n=0 槽字段忽略；am=3 bits6..7 是字段低位而非掩码；am=3 未用高位任意；am=2 bits22..23 任意；其余 v1 容忍点不变。
- E 规则：移除 SPARSE2 候选，插入 HALF_FIXED（见 3.1）；新增稀疏组选择（见 3.2）；A 快捷码选择（见 3.3）；B2R 计费（见 3.4）。其余 E 规则（预测、escape 剪枝、run/yconst/yup 判定等）不变。

## 4 验证证据

| 项目 | 结果 |
|---|---|
| tests_v2 O2 | `cases=5050 failures=0 negative=89 negative_failures=0` |
| tests_v2 ASan/UBSan | 同上，0 失败（detect_leaks=1） |
| HALF_FIXED 直接块 fuzz | 4000 次随机/构造残差（n=1..16，esc=0/1）plan→emit→get_block 全等；tag12 仅 n>8；成本/头 nibble 校验通过；n≤8、w>8、w=0 半块、截断均按预期 |
| 合成回环 | 28 尺寸 × 4 布局 × 9 图样（含 A=0 隐藏 RGB/YUV、随机 alpha）+ 重复编码确定性、截断/尾随拒绝：全过 |
| 手写流 | HALF_FIXED 公共 API（16×1 w0=0/w1=1 输出校验；n=4/8 与 w>8 拒绝）；RGB 触发 tag12 的编码用例 t0=12/hdr=0x40；YUV 稀疏 sub1/2 合法（含 idx 2,5、n=0 槽忽略、YUVA achg）与 18 条非法；am=0 16 项表 × slot0 + 额外 slot1/2/3 + pred1 + n=0 槽；am=1 合法/11 条非法；am=3 k0/k3/k4/截断/field-bits67 合法；am=2 bits22..23 容忍 |
| 14 manifests O2 | 762/762 v2 回环、762/762 ref16 回环、762/762 上游 QOI/QOY 回环（[tsv_validation.log](results/tsv_validation.log)） |
| ASan/UBSan 抽样 | 10 manifests（i420/rgb/rgba/yuva strat + bear + new4）共 116 项，`qn_bad=0`（[results/bench_san/](results/bench_san/)）；bench 在 `BENCH_SKIP_UPSTREAM=1` 下运行，因 third_party/qoy.h 自身在 ASan 下有越界读（qoy.h:932 索引 4/`signed char[4]`、qoy.h:1022 堆越界；perf14 插件用 `calloc(n+4)` 规避），不属于本头文件 |
| 补丁 | `patch -p1` 应用于 c99ref16 副本后与 v2 头逐字节相同 |

## 5 字节对比（独立编码，762 项，14 manifests）

完整逐清单表见 [results/compare_summary.md](results/compare_summary.md)。上游 = third_party/qoi.h（RGB/RGBA）与 third_party/qoy.h（I420/YUVA，native YCbCr420A 布局，编码/解码 round-trip 校验）。

| 布局 | 项 | raw B | c99ref16 B | v2 B | v2 vs ref16 | v2<ref16/平/负 | 上游 B | v2 vs 上游 | v2<上游/平/负 | ref16<上游/平/负 |
|---|---:|---:|---:|---:|---:|---|---:|---:|---|---|
| RGB24 | 71 | 1,365,173,634 | 398,712,404 | 393,376,006 | **−1.3384%** | 64/0/7 | 512,661,001 | −23.2678% | 71/0/0 | 71/0/0 |
| RGBA32 | 185 | 382,462,480 | 46,685,886 | 45,978,985 | **−1.5142%** | 98/6/81 | 63,091,624 | −27.1235% | 185/0/0 | 185/0/0 |
| I420 | 350 | 2,179,193,004 | 690,873,806 | 680,743,763 | **−1.4663%** | 329/0/21 | 817,404,139 | −16.7188% | 349/0/1 | 350/0/0 |
| YUVA420P | 156 | 248,228,120 | 26,431,401 | 26,046,187 | **−1.4574%** | 111/6/39 | 34,252,757 | −23.9589% | 150/1/5 | 147/0/9 |
| **合计** | **762** | **4,175,057,238** | **1,162,703,497** | **1,146,144,941** | **−1.4241%** | **602/12/148** | **1,427,409,521** | **−19.7045%** | **755/1/6** | **753/0/9** |

目标核对：

- **YUVA full119**：v2 21,456,650 B vs 上游 27,562,904 B（−22.15%），严格胜 **114/119**（1 平 4 负），未达 119/119。4 条负项：r10a52 (+489 B vs 上游；相对 ref16 −119)、r10a37 (+38；相对 ref16 −225)、r10a41 (+22；相对 ref16 −122)、real_icon_family (+1389；相对 ref16 +1271)。前三条相对 c99ref16 已改善但仍差上游；real_icon_family 的退化来自移除 SPARSE2（见 §6）。
- **I420 相对 c99ref16**：总计 −1.4663%，i420_full320 −1.4560%（303/320 严格胜），i420_strat −1.6986%（22/25），new4_i420 −2.4266%（4/4）；**未达 2.5–4% 目标**。
- **RGBA 相对 c99ref16**：总计 −1.5142%，rgba_full148 −1.5526%，new4_rgba −1.9724%；达到 1.5–2.5% 目标的下沿，但 rgba_strat 仅 −1.0050% 且逐项 98/6/81（81 条变差，均由 SPARSE2 移除与 B2R 修正取舍导致）。
- **回归项**：bear_i420 +1.2352%、bear_yuva +2.4667%、bear_rgba +0.0445% vs ref16；3 个小图清单（bear）回退，但相对上游仍多数更小（bear_i420 171,127 vs 上游 170,480 反而超 647 B；bear_rgba/bear_yuva 仍胜上游）。

### 5.1 目标偏差归因

1. **移除 SPARSE2 的结构性成本**：v1 对 `c=2` 且 w>4 的块用 SPARSE2=3 B；v2 tag12 改为 HALF_FIXED 后，这类块退到 SPARSE8=4 B（或更大 HALF/escape），每块 +1 B。对 256×256 的 real_icon_family 这类高残差稀疏图标，约 1.2 KB 的增量即来自此。I420 汇总仍被 HALF_FIXED 的收益盖过，但单图/小图（bear、screen）出现回退。
2. **HALF_FIXED 实际收益低于规划预期**：在 c99ref16 上实测 I420 总计仅 −1.47%（HALF_FIXED 收益 − SPARSE2 损失 − 稀疏组/A 快速码收益的净额），而规划预期 −2.5–4%。可能因为很多纹理块两半宽度相同/HALF 头 1 B 抵消收益；本原型未做 c99ref17 Step C 的 width/plan 剪枝与编码器其它字节优化。
3. **YUVA 119/119 未达**：4 条失败图标的固定头税与本轮新增语法覆盖不足；按规划“YUVA 防过拟合止损”未针对单图加 magic/子块。

## 6 合入成本与最小 diff 说明

计数口径：`count_stats.py`（去注释非空白行；与 c99ref16/count_lines.py 一致）：

- c99ref16：724 计行 / 772 物理行 / 1306 分号；v2：**827 计行（+103）/ 882 物理行（+110）/ 1457 分号（+151）**；>120 ch 行 181→185，最大行宽 346 不变。
- 逐函数计行 delta：`qn_plan +5`、`qn_emit +6`、`qn_get_block +14`（HALF_FIXED 共 ~+25）；`qn_enc_alpha +13`、`qn_dec_alpha −4`、新增 `qn_dec_a_slots +13`（A 子头共 ~+22）；`qn_yuv_encode +28`、`qn_yuv_decode +27`（稀疏组共 ~+55）；`qn_am0_tab` 等常量/注释约 +2；B2R 改动 0（一行替换）。
- **最小可合入建议**：本原型直接改在 c99ref16（未做 Step A 结构去重），所以行数高于规划“净增 ~25–35 行”。合入 c99ref17 时建议：① HALF_FIXED 的 plan/emit/get 三处 ~25 行可直接搬；② 稀疏组把 `bptr/bn/bprev/bup/blk/blen/bfld` 六槽寻址改为复用 Step A 的 `qn_plane4`/4 槽统一调度（预计由 +55 压到 ~+25）；③ A 子头 `qn_dec_a_slots` 与编码器 k=1 路径复用现有 A 槽几何（+22→~+15）；④ B2R 仅一行。预计合入后净增 **~45–55 计行**（仍高于原规划，需在 Step A 的 ~690 行基数上评估 ≤800 约束）。

## 7 风险、限制与未完成事项

- **未做性能短筛/静默计时**：本任务只验证语法正确性与字节；未在 CPU11 上做 instr/B 短筛（即使做也非最终）。HALF_FIXED/稀疏头/A 快捷码对编解码指令数的影响需 lead 在 c99ref17 上实测；解码新增 6 槽循环与 A 2 级表可能带来小幅指令开销。
- **v1/v2 不兼容**：容器 hflags 仍 0，无法用头字段区分；必须按规范版本/头 SHA 区分。v1 流（尤其 tag12 n>8 的 SPARSE2、kind2 bit5、A am0/am1/am3-k0）在 v2 下会被误读或报 GRAMMAR。
- **B2R 计费**：当前对所有“采纳后仍有挂起 RUN”的候选都 +1 B（含已打开区域）。若 lead 只想要开区修正，可改为 `(!rq_open && rqrun_next)`；两者解码完全兼容，字节与 win/loss 可能变化（需重测 RGBA/RGB）。
- **SPARSE2 移除的结构回归**：见 §5.1；若后续必须满足 4 布局逐项严格胜 ref16，需要重新考虑 c=2/w>4 块的 1 B 表示（但 tag 已无空闲），或接受该取舍并调整门禁用词。
- **上游 QOY ASan 报告**：third_party/qoy.h 在 ASan 下有自身越界读/数组越界（qoy.h:932、:1022），bench 现已按 perf14 插件 `calloc(n+4)` 对齐并在 sanitizer 运行时跳过上游；本头的 ASan/UBSan 证据不受影响。
- **编码器成本**：YUV 组现在总是先做六块 plan 编码再决定 sparse/normal（yconst 组也会算块以比较 sparse 是否更便宜），比 c99ref16 的直达路径多一次编码遍历；这是原型的可读性/正确性取舍，合入时应按 Step C 的单轨/剪枝改写。
- **未产出的后续项**（属于后续任务，不在本任务范围）：QNC3 v2 2 页 PDF、独立 Python 解码器与 ≥10,000 差分 fuzz、`qnc3-spec17/` 冻结、SIMD/CUDA 映射。本报告 §3 的 delta 可直接作为 spec 修订输入。

## 8 文件哈希

```
fe8b6e58c3ec3d5e92210dbbd486c908fd629837156b146c4fc856459c192a19  research/qoi-next/exp17_grammar/qoi_next_v2.h
ce08099c5b6564a16c7c29c9ae861bd3a90335dc4d204e9baaba1e1b7ce6913e  research/qoi-next/exp17_grammar/qoi_next_v2.patch
dffab491d91a8cbcc9d9fe3032aec16981ec476ab215acaadbd3898cebe92b59  research/qoi-next/exp17_grammar/tests/tests_v2.c
56dd2d313d7a365d3abd2b86a9e183067c378615b16c3a4dcbd2a4ad992b41ea  research/qoi-next/exp17_grammar/tests/bench_v2.c
```

其余脚本哈希见 [results/sha256_inputs.txt](results/sha256_inputs.txt)。
## 9 后续定向消融（2026-12-30 追加）

见 [results/ablation_variants.md](results/ablation_variants.md)。要点：

- A=当前 v2：总 −1.4241% vs ref16，755/1/6 vs 上游，YUVA full119 114/119，但 BearSheet 回退（bear_* 对上游 2/3）。
- **B_b2r_open（推荐门禁优先）**：HALF_FIXED 改用 tag15 替换 ESC3、保留 SPARSE2=tag12、B2R 仅 !rq_open 计费；总 −1.2905% vs ref16，逐项 718/23/21 vs ref16、757/0/5 vs 上游，BearSheet 3/3 修复，YUVA full119 115/119。
- B（不带 B2R open-only）：总 −1.2911%，687/19/56 vs ref16，757/0/5 vs 上游。
- C（无 HALF_FIXED）：总 −0.1040%（隔离 sparse/A/am3/B2R 收益）。
- D1（HALF=tag14 替换 ESC4）：总 −1.2388%，比 B 差；ESC4 不应让位。
- B2R open-only：RGBA 改善（B: −6,305 B；A: −6,017 B）但 RGB 变差（B: +13,953 B；A: +14,719 B），合计略增（B: +7,648 B；A: +8,702 B），逐项胜负改善。
- D 分析：B 已包含“稀疏组 + 选中块 SPARSE2”组合；剩余 4 条 YUVA 差距（+387/+101/+20/+16 B）无空闲 tag，最小候选为复用 A 子头 am=1 `0x09` 做“A-UP-zero + 单槽快捷码”（未实现，需实测）。
- 新产物：qoi_next_v2_B_b2r_open.h/.patch、qoi_next_v2_B.h/.patch、variants/、results/ablation/。
