# exp15 REPORT：独立 I420 实验码流 EX15（批量位 I/O、普通残差/异常分离、行与长零快速路径）

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/exp15/`（未跟踪新目录）与 ignored `bin/qoi-next-research/build-exp15/`。**未修改正式 QNC2/规范/参考，未新增正式操作码，未 stage/commit。** 用户已 staged 的 `research/qoi-next/bench-rounds/`（200 文件）未触碰。
- 性质：**独立实验格式 EX15（I420-only，私有位流）**，不是 QNC2 候选，不可与 QNC2 互操作；用于判断哪些结构能显著降低逐样本指令、还能剩多少字节/吞吐缺口。
- 口径：字节/回环/计数均为本机实际运行结果。计时为 **lead 协调的 CPU9/CPU6 短筛选（均非最终验收）**：v9screen/v9clean 为非独占筛选；v9quiet 在 lead 批准的短窗口内完成，随后被 lead 取消并指示 gate15 立即进入最终静默窗口。**这些计时均不能作为门槛结论**，只作方向性筛选证据。报告定稿时未再启动任何计时/重 CPU 任务。正式硬门槛以 lead 的 gate15 静默窗口为准。

## 0 结论摘要

1. **结构有效**：把 QNC2 的 Rice/变长逐值位操作换成“16 样本块 + 简化模式 + 批量位 I/O + SWAR（标量 64 位）”，I420 指令成本从 qn_combined 的 **84.46/43.66 instr/B（编/解）** 降到 EX15 的 **25.48/14.86 instr/B**（约 3.3×/2.9× 更少指令）；吞吐筛选上 EX15 相对 qn_combined 为 **2.69×/2.85×**（中位数之比；逐轮配对中位 2.733×/2.885×）、相对 qn_pruned 为 4.5×/5.1×。EX15 解码指令数已低于 QOY3 e2e（14.86 vs 17.00），但吞吐筛选只有 **0.905×** QOY3（中位数之比；逐轮配对中位 0.915×；cycles/B 更高、非独占测量）；EX15 编码指令仍高于 QOY3（25.48 vs 19.33），吞吐 0.902×（中位数之比；逐轮配对中位 0.827×）。两种口径下 ex15 编/解均未严格>上游。
2. **字节接近但未全部过门槛**：EX15 在固定 i420_strat 25 项合计 **29,708,818 B**，比 QOY3 e2e（33,749,197 B）小 **11.97%**，比 QNC2 工程 combined（27,244,649 B）大 9.04%；逐流严格小于 QOY3 为 **24/25**，唯一失败 **hphoto01**（EX15 78,012 B vs QOY3 74,142 B，+3,870 B=+5.22%）。未达到“每条码流严格小于上游”的硬门槛。
3. **去/留异常模式是核心速度—字节权衡**：去掉全部 escape/sparse 模式（`ex15_nosplit`，只留固定宽度、零/行/长零）可再省 **5.13 instr/B 编码**，吞吐筛选为 QOY3 的 **1.111× 编码 / 0.947× 解码**（中位数之比；逐轮配对中位 1.118×/0.974×，解码两种口径均未>上游），但字节 31,036,278 B、逐流仅 14/25；加上 escape/sparse 后编码指令 +5.13/B、编码吞吐降到 QOY3 的 0.902×（配对 0.827×），换回 1,327,460 B（24/25）。**要同时过吞吐与逐流字节，需要把模式估选成本再压下去，或做语法级改动（更大块/更强熵编码/更少模式）。**
4. **行快速路径与长零 run 同时省字节和指令**：row fast 只有 8.19% 行（5,273/64,384）适用，但省 17,009 B 且编/解各约 −0.36/−0.21 instr/B；长零（3 块起、8 位计数，>256 分块）省 416,083 B、解码 −0.56 instr/B。二者低风险、建议保留。
5. **是否需要标准级重构**：在本实验（16 样本块、1 位预测器+4 位标签、固定宽度/escape/sparse）内，工程手段（批量位 I/O、SWAR、gather/unpack、查表 CRC）已把主要成本从“逐样本位操作”移走；进一步同时追平 QOY3 吞吐并满足逐流字节，剩余空间主要在**模式估选/发射**和**hphoto01 这类平滑图的熵编码**。若只做工程优化而不动语法，估计难以同时达标；需 lead/用户决定是否接受更大块长/更多语法模式（这已属于标准级决策）。本报告不提出正式规范改动。

## 1 EX15 实验格式与实现

源码：[ex15.h](ex15.h)（732 物理行；实验头，不计入 800 行参考预算），[ex15_plugin.c](ex15_plugin.c)（perf14 插件 ABI），[tests_ex15.c](tests_ex15.c)，[real_check.c](real_check.c)，[bench.py](bench.py)，[count_stats.py](count_stats.py)，[build.sh](build.sh)，[check.sh](check.sh)。

私有码流（magic `EX15` + u32 w + u32 h；尾 4 B CRC32；I420 三平面顺序 Y、U、V）：

- 每行先 1 位 row fast 头（仅 `EX15_ROWFAST=1`）：0=普通块行；1=特殊行（1 位 kind：0=整行复制上一行，1=整行常量 + 8 位值）。首行不允许 copy-up。
- 普通行按 16 样本块切分（末块可小于 16）。
  - 预测器：每块在 y>0 时 1 位（0=LEFT，1=UP）；y=0 省略（隐含 LEFT）。LEFT 为行内前一样本/行首 0，UP 为上一行同列。
  - 4 位标签：0=零残差块；1..8=固定宽度 1..8（LEFT/UP 共用）；9..12=escape 基宽 2/3/4/5；13=sparse（非零位图 + 8 位值）；14=零 run（当前块后连续零块，8 位计数，>256 分块）；15=escape 基宽 6。
  - 所有固定宽度/escape 基值用 SWAR gather/unpack（64 位，对 8 个样本一批反转组合），16 样本拆为两个 8 样本组。
  - escape k：基值 = min(u, 2^k−1)，命中 2^k−1 的样本随后写 8 位原始 ZigZag 值；无位图。sparse：16 位非零位图 + 每个非零 8 位值。
  - 长零 run：encoder 对整块 LEFT 全零累积；UP 全零块单独累积；>=3 块起用标签 14 + 8 位计数（>256 分块），否则逐块标签 0。解码整段填充，UP 用 memcpy、LEFT 用 memset。
  - 残差计算用 SWAR：字节减法、ZigZag（`(2d)&0xfe ^ signmask`）、OR 折叠取宽度；阈值计数用 SWAR 比较 + 无 popcnt 的乘法求字节和（避免无 `-mpopcnt` 时 `__builtin_popcountll` 调用 libgcc）；解码用 SWAR 反 ZigZag、字节前缀和（LEFT）或字节加（UP）。
  - 位读/写器：64 位滑动窗口（读端 `unsigned __int128` acc，按需 refill），写端 `unsigned __int128` 攒位；CRC32 用运行时生成的 256 项表（一次初始化，单线程实验用；非线程安全，不要当产品实现）。
- 编译开关：`EX15_SPLIT`（0 关闭全部 escape/sparse，只留固定宽度/零/行/长零）、`EX15_ROWFAST`、`EX15_LONGZERO`、`EX15_SPLIT_MAXK`（当前代码 escape 最大 6，参数只保留历史用途）、`EX15_COUNTERS`（只计数构建，不用于计时）。构建脚本对 `ex15/nosplit/norow/nolong/plain` 与 `ex15_count` 分别编译。
- 对照：`qn_pruned`（perf14 工程版，copy799+公共路径+gap8 剪枝）、`qn_combined`（review-rate14 combined 工程实验，保持 QNC2 输出字节）、`qoy_e2e`（third_party/qoy.h，I420=3 通道，planar↔native 转换在计时内）。全部使用 perf14 `perf_driver.cpp`（`-O2 -std=c++14`，CPU 绑定、硬件 instructions/cycles、public 整图 API）。

设计取舍（实测后放弃/保留）：最初用“mask+base split k=2..5”和 sparse；随后加 escape k=2..6 并发现 split 几乎不再被选（k2 3,117 块、k3 630 块）→ 删除 split，保留 sparse；曾用 tag13 扩展 1 位放 escape7，结果总量 +10,768 B、hphoto01 反而 +118 B → 回退；长零计数从 16 位改 8 位、预测器从“LEFT 4 位/UP 8 位”改成“1 位预测器+4 位标签”后字节与指令均改善。以上均只在实验头内。

## 2 正确性与验证（实际运行）

- 合成测试 [tests_ex15.c](tests_ex15.c)：24 个尺寸 × 8 种图案（全零、常量、顺序、伪随机、隔行、低值随机、步进、稀疏异常）共 **192 例**；每例 encode→decode 逐字节回环、CRC 破坏拒绝、少 1 字节截断拒绝。O2：`synthetic cases=192 failures=0`；ASan/UBSan（`-O1 -g -fsanitize=address,undefined`、`detect_leaks=1`、`halt_on_error=1`）：**exit=0、0 failures**。尺寸含 1×1、1×7、2×1、2×2、3×5、7×9、8×8、15×17、16×16、17×5、31×17、32×32、33×19、48×33、64×48、123×77、257×129、4096×2、8192×2、5000×3，覆盖部分块、奇宽高、>256 零块分块。
- 真实固定子集：`research/qoi-next/perf14/manifests/i420_strat.tsv` 25 项、raw 95,595,682 B（不修改 raw）。[real_check.c](real_check.c) 逐项 encode/decode+memcmp：O2 **25/25、failures=0、stream_bytes=29,708,818**；ASan/UBSan 同 25 项 **exit=0、failures=0**（日志在 ignored `build-exp15/*_san.log`）。
- perf driver 验证：[results/verify_final.json](results/verify_final.json) 对 8 个 label×25 项 `own_public_ok` 全通过、`failures=[]`；同时验证了 qn_pruned/qn_combined/qoy_e2e 参考输出。
- CRC 为自洽检验（未单独与 zlib 对拍）；格式未做负向 fuzz/所有截断前缀；未做多线程/跨平台。**未对 25 项之外的数据或 YUVA/RGB 做回环。**

## 3 码流字节（固定 i420_strat，25 项）

来自 [results/verify_final.json](results/verify_final.json)（与 verify_v9 相同）：

| label | 总字节 | vs QOY3 总差 | 逐流严格<QOY3 | vs QNC2 combined 总差 |
|---|---:|---:|---:|---:|
| **ex15**（escape+sparse+rowfast+longzero） | **29,708,818** | **−4,040,379（−11.97%）** | **24/25** | +2,464,169（+9.04%） |
| ex15_nosplit（关所有 escape/sparse） | 31,036,278 | −2,712,919（−8.04%） | 14/25 | +3,791,629（+13.92%） |
| ex15_norow（关 rowfast） | 29,725,827 | −4,023,370（−11.92%） | 24/25 | +2,481,178 |
| ex15_nolong（关长零 run） | 30,124,901 | −3,624,296（−10.74%） | 20/25 | +2,880,252 |
| ex15_plain（全关，仅固定宽度+零块） | 31,666,515 | −2,082,682（−6.17%） | 10/25 | +4,421,866 |
| qn_combined (= qn_pruned 输出同流) | 27,244,649 | −6,504,548（−19.27%） | 25/25（review-rate14 固定子集记录） | 0 |
| qoy_e2e（QOY3，布局转换计时内） | 33,749,197 | 0 | — | — |

- **唯一失败项 hphoto01**：EX15 78,012 B vs QOY3 74,142 B（+3,870 B，+5.22%），QNC2 73,747 B；该项长零 run 与行快速路径都贡献明显（关长零 130,047 B、关 rowfast 80,417 B），差距主要来自 QNC2 对“大量零 + 少量小残差”的 Rice/tag14 级熵编码。其余 24 项均严格更小；EX15 整体仍比 QNC2 大 9.04%。
- 所有 label 对同一 raw 逐项回环成功；字节仅统计完整流（含 12 B 头 + 4 B CRC）。

## 4 结构覆盖率（计数构建，非计时）

来自 [results/mode_counts.json](results/mode_counts.json)（i420_strat 25 项聚合计）：

| 计数 | 数值 | 说明 |
|---|---:|---|
| enc_row_normal / row_copy / row_const | 59,003 / 5,273 / 108 | 行 fast：8.19% 行 copy-up、0.17% 常量行（64,384 行） |
| LEFT-zero 整块（run 前） | 1,187,975 | 全零 LEFT 块 |
| UP-zero 整块（拦截） | 454,428 | 全零 UP 块（行内重复段） |
| enc_long_zero_runs / enc_up_long_zero_runs | 100,091 / 30,462 | 长零/UP 长零 run 发射次数 |
| enc_kind_fixed | 3,235,485 | 固定宽度块（72.9% of 4,441,065 个非 pending LEFT/UP 块） |
| outlier 模式合计 | 742,782 | 16.7% of 4,441,065；其中 sparse 168,250、escape2 181,852、escape3 167,000、escape4 112,854、escape5 77,845、escape6 34,981 |
| 固定宽度分布 w1..w8 | 414,093 / 1,000,771 / 612,231 / 495,099 / 322,341 / 264,529 / 98,013 / 28,408 | 占比 12.8/30.9/18.9/15.3/10.0/8.2/3.0/0.9% |
| dec_zero_tag_blocks / dec_longrun_zero_blocks | 645,436 / 1,005,337 | 解码零块与长零展开块数 |

结论：固定宽度 1..4 占固定块的 77.9%，是 SWAR 批量打包/解包的主要收益来源；escape/sparse 覆盖约 17% 非零块，换来显著字节节省；行 copy-up 与长零覆盖 UI/屏幕/平滑内容。

## 5 指令/周期/吞吐筛选（**非最终验收**）

### 5.1 配置与警告

- 环境：Intel i9-9900K（16 逻辑核）、WSL2、GCC/G++ 16.2.1、`-O2`、标量、无 `-march=native`、无 SIMD/CUDA；perf_event_open instructions/cycles（exclude_kernel/hv），单线程整图 public API；v9screen/v9clean 固定为 **logical CPU9**（lead 协调；当时 gate15 校验在 CPU6 并行）；v9quiet 固定为 **logical CPU6**（lead 批准的独立短窗口，measurement 完成于 04:17:46，随后该窗口被 lead 取消以进入 gate15 最终静默窗口；非 gate 证据）。
- **v9clean**：4 label（ex15、ex15_nosplit、qn_combined、qoy_e2e），3 rounds，target 60 ms，warmup 20 ms，seed 1595；loadavg 3.17→3.34；24 行 raw 样本，全部 `hw_ok=1`、`cpu=9`；运行 [results/timing_v9clean.json](results/timing_v9clean.json)。
- **v9screen**：8 label（另含 ex15_norow/nolong/plain、qn_pruned），2 rounds，target 40 ms，warmup 15 ms，seed 1595；loadavg 3.49→3.85；32 行样本全部 `hw_ok=1`、`cpu=9`；运行 [results/timing_v9screen.json](results/timing_v9screen.json)。v9clean/v9screen 都**不是独占静默窗口**（CPU6 上另有 gate15 correctness 驱动运行、系统 loadavg≈3.2–3.9），仅作筛选；不得代替 gate15 最终窗口。
- **v9quiet**（窗口随后被取消）：4 label（ex15、ex15_nosplit、qn_combined、qoy_e2e），3 rounds，target 60 ms，warmup 20 ms，seed 1595；运行前确认 CPU6 空闲、bench.lock 可用、无其他 perf_driver；loadavg 1.34→1.27；24 行样本全部 `hw_ok=1`、`cpu=6`；运行 [results/timing_v9quiet.json](results/timing_v9quiet.json)，measurement elapsed≈14.93 s。**lead 随后取消该复测窗口并要求立即终止；实际进程已自然结束（pgrep 无 bench.py/build-exp15/driver 残留，driver.log 有 measurement done），自此未再启动任何计时/重 CPU 任务；本数据仅留档为筛选，明确不作 gate 最终证据。**
- 计时包含 public API 的 malloc/free、CRC、插件调用与 driver 开销。

### 5.2 v9clean（主筛选，3 轮）

| label | MB/s 编 | MB/s 解 | instr/B 编 | instr/B 解 | cycles/B 编 | cycles/B 解 |
|---|---:|---:|---:|---:|---:|---:|
| ex15 | 289.20 | 423.35 | 25.48 | 14.86 | 14.51 | 9.94 |
| ex15_nosplit | 356.48 | 442.88 | 20.35 | 14.27 | 11.73 | 9.40 |
| qn_combined | 107.58 | 148.37 | 84.46 | 43.66 | 38.52 | 27.87 |
| qoy_e2e（QOY3） | 320.77 | 467.77 | 19.33 | 17.00 | 12.63 | 8.96 |

口径并列（verify15 审阅指出原表只列了“中位数之比”；现并列两种口径，结论均不变）：
- **中位数之比** = median(A MB/s) / median(B MB/s)；
- **逐轮配对中位** = median_rounds(A_round / B_round)，同一 round 内同驱动配对（审阅/模板口径）。

| 比较（A/B，>1=更快） | 中位数之比 编/解 | 逐轮配对中位 编/解 |
|---|---:|---:|
| ex15 / QOY3 | 0.902 / 0.905 | 0.827 / 0.915 |
| ex15_nosplit / QOY3 | 1.111 / 0.947 | 1.118 / 0.974 |
| ex15 / qn_combined | 2.688 / 2.853 | 2.733 / 2.885 |
| ex15_nosplit / qn_combined | 3.314 / 2.985 | 3.274 / 2.883 |
| qn_combined / QOY3 | 0.335 / 0.317 | 0.337 / 0.321 |

- ex15 / QOY3：**两种口径下编码、解码吞吐均<1**（编 0.902/0.827、解 0.905/0.915），**未严格>上游**；instr/B 为 1.318×（多 31.8%）编、0.874×（少 12.6%）解；cycles/B 1.149× 编、1.109× 解。
- ex15_nosplit / QOY3：编码 >1（1.111/1.118），但**解码两种口径均<1**（0.947/0.974）→ 未达“编码、解码都严格>上游”；且逐流字节仅 14/25。instr/B 1.053× 编、0.839× 解；cycles/B 0.929× 编、1.049× 解。
- ex15 / qn_combined：两种口径约 2.7–2.9×（编 2.688/2.733、解 2.853/2.885）；instr/B 84.46→25.48（−69.8%）、43.66→14.86（−66.0%）。ex15 相对 qn_pruned（v9screen：62.41/79.67 MB/s、109.48/64.33 instr/B）吞吐约 4.5×/5.1×（中位数之比 4.541/5.105；逐轮配对中位 4.540/5.117）。
- qn_combined / QOY3：0.335/0.317（配对 0.337/0.321），两种口径均<1 — 与 review-rate14 所述“工程优化后仍只约 30–55%”一致。

### 5.3 结构消融（v9screen，2 轮；MB/s 仅参考，instr/B 更稳定）

| variant | 总字节 | 逐流<QOY3 | MB/s 编/解 | instr/B 编/解 | cycles/B 编/解 |
|---|---:|---:|---|---|---|
| ex15（全开） | 29,708,818 | 24/25 | 283.41 / 406.75 | 25.48 / 14.86 | 14.83 / 10.22 |
| ex15_nosplit（关 escape/sparse） | 31,036,278 | 14/25 | 369.30 / 447.50 | 20.35 / 14.27 | 11.26 / 9.19 |
| ex15_norow（关行 fast） | 29,725,827 | 24/25 | 282.74 / 442.67 | 25.84 / 15.07 | 14.91 / 9.53 |
| ex15_nolong（关长零 run） | 30,124,901 | 20/25 | 256.09 / 414.19 | 25.60 / 15.42 | 16.15 / 10.13 |
| ex15_plain（全关） | 31,666,515 | 10/25 | 353.69 / 447.83 | 20.68 / 15.29 | 11.69 / 9.27 |
| qoy_e2e | 33,749,197 | — | 324.39 / 423.72 | 19.33 / 17.00 | 12.55 / 9.69 |
| qn_pruned | 27,244,649 | 25/25（记录） | 62.41 / 79.67 | 109.48 / 64.33 | 69.27 / 53.10 |

（qn_combined 在 v9screen 为 108.42/142.14 MB/s、84.46/43.66 instr/B。）

消融读数：
- **异常分离/escape 模式**：字节 −1,327,460（−4.28% 相对 nosplit），逐流 14→24；代价编码 +5.13 instr/B（+25%）、解码 +0.59 instr/B；吞吐编 −23%、解 −9%（筛选，非独占）。这是当前最大速度成本，也是 hphoto01 类字节收益来源。
- **行 fast**：字节 −17,009 B、编码 −0.36 instr/B、解码 −0.21 instr/B；覆盖 8.19% 行。低风险保留。
- **长零 run**：字节 −416,083 B（+2.4% 相对 nolong）、解码 −0.56 instr/B、编码 −0.12；保留。
- **批量位 I/O/SWAR**：对比 qn_pruned/combined 的指令差（84.46→25.48）是最大单项；但本报告未做“同一语法下逐项开关批量位 I/O”的独立单变量计时（仅以 qn_combined 与 EX15 的整格式对照，及早期 16 样本与 8 样本/掩码 split 原型观察）。这是一处归因限制。

### 5.4 v9quiet（CPU6 独立短窗口、窗口随后被取消；仅筛选留档，非 gate 证据）

| label | MB/s 编 | MB/s 解 | instr/B 编 | instr/B 解 | cycles/B 编 | cycles/B 解 |
|---|---:|---:|---:|---:|---:|---:|
| ex15 | 307.82 | 455.65 | 25.48 | 14.86 | 13.63 | 9.05 |
| ex15_nosplit | 396.67 | 501.94 | 20.35 | 14.27 | 10.18 | 8.40 |
| qn_combined | 124.23 | 156.94 | 84.46 | 43.66 | 33.15 | 26.38 |
| qoy_e2e（QOY3） | 370.99 | 482.90 | 19.33 | 17.00 | 11.15 | 8.63 |

- 这次 3 轮 CPU6 短筛选中：ex15/QOY3 中位数之比 0.830× 编、0.944× 解，逐轮配对中位 0.842× 编、0.938× 解（两种口径编/解均未>上游）；ex15_nosplit/QOY3 中位数之比 1.069× 编、1.039× 解，逐轮配对中位 1.097× 编、1.033× 解（但字节仅 14/25）；ex15/qn_combined 2.478×/2.903×（配对 2.513×/2.898×）；instr/B 与 cycles/B 与此前一致量级。**lead 随后取消该窗口并进入 gate15 最终静默；上表不得用于验收/门槛结论，仅说明方向与 v9clean 一致（两种口径下 ex15 编/解均未>QOY3）。**

## 6 解释与建议（与本轮硬门槛的关系）

- 与上游的差距已从“逐样本 Rice 位流/标签”变成两件更具体的事：
  1. **编码模式估选/发射**：EX15 为在固定宽度/escape2..6/sparse 间做精确最优，每块多次 SWAR 阈值计数和分支，约 +5.1 instr/B；这直接吃掉 nosplit 相对 QOY3 的编码优势。可行工程方向：更粗的模式预判/剪枝（例如固定阈值只评估邻接两个 escape）、把模式选择移出热循环或按块分组批量估计、靠更大块摊薄；但会重新损失字节。
  2. **解码吞吐**：EX15 解码指令已少于 QOY3（14.86 vs 17.00 instr/B），但 cycles/B 9.94 vs 8.96、候选筛选吞吐 0.905×（中位数之比；逐轮配对中位 0.915×，两种口径均<1）。原因可能包括分支（tag 分发、escape 位掩码循环、行 fast）、位读窗口的 u128 移位、LEFT 前缀和依赖链/缓存局部性；需更干净的独占窗口和更细的剖析（perf annotate/hotspot）才能归因。**不能仅凭指令数宣称超过上游。**
  3. **hphoto01 字节**：EX15 与 QOY3 差 3,870 B（+5.22%），QNC2 靠 Rice/tag14 类小值变长码取得该项 73,747 B。要过“逐流严格小”门槛，需要给 EX15 增加一种对“零/小残差为主”更高效的符号编码（例如 tag14 式 1–4 位小值 + 12 位异常），或更大块/更强语法；这会使解码路径更长，需要与吞吐门槛一起权衡。
- 因此：**在“不得增加正式操作码/不动正式 QNC2”的约束下，把现有 QNC2 工程优化到同时 > QOY3 编码/解码概率不大；独立实验表明，新块语法 + 批量位流能把指令差距消掉大半，但 EX15 仍不能在字节与吞吐两项同时达标（24/25 流、编/解中位数之比 0.902×/0.905×、逐轮配对中位 0.827×/0.915× QOY3）。是否进入标准级重构（块长、模式集合、熵编码）应由 lead/用户根据本轮 gate 结论决定。** 本报告不声称通过硬门槛。

## 7 限制、未完成与边界

- **未完成/未达标**：EX15 逐流 24/25（hphoto01 失败）；筛选吞吐编/解均未严格>QOY3（中位数之比 0.902×/0.905×；逐轮配对中位 0.827×/0.915×）；nosplit 虽编码 1.111×/1.118×（两种口径）但字节 14/25、解码 0.947×/0.974×（两种口径均<1）。全部计时为**非最终、非独占/已取消窗口**短筛选（2–3 轮、60ms/40ms target、loadavg≈1.3–3.9），无 bootstrap CI，不得用于验收/门槛结论。
- **数据边界**：仅 perf14 `i420_strat` 25 项（固定分层子集，95,595,682 B），不是完整 320 项，也不是新留出；未覆盖 RGB/RGBA/YUVA/Alpha（Alpha 全分辨率/隐藏色不适用本实验）；未做新素材泛化。字节数字不能外推到其他布局或总体。
- **实现边界**：只验证 GCC x86-64 little-endian、WSL；依赖 `unsigned __int128`、`__builtin_ctz/clz`、非对齐 `memcpy`；未测 Clang/ARM/32 位。CRC/表初始化是单线程惰性初始化（非线程安全，非产品）。未做完整非法流/所有截断前缀/巨大尺寸的健壮性矩阵；未与 zlib 对拍 CRC。仅合成+25 实流回环，不是形式化证明。
- **归因限制**：没有对“仅批量位 I/O 的单独开关”（同一语法）或“每个 escape 模式的单变量”做干净计时；instr 差异来自整变体编译（代码布局/内联可能影响），与 review-rate14 的代码布局警示同类。qn_pruned/qn_combined 的输出相同但编译实现不同，不能把差异当算法因果。
- **未触碰**：正式 QNC2 头/规范/参考、用户已 staged 的 `bench-rounds` 与 ignored review 输入、其他 agent 文件；未 `git add/commit/stage`。实验源码仅位于未跟踪的 `research/qoi-next/exp15/`，构建/大日志/流位于 ignored `bin/qoi-next-research/build-exp15/`。
- **后续若继续**：①在 lead 的静默窗口复测 EX15 vs QOY3/qn_combined（当前筛选只作方向）；②加 hphoto01 目标的小值/零主导模式并与 QOY3 逐流对拍；③做模式估选的降低（按块预判/组合表）或把块长 32 作为新实验（可能同时省标签与估选、但需重写）；④独立复核/验证（verify15）后再谈标准级决定。

## 8 复现

从 worktree 根目录（WSL）执行；需要 GCC/G++、Python3、perf_event_open（CPU9 空闲且 lead 允许短筛选时再运行 time）：

```sh
# 构建：driver、8 个插件（ex15/nosplit/norow/nolong/plain/qn_pruned/qn_combined/qn_ref/qoy_e2e）、count 插件、测试
bash research/qoi-next/exp15/build.sh
# 合成/真实回环 + ASan/UBSan（exit 0；日志在 ignored build-exp15）
bash research/qoi-next/exp15/check.sh
# 仅验证/字节（不测速）：全部 8 个 label × 25 项
python3 -B research/qoi-next/exp15/bench.py verify final
# 计数构建（结构覆盖率；不用于计时）
python3 -B research/qoi-next/exp15/count_stats.py
# 非验收短筛选（CPU9；建议用 EX15_LABELS 选 4 个关键 label；先确认无其他重任务/lead 允许）
EX15_LABELS=ex15,ex15_nosplit,qn_combined,qoy_e2e   python3 -B research/qoi-next/exp15/bench.py time v9clean 3 60 20
```

- `bench.py` 默认 `--cpu 9`（可用环境变量 `EX15_CPU=6` 等覆盖，供 lead 指定的干净窗口使用）、`--modes public`、`--ops encode,decode`；verify 用 `--samples 0`（不进入计时）；time 的运行目录/日志在 ignored `build-exp15/run_*`。脚本在 `bench.lock` 被占用时拒绝 time；本次未抢占 gate15 锁，使用 CPU9。等待 lead 的干净窗口复测仍为筛选、非门最终。
- 关键证据：`research/qoi-next/exp15/results/{verify_final.json,verify_v9.json,mode_counts.json,timing_v9clean.json,timing_v9screen.json,timing_v9quiet.json}`；ignored `bin/qoi-next-research/build-exp15/{build.log,tests_ex15_san.log,real_check_san.log,run_time_v9clean/,run_time_v9screen/,run_time_v9quiet/}`。全部 timing 文件仅为筛选，不是 gate 最终证据；v9quiet 窗口已被 lead 取消。
- 结果目录中的 `verify_v1..v8`、`timing_screen1/opt1/v7screen` 是较早格式的迭代历史（对应当时的头与字节/指令，不是当前 EX15）；当前结论只看 `verify_final`、`verify_v9`、`mode_counts`、`timing_v9clean/v9screen/v9quiet`（全部 timing 仅筛选，v9quiet 窗口已被 lead 取消；均非 gate 最终）。
- 关键 SHA-256（本次最终源码）：`ex15.h` `bb4d6d2aac12e1d3291c048a752be3d28b2dbbb8c44516fb5a870bf169622db2`（732 行）；`ex15_plugin.c` `a616feaba7a3a03a4690e3b33bda752463a677b83e652b885521e927ef24e1eb`；`tests_ex15.c` `bf27d70a9e1e3fbaf32527951de8b45015f1b30c992df2f7a7b6c2e4cdb22751`；`real_check.c` `dd797211679cec0431c8e47960859d58525fb11ef1ab78d168d05366cf525626`；`bench.py` `07204ca3a20413ef61db21cafb46b8f0f68d3ebdad07e8cdc923115c34686059`（仅增加 EX15_CPU/EX15_LABELS 可用性，不改计时口径）；`count_stats.py` `7cafd1304c2c9c698525bd4ab6abb98063c204a547bc54bdff1efe2e01824f40`；`build.sh` `18873e27a90b4253c4fe58ed21f08952ebb043908168425bcf9e8568a7ad78fb`；`check.sh` `9587db557cce2f88234b4e5fae8326b4edd1aae73600feacbcad55b0c33706d1`。

**最终状态：EX15 独立实验完成（正确性/字节/计数/筛选与报告均已落盘；未 stage/commit；未改正式实现）。未达本轮硬门槛：逐流 24/25，筛选吞吐中位数之比 0.902×/0.905×、逐轮配对中位 0.827×/0.915× QOY3（两种口径编/解均<1）；gate15 最终结果不由本报告替代，是否做标准级重构由 lead/用户决定。**
