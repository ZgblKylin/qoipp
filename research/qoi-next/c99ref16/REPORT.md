# c99ref16 REPORT：QNC3 统一 C99 参考实现（RGB24 / RGBA32 / I420 / YUVA420P）

- 工作树：E:\Git\qoipp\.agents\worktrees\feat-qoi-next（WSL /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next），分支 feat-qoi-next。
- 写入范围：仅 research/qoi-next/c99ref16/ 与 ignored bin/qoi-next-research/build-ref16/；未改动原型、perf14、third_party、bin/data、计划文档；未 git add/commit/stage。
- 状态：**头文件与线格式已冻结**；task-93。头文件 SHA-256：**b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f**（qoi_next.h，**724 counted**；`wc -l` 771 行，`split('\n')` 含末尾空串计 772 物理行）。
- 独立复核：[round16-verify/REPORT.md](../round16-verify/REPORT.md) 结论为**技术证据 PASS**（身份/计行/编译/QEMU/字节/性能/规范交叉全部复现，0 失败）但**用户约束与硬门槛 FAIL**（6/8 性能方向低于上游；相对上一轮 I420 +6.837%、RGBA +2.907% 字节回退不满足帕累托；仅四布局）；本报告不作为达标声明。
- 计时为**短筛选（非最终验收）**：CPU7，3 轮 × 80 ms，20 ms warmup，seed 1607，public 整图 API；loadavg≈0.9–1.1。

## 0 结论摘要

1. **行数**：724 counted（≤800），按 c99ref15 口径（非空非注释物理行，模块见 §2）。纯 ISO C99，`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 零告警；无 `__int128`、无 builtin、无文件静态可写初始化（仅只读 `static const` 表）。
2. **正确性**：合成 27 尺寸 × 12 图样 × 4 布局 = **1296 例** O2 与 ASan/UBSan 全过（0 失败）；负向（截断前缀、尾随、坏 magic/flags/fmt、保留位、非法 tag/位图/SP1 pos/FC 区域 op、随机变异）0 失败；真实 **762 项全量 O2 encode→decode 逐字节回环 0 失败**（总流 **1,162,703,497 B**），ASan/UBSan 抽样 116 项（四 strat + bear + new4）0 失败（92,166,874 B）。
3. **压缩率**：I420 **320/320**（−15.53% vs QOY3）、25/25、bear 1/1、new4 4/4；RGB **59/59**（−22.27% vs QOI）、12/12；RGBA **148/148**（−24.09% vs QOI）、32/32、Bear 1/1、new4 4/4；YUVA **112/119**（−21.00%）、30/32、bear 1/1、new4 4/4。YUVA 仅 7 项小超（+14…+608 B），见 §4。
4. **性能（短筛选，非最终）**：I420 解码 550.98 MB/s（1.137× QOY3）、YUVA 解码 1214.84 MB/s（1.532× QOY4），均超过上游；I420 编码 273.40 MB/s（0.731× QOY3）、YUVA 编码 675.93 MB/s（0.933× QOY4，instr/B 12.12 略低于 QOY 12.25）。RGB/RGBA 编码 55.41/18.44 instr/B，解码 21.22/7.79 instr/B；相对原型 exp16 终稿，RGBA 解码更快（1276.5 vs 1042.1 MB/s），其余编码/解码略慢（详见 §5）。
5. **与 800 行预算的取舍**：为压到 724 行，删除了 RGB 的局部调色板/B2-mask/escape 与 B2R 的 LONG_RUN/COPY_UP 操作（FC/FD 拒绝），YUVA 仍保留 32×2 宏组、短组、A 子头与全部块模式；SPARSE2 保留在共享标签 12。YUVA 7 项小超与原型失败项同源（宏组/A 子头固定开销），未继续调参。

## 1 文件与接口

- 核心：qoi_next.h。
- 测试：tests/test_qnc3.c（合成 + 负向）、tests/real_check.c（manifest 逐项回环，输出 CSV + SUMMARY）。
- 构建/校验：build.sh、check.sh；计行：count_lines.py；汇总：summarize.py；性能驱动：bench.py、qnc3_plugin.c（perf14 ABI）。
- 结果：results/line_count.txt、test_o2.txt、test_san.txt、real_san.txt、real_o2_small.txt、real_bytes.csv、verify_<manifest>.{json,csv}、bytes_summary.{json,csv}、timing_<suite>.json、timing_summary.{json,csv}、timing_stdout.txt。
- API（与 c99ref15 相同签名）：
  - `int qoi_next_parse_header(const uint8_t *stream, size_t size, qoi_next_header *h)`
  - `int qoi_next_encode(const void *pixels, const qoi_next_desc *d, uint8_t **out_stream, size_t *out_size)`
  - `int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels)`
  - `desc.format` = QOI_NEXT_RGB(0)/RGBA(1)/I420(2)/YUVA420P(3)；`desc.flags` 接受 0，YUVA420P 额外接受 QOI_NEXT_ROW_RUN(1) 作为 no-op 别名（适配旧调用）。解码 `d->flags=0`、`colorspace=0`。`out_format` 为 QOI_NEXT_KEEP 或流原生格式。
- 编码单次上界 malloc（RGB/RGBA：14 + groups×(56/74) + 64；YUV：14 + raw_n + groups×(12/8) + 64）；解码单次 malloc `raw_n + 32`（32 B 为 RGB SWAR 读取保护，YUV 也统一分配）。失败返回错误码并释放。
- 严格校验：截断前缀/尾随字节、magic/flags/fmt、宽高 0、尺寸 >65535、raw 溢出、kind/pred 首行非法、YUVA-only kind3、短组保留位、A 子头 amode/掩码 k、SP1 pos≥n、SPARSE 位图 0 或越界、SP2 非升序/越界、区域 count=0/覆盖溢出、区域 op 0xFC/0xFD、RGB tag 14/15、未消费字节。异常/分配失败/语法错误均返回非 OK。

## 2 计行（c99ref15 同口径）

| 模块（marker 分段） | counted | 内容 |
|---|---:|---|
| api_declarations | 33 | 声明、错误枚举、常量、格式表、块宽/ctz 表 |
| swar_block_codec | 162 | 64-bit SWAR、pack/unpack、16 样本块 plan/emit/get、残差/重建、predictor 选择 |
| rgb_rgba | 265 | 转置/抽取/写回、变换、run 检测、cache、B2R 构建、RGB/RGBA 编解码 |
| yuv_planar | 213 | YUV 宏组编码、run/flush、A 子头编解码、YUV 解码 |
| container_api | 51 | QNC3 容器、raw size、parse_header、公开 encode/decode |
| **合计** | **724** | 物理 772 行（48 行为空/纯注释） |

复现：`python3 -B research/qoi-next/c99ref16/count_lines.py`。

## 3 线格式（QNC3 v1，已冻结）

- 容器 14 B：`"QNC3"` + fmt flag + hflags=0 + u32le width + u32le height。fmt flags：RGB24 0x00、RGBA32 0x24、I420 0x01、YUVA420P 0x15（沿用 c99ref15）。无 CRC。
- Raw 布局：RGB24 紧排 RGB；RGBA32 紧排 RGBA；I420 平面 Y,U,V（cw=(w+1)/2，ch=(h+1)/2）；YUVA420P Y,U,V,A，A 全分辨率且最后。A=0 像素的隐藏 RGB 逐字节保留（合成图样 8/9 与真实 alpha 集回环验证；run 仅在四通道等于预测时触发）。
- 共享块（n≤16 样本，字节对齐）：残差 d=s−pred mod 256；pred=LEFT（块首用 raster 前一样本）或 UP；定宽存 d+2^(w−1)，w=1..8；位图与位域 LSB-first；n=16 无 padding，短块按 ceil(n·w/8) 紧打包（末字节高位忽略）。
  | tag | 模式 | 载荷 |
  |---:|---|---|
  | 0 | ZERO | 0 B |
  | 1..8 | FIXED w | ceil(n·w/8) B |
  | 9 | SPARSE1 | 1 B：低 4b pos，高 4b d（补码，要求 d∈[-8,7]） |
  | 10 | SPARSE-SMALL | 位图 ceil(n/8) B + 每非零 4b d（升序，低 nibble 先） |
  | 11 | SPARSE8 | 位图 + 每非零 1 B d |
  | 12 | SPARSE2 | 3 B：pos0|pos1, d0, d1（要求 p0<p1<n） |
  | 13 | ESCAPE2 (YUV) / CONST (RGB/RGBA) | YUV：4 B k=2 基 + 异常字节；RGB：1 B 常量残差 |
  | 14 | ESCAPE4 (YUV；RGB 拒绝) | 8 B k=4 基 + 异常字节 |
  | 15 | ESCAPE3 (YUV；RGB 拒绝) | 6 B k=3 基 + 异常字节 |
- YUV 宏组 32×2 = 4Y+1U+1V（YUVA +4A）：kind 00 普通（4 B = 2b kind + 6×5b [pred|tag<<1]，YUVA 隐含 A LEFT 不变）；kind 01 Left-zero run（[2b 01][dir][count5]，count31+ext，跨行合并，最大 286）；kind 10 短组（yconst 6 B / yup / LEFT-zero，a_changed 接 A 子头）；kind 11 (YUVA) 普通 YUV + A 子头。A 子头：0=UP-zero，1=CONST，2=4×5b 字段（3 B），3=4b 掩码+k(1..2)×5b（2 B，未置位槽 LEFT-zero）。
- RGB/RGBA 宏组 16×1，颜色做 `(R−G, G, B−G)` 可逆变换：kind 00 普通（2 B：2b kind + pred + 3×4b tag + 0；RGBA 隐含 alpha=prev）；kind 01/10 LEFT/UP zero run（[2b kind][6b count]，63+ext，最大 318，跨行）；kind 11 sub0 RGBA alpha 变化（4 B 头：pred/apred + 3 色 tag + A tag，18 bit）；kind 11 sub4 B2R 区域：`0x13` + 1 B 组数（1..255）+ 区域内逐像素 op：00–3F INDEX、40–7F DIFF、80–BF LUMA+1B、C0–FB RUN(1..60)、FE+RGB、FF+RGBA；FC/FD 拒绝。64 槽 cache 初始 0，区域 op 逐像素更新、每组末尾 prev 更新、RGBA sub0 组逐像素刷新。
- 编码器决策：YUV 对 LEFT/UP 各做完整 plan 代价比较取小（平局 LEFT）；RGB 用 chunks×width 估计选择共享 pred/apred（与原型一致），再 plan；escape 仅 YUV 启用；RGB 的 tag13=CONST；B2R 仅对非 run 组构建区域候选（`rqc <= base_cost+1` 时采用；区域在 up-run、B1 组或 255 组时闭合；Left-zero 平铺在区域内吸收，连续 ≥12 组时改闭合后用 kind1 run 提前退出）。

## 4 压缩率（perf14 public encode，QOY=third_party/qoy.h e2e，QOI=third_party/qoi.h）

| manifest | items | QNC3 B | 基线 B | Δ | 严格更小 | 未过 |
|---|---:|---:|---:|---:|---:|---|
| i420_strat | 25 | 28,923,970 | 33,749,197 | −14.297% | **25/25** | 0 |
| i420_full320 | 320 | 661,237,201 | 782,840,259 | −15.534% | **320/320** | 0 |
| yuva_strat | 32 | 3,703,203 | 5,573,189 | −33.553% | 30/32 | 2 |
| yuva_full119 | 119 | 21,773,939 | 27,562,904 | −21.003% | 112/119 | 7 |
| bear_i420 | 1 | 169,039 | 170,480 | −0.845% | **1/1** | 0 |
| bear_yuva | 1 | 221,385 | 228,958 | −3.308% | **1/1** | 0 |
| new4_i420 | 4 | 543,596 | 644,203 | −15.617% | **4/4** | 0 |
| new4_yuva | 4 | 732,874 | 887,706 | −17.442% | **4/4** | 0 |
| rgb_strat | 12 | 52,609,167 | 67,372,146 | −21.913% | **12/12** | 0 |
| rgb_full59 | 59 | 346,103,237 | 445,288,855 | −22.274% | **59/59** | 0 |
| rgba_strat | 32 | 3,585,520 | 5,891,328 | −39.139% | **32/32** | 0 |
| rgba_full148 | 148 | 41,422,246 | 54,569,269 | −24.092% | **148/148** | 0 |
| bear_rgba | 1 | 265,089 | 287,187 | −7.695% | **1/1** | 0 |
| new4_rgba | 4 | 1,413,031 | 2,343,840 | −39.713% | **4/4** | 0 |

**YUVA 未过 7 项（yuva_full119，QNC3 − QOY4）**：r10a52 +608、r10a44 +351、r10a37 +263、r10a41 +144、real_icon_family +118、r10a42 +105、r10a33 +14。yuva_strat 未过 2 项：real_icon_family +118、r10a42 +105。其余 112/119 严格胜出。相比 exp16_yuv 原型（111/119），r10a31 翻正；总字节 21,773,939 vs 原型 22,226,143。失败集中在 120×120 reaction 与 256×256 icon：QOY 的 2×2 块级 run 粒度 vs 32×2 宏组/A 子头/组级 run 的固定开销（原型已量化根因），800 行预算下未再增加块级微语法。I420 全部全胜（比原型 668,814,077 更小约 7.6 MB）。

## 5 性能（短筛选，**非最终验收**；CPU7，public，3×80 ms，20 ms warmup，seed 1607）

| suite | label | op | MB/s | instr/B | cyc/B |
|---|---|---:|---:|---:|---:|
| i420_strat | qnc3 | enc | 273.40 | 31.47 | 14.78 |
| i420_strat | qoy_e2e | enc | 373.87 | 19.33 | 10.84 |
| i420_strat | qnc3 | dec | 550.98 | 16.27 | 7.31 |
| i420_strat | qoy_e2e | dec | 484.39 | 17.00 | 8.28 |
| yuva_strat | qnc3 | enc | 675.93 | 12.12 | 5.87 |
| yuva_strat | qoy_e2e | enc | 724.25 | 12.25 | 5.52 |
| yuva_strat | qnc3 | dec | 1214.84 | 6.81 | 3.20 |
| yuva_strat | qoy_e2e | dec | 793.08 | 9.50 | 5.18 |
| rgb_strat | qnc3 | enc | 153.14 | 55.41 | 26.22 |
| rgb_strat | qoi_c | enc | 370.98 | 18.31 | 10.36 |
| rgb_strat | qnc3 | dec | 477.79 | 21.22 | 8.43 |
| rgb_strat | qoi_c | dec | 535.19 | 12.77 | 7.60 |
| rgba_strat | qnc3 | enc | 455.20 | 18.44 | 8.65 |
| rgba_strat | qoi_c | enc | 865.99 | 9.48 | 4.54 |
| rgba_strat | qnc3 | dec | 1276.54 | 7.79 | 3.18 |
| rgba_strat | qoi_c | dec | 1463.01 | 5.29 | 2.66 |

- 相对上游 MB/s：I420 编 **0.731×** / 解 **1.137×**；YUVA 编 **0.933×** / 解 **1.532×**；RGB 编 0.413× / 解 0.893×；RGBA 编 0.526× / 解 0.873×。YUVA 编 instr/B 12.12 略优于 QOY 12.25，I420 解 instr/B 16.27 优于 QOY 17.00。
- 相对 exp16 原型（短筛选，不同轮次/负载，仅供参考）：I420 编 31.47 vs 24.11 instr/B、解 16.27 vs 10.74；YUVA 编 12.12 vs 9.42、解 6.81 vs 4.54；RGB 编 55.41 vs 50.10、解 21.22 vs 18.51；RGBA 编 18.44 vs 17.01、解 **7.79 vs 9.12**（更快，1276.5 vs 1042.1 MB/s）。原因：YUV 对两预测器做完整 plan（含 escape 估算）而非原型的近似 score 剪枝；共享 get_block/重建走通用路径（LEFT 定宽统一用 3 次 SWAR 前缀和，未保留原型 w≤5 单乘法快路径）；RGB 区域语义简化并增加逐块 tag 模式分支。
- 全部 `hw_ok=1`；原始样本与 run_info 在 ignored build-ref16/run_time_*/、results/timing_*.json。

## 6 未达成项与限制

1. **YUVA 119/119 未达**：112/119，7 项小超（+14…+608 B）；与原型同源（宏组/A 子头固定开销，QOY 2×2 块级 run 粒度更细）。800 行优先，未追加块级微语法。YUVA strat 30/32。
2. **性能目标**：I420/YUVA 均未“编解双超上游”：I420 编 0.731× QOY3（原型 0.979×），YUVA 编 0.933×（原型 1.138×）；解码均超过上游（1.137×/1.532×）。RGB/RGBA 编码与解码未全面达到/超过原型（RGBA 解码除外）；RGB/RGBA 编码约为 QOI 的 0.41×/0.53× MB/s。
3. **布局**：仅四布局；I422/YUVA422P/I444/YUVA444P/NV12/NV12A 未实现（fmt flag 仅 0x00/0x24/0x01/0x15，其余 ERR_FLAGS）。
4. **线格式差异**：RGB 不支持 escape/palette/B2-mask，B2R 无 LONG_RUN/COPY_UP（FC/FD 拒绝）；RGB tag13=CONST，tag14/15 拒绝；YUV 的 tag13/14/15 为 escape。短块末字节未用高位不强制为 0（忽略）；无 CRC；小端主机（SWAR 依赖 little-endian）；最大宽高 65535。
5. **计时**：全部为短筛选（非静默窗口、3 轮、非独占，loadavg≈0.9–1.1），不可作为最终验收数字；需 lead 在静默窗口复测。
6. **测试**：实现者的 ASan/UBSan 覆盖合成 1296 例 + 真实 116 项（四 strat + bear + new4）；全量 762 项为 O2 回环。独立解码器交叉与 fuzz 已由 `qnc3-spec16`（826 参考流 + 24 合法手写流 + 43 非法流）与 `round16-verify`（240 编码流 + 13 容忍流 + 18,892 例 C-vs-Python 差分 + 2,208 回环 + 11,253 负向 + 35,250 变异 fuzz + ASan/UBSan 全量 + aarch64 QEMU）补齐，结果见 [qnc3-spec16/REPORT.md](../qnc3-spec16/REPORT.md) 与 [round16-verify/REPORT.md](../round16-verify/REPORT.md)。
7. **计行压紧与原型 bug（后验收发现，重要）**：724 counted 是高度压行后的口径（65,726 B、平均行长 84.2 字符、181 行 >120 字符、54 行 >200 字符、1,327 个分号）；按 `qoi-next-plan.md` 的“正常格式化后的纯 C 源码计数”约 1,250–1,400 行，**实质未满足正常格式化 ≤800 行预算**。此外 I420 比 exp16_yuv 原型小 7.58 MB 部分源于原型 `x16_emit16` 的 bug（`w==1 && c∈[2..6]` 时误写 3–5 B SPARSE-SMALL 而非 2 B 固定 w=1；c99ref16 修复了该问题），不能把字节差全部当作优化收益。两点的独立判断见 [round16/agy/post_round16_response.md](../round16/agy/post_round16_response.md)。

## 7 复现

```sh
bash research/qoi-next/c99ref16/build.sh     # 严格编译 + 合成 O2 + perf14 插件/驱动（build-ref16）
bash research/qoi-next/c99ref16/check.sh     # ASan/UBSan 合成 + 真实抽样回环
python3 -B research/qoi-next/c99ref16/count_lines.py --functions
python3 -B research/qoi-next/c99ref16/bench.py verify research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat
python3 -B research/qoi-next/c99ref16/bench.py time research/qoi-next/perf14/manifests/i420_strat.tsv i420_strat 3 80 20
python3 -B research/qoi-next/c99ref16/summarize.py
```

## 8 证据摘要

- 头文件 SHA-256：b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f；724 counted / 772 物理行。
- 测试：O2 `synthetic cases=1296 failures=0 negative_failures=0`；ASan 同结果；real O2 `items=762 failures=0 stream_bytes=1162703497`；real ASan `items=116 failures=0 stream_bytes=92166874`。
- 字节：results/bytes_summary.{json,csv}；逐项 results/verify_*.{json,csv}；逐项回环 results/real_bytes.csv。
- 性能：results/timing_{i420_strat,yuva_strat,rgb_strat,rgba_strat}.json、timing_summary.{json,csv}、timing_stdout.txt。
- 构建摘要与哈希：ignored bin/qoi-next-research/build-ref16/build_sha256.txt、logs/。
