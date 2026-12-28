# perf14 REPORT：第十四轮标量性能基准（工程优化、QOY 布局端到端、完整/分层集与指令周期）

- 树/任务：`tree-8b8163e81cc6c6a2`，`perf14`，共享 `task-78`。
- 分支基线：`c339740`（`feat-qoi-next`）；写入范围仅 `research/qoi-next/perf14/` 与 ignored `bin/qoi-next-research/build-perf14/`。未修改正式 C99/C++/规范或旧目录，未 `git add`/`commit`/stage。
- 口径：性能为 WSL2 本机标量整图实际计时；字节/SHA/指令/周期均为实际运行结果。窗口时长预排为估算，已与测量值分列。所有百分比均标明分母；copy799 以 qn798 为 baseline，gap8 以 qn_nogap 为 baseline（`saved_pct=(baseline-variant)/baseline`）。

## 0 结论摘要

- 验证全部通过：10 个完整/回归验证组 failures=0（verify_items 5288 行；expected 798/copy799 646/646；raw audit 906 行 0 失败）；qn798 交叉解码优化流全部通过；分层计时集 public+prealloc own verify 全部通过；QOY I420=3 通道/YUVA=4 通道与 core/e2e 布局口径通过；upstream 已知值 11/11。构建 23 个哈希核对一致。
- 两段静默窗口共 14 runs、1300 个原始样本，全部 `cpu=6`、`hw_ok=1`；指令/周期计数在本机 perf_event_open 可用。Window A（strat 8 套件）suite elapsed 合计 927.65s（wall 00:39:25–00:55:00，约 15m35s）；Window B（full_refs_alpha 6 套件）suite elapsed 合计 2637.32s（wall 约 44m04s），总计计时 59m25s。
- 标量工程优化（`qn_pruned` vs `qn_base`，public，配对中位速度比）在 Window A 四布局均显著：encode RGB 1.167×、RGBA 1.152×、I420 1.512×、YUVA 1.902×；decode RGB 1.654×、RGBA 1.394×、I420 1.565×、YUVA 1.669×。Window B 完整集上保持主要方向：RGB enc/dec 1.152×/1.698×、I420 1.710×/1.554×、YUVA 1.966×/1.407×（decode CI 0.964–2.253，4/5）、RGBA enc 1.090×（CI 0.968–1.282，不显著）/dec 1.371×（5/5）。
- gap8 下界剪枝与发射成本：在 strat YUVA 上 `qn_pruned/qn_common` encode 1.409×（CI 1.286–1.446，7/7），剪枝是 gap8 编码的主要工程收益；完整集 YUVA 119 上 gap8 相对无 gap8 省 473,912B（2.122786%，baseline=nogap），main7 省 4.700617%；计数版整集 checks 8,424,773、skips 6,366,363（75.567%）、gap8_emits 454,439。完整集 `qn_nogap/qn_pruned` encode 1.089×（CI 0.984–1.151，4/5），即保留 gap8 后相对无 gap8 仅再慢约 8–9%；因 full 按 lead 决定未计 qn_common，完整集不能单独分离剪枝收益。
- copy799 / 合并参考：RGBA full144 省 132,268B（0.339766%）、full148 省 133,263B（0.329980%）、main7 省 4,078B（1.238554%）、bear r13n00 省 2,909B（1.186059%）。速度上 RGBA full `qn_copy799_orig/qn798` encode 1.002×（CI 0.950–1.135），`qn_merged/qn798` encode 1.016×（CI 0.990–1.178）、decode 1.030×（CI 0.990–1.056，4/5）；未发现 copy799 编码策略的可测回退。`qn_merged` 相对 qn798 在 I420/YUVA strat decode 1.282×/1.325×、YUVA full decode 1.344×（I420 7/7、YUVA 5/5），但 I420 strat encode 0.973×（CI 0.928–0.993，1/7）与 YUVA full encode 0.937×（CI 0.931–1.045，2/5）提示合并读路径在 I420/部分 YUVA 编码上可能略慢，需按布局区分结论。
- QOY 布局端到端：strat public 上 `qoy_core/qoy_e2e` I420 encode/decode 1.162×/1.335×、YUVA 1.406×/1.710×（即计时内平面↔原生块转换使吞吐降低约 14%–41%）。完整集只有 e2e：`qoy_e2e/qn_pruned` encode/decode I420 5.705×/5.245×、YUVA 4.497×/3.409×（QOY 仍更快，但比较包含不同布局与压缩语义）。
- 仍无法追平上游：完整集 `qoi_c/qn_pruned` RGB 4.341×/2.924×、RGBA 4.067×/3.106×；`lz4_fast/qn_pruned` 四布局 6.18–9.73× encode /13.57–22.22× decode；`qoy_e2e/qn_pruned` 3.41–5.71×。指令/周期亦支持该差距（如 I420 full qn_pruned encode 114.55 instr/B、64.06 cyc/B，LZ4 9.78 instr/B、6.47 cyc/B）。未达到“编码时间与指令数胜过 LZ4 Fast”的目标；四布局上 QOI Next 与 QOI/QOY e2e/LZ4 均有数倍差距。这符合 perf13 的预期，本轮补充了统一缓冲、布局 e2e、指令周期与完整集证据。
- 分层不能外推到完整集绝对吞吐：`qn_pruned` public 从 strat 到 full：RGBA encode 198.4→140.2、decode 324.9→259.0 MB/s；YUVA 170.2→124.8、325.5→187.8 MB/s；I420 64.2→63.2、83.8→76.6；RGB 82.5→76.0、163.5→146.6。配对工程收益多数仍在完整集出现（RGBA encode 与 YUVA decode 在 n=3/5 下不显著），但绝对速度必须用完整集报告。

## 1 变体、构建与验证

### 1.1 变体

| label | 来源/改动 | 用途与口径 |
|---|---|---|
| `qn_base` | `research/qoi-next/copy799/qoi_next.h` + bench-only `*_into` API（探针 `refpre`，919 物理行） | copy799 编码策略基线；公开 API 与 into API 均计时 |
| `qn_common` | `qn_base` + 1 KiB CRC 表、小端 8B 宽读（尾端精确字节）、Rice 6 项和手动展开（`common`，965 物理行） | 工程公共路径第一步；仅 strat 计时 |
| `qn_pruned` | `qn_common` + gap8 下界剪枝（`pruned`，982 物理行） | 工程最终变体；计时版关闭计数；输出与 `qn_base` 逐字节一致 |
| `qn_nogap` | `qn_common` 中 `gap8=0`（`nogap`，966 物理行） | 无 gap8 对照；输出在 YUVA 上变大，其余布局同 base |
| `qn_count` | `qn_pruned` + `QN_PROBE_COUNTERS` | 仅产生 gap8 跳过/发射计数，不参与计时 |
| `qn798` | `research/qoi-next/c99ref12/qoi_next.h`（SHA `d8d2a977…`） | 旧四布局 798 参考基线；无 into API，仅公开模式计时 |
| `qn_copy799_orig` | `research/qoi-next/copy799/qoi_next.h`（SHA `5dbf37e7…`） | 原始 copy799 参考；公开模式 |
| `qn_merged` | `research/qoi-next/c99ref14/qoi_next.h`（799 计行八布局候选，SHA `fb08f733…`） | 本轮合并参考；与 `review-rate13/proto`（SHA `c514d01a…`）仅头注释不同，重编译 `.so` 逐字节相同 |
| `qoi_c` | `third_party/qoi.h`（SHA `34e75142…`） | RGB/RGBA 上游；public 每次 malloc，prealloc 用 runtime allocator hook 返回调用方缓冲 |
| `qoy_core` | `third_party/qoy.h`（SHA `be5bd322…`），I420=channels 3，YUVA=channels 4 | 原生块输入在计时外 prepare、解码返回原生块；仅 strat 计时 |
| `qoy_e2e` | 同上，平面↔原生块转换在调用内 | 布局端到端口径；strat 与完整集计时 |
| `lz4_fast` | 系统 liblz4 1.11.1，raw block，acceleration=1 | 上游对照；无 frame/checksum |

构建：g++ 16.2.1 `-O2 -std=c++14` driver；gcc `-O2 -std=c99` 插件；无 `-march=native`、无 SIMD/显式向量标志。driver SHA-256 `b55ec789…`；插件 SHA 完整列表见 [results/build_info.json](results/build_info.json)（23 项构建哈希）。`qn_merged` 由 c99ref14 编译，构建 `.so` SHA-256 `5c75030b…`，与 review13 proto 构建逐字节相同。探针头物理行仅记录，不纳入 800 计行参考预算。

### 1.2 输出、回环、交叉解码与 SHA

`run_verify.py --reuse`（elapsed 697.7s）对 10 组清单执行：每项 qn_base/qn_common/qn_pruned/qn_count/qn_nogap 编码、own decode、可用时 public/prealloc 输出逐字节比较、以 qn_base 为解码器交叉解码；refs qn798/qn_copy799_orig/qn_merged 编码、own decode，并与 base、记录 SHA/字节比对。结果 **failures=0**，`verify_items.csv` 5288 行，raw audit 906 行 0 失败。

| 组 | items | raw bytes | probe modes | base 流字节 | nogap 流字节 | 记录 798/copy799 检查 |
|---|---:|---:|---|---:|---:|---|
| rgba_full148 | 148 | 318,129,564 | public,prealloc | 40,251,951 | 40,251,951 | 148/148, 148/148 |
| yuva_full119 | 119 | 187,906,340 | public,prealloc | 21,851,087 | 22,324,999 | 119/119, 119/119 |
| i420_full320 | 320 | 2,078,679,780 | public | 618,922,107 | 618,922,107 | 320/320, 320/320 |
| rgb_full59 | 59 | 1,161,307,146 | public | 373,122,995 | 373,122,995 | 59/59, 59/59 |
| new4_rgba | 4 | 4,724,304 | public,prealloc | 1,455,071 | 1,455,071 | 4/4, 4/4 |
| new4_i420 | 4 | 1,771,814 | public,prealloc | 511,741 | 511,741 | — |
| new4_yuva | 4 | 2,952,890 | public,prealloc | 699,393 | 704,659 | — |
| bear_rgba | 1 | 8,388,608 | public,prealloc | 242,357 | 242,357 | bear 记录 1/1 |
| bear_i420 | 1 | 3,145,728 | public,prealloc | 203,325 | 203,325 | — |
| bear_yuva | 1 | 5,242,880 | public,prealloc | 262,061 | 280,619 | bear 记录 1/1 |

- qn_common/qn_pruned/qn_count 在全部布局与 qn_base 逐字节同流；qn_merged/qn_copy799_orig 与 copy799 记录一致；qn798 在 RGB/I420/YUVA 三个布局与 base 同流、在 RGBA 保持 798 旧流（base=copy799）。RGBA full148（含 full144 子集）逐项对记录 798/copy799 通过；YUVA 119 项对旧记录逐项通过；i420/rgb 对记录通过。既有目录在中断前的旧日志曾出现一次 i420 row-count mismatch；最终复算 i420 probes 1600 行/refs 960 行与期望一致，本次 --reuse 通过，verify14 独立复算也确认 0 mismatch。
- 交叉解码：`cross_decode_798.json` 中 qn798 公开 API 成功解 qn_base 全部 148/119/320/59/4/4/4/1/1/1 项（YUVA 另含 qn_nogap 119/4/1 项），failures=[]。
- 分层计时集：`verify_timing_sets.py` 对 RGB/RGBA/I420/YUVA strat 的每个计时插件执行 public+prealloc own verify（encode 输出逐字节比对 public，decode memcmp raw），failures=[]（[results/timing_sets_verify.csv](results/timing_sets_verify.csv)）。
- QOY 语义：`check_qoy_semantics.py` 核对 qoy_core prepared 字节 == cw·ch·(6 或 10)（I420 25/25、YUVA 32/32），qoy_e2e prepared == planar raw（25/25、32/32），public+prealloc 全通过。I420 strat 25 项中 5 项奇尺寸有原生块对齐填充，最大 2,058 B；YUVA strat 32 项无填充。
- 上游/参考已知值：`check_upstream_known.py` 11/11 匹配；r12n00 QOI RGBA 27,386 B / `af318a61…`，QOY4 YUVA 11,849 B / `459e0b60…`；QOY core/e2e 流逐字节一致；qn_merged=qn_base（RGBA 21,580 B，YUVA 11,399 B，I420 9,694 B）。
- 硬件计数器可用性：perf_event_open 两事件 fd=3/4，Window A 924/924、Window B 376/376 样本 `hw_ok=1`，共 1300/1300。

### 1.3 字节节省（baseline-relative）与 gap8 计数

| view | comparison | baseline | baseline B | variant | variant B | delta B | saved % |
|---|---|---|---:|---|---:|---:|---:|
| rgba_full148 | copy799_vs_798 | qn798 | 40,385,214 | qn_copy799_orig | 40,251,951 | 133,263 | 0.329980 |
| rgba_full144 | copy799_vs_798 | qn798 | 38,929,148 | qn_copy799_orig | 38,796,880 | 132,268 | 0.339766 |
| rgba_main7 | copy799_vs_798 | qn798 | 329,255 | qn_copy799_orig | 325,177 | 4,078 | 1.238554 |
| bear_rgba | copy799_vs_798 | qn798 | 245,266 | qn_copy799_orig | 242,357 | 2,909 | 1.186059 |
| new4_rgba | copy799_vs_798 | qn798 | 1,456,066 | qn_copy799_orig | 1,455,071 | 995 | 0.068335 |
| rgba_strat | copy799_vs_798 | qn798 | 3,558,889 | qn_copy799_orig | 3,541,551 | 17,338 | 0.487175 |
| yuva_full119 | gap8_vs_nogap | qn_nogap | 22,324,999 | qn_base | 21,851,087 | 473,912 | 2.122786 |
| yuva_main7 | gap8_vs_nogap | qn_nogap | 385,226 | qn_base | 367,118 | 18,108 | 4.700617 |
| bear_yuva | gap8_vs_nogap | qn_nogap | 280,619 | qn_base | 262,061 | 18,558 | 6.613237 |
| new4_yuva | gap8_vs_nogap | qn_nogap | 704,659 | qn_base | 699,393 | 5,266 | 0.747312 |
| yuva_strat | gap8_vs_nogap | qn_nogap | 4,040,137 | qn_base | 3,951,939 | 88,198 | 2.183045 |

`merged_vs_798` 与 copy799 行在 RGBA 上字节相同（完整 delta 表见 [results/byte_summary.csv](results/byte_summary.csv)，45 行）；i420/rgb 上 copy799/merged 与 798 逐字节相同（delta=0）；new4/bear 分别单列。需要特别注意分母：gap8 的 2.122786%/4.700617% 以 nogap 为 baseline；若以 base 为分母，nogap 相对 base 的超额率为 2.168826%/…，已在 `verification_summary.json` 拆成 `gap8_saved_vs_nogap_pct` 与 `nogap_excess_vs_base_pct` 两个字段，不混用。

| gap8 计数集 | blocks | checks | skips | skip% | left skip% | up skip% | gap8_emits |
|---|---:|---:|---:|---:|---:|---:|---:|
| yuva_full119 | 4,213,029 | 8,424,773 | 6,366,363 | 75.567 | 73.936 | 77.199 | 454,439 |
| new4_yuva | 107,693 | 215,294 | 192,349 | 89.342 | 88.438 | 90.248 | 5,621 |
| bear_yuva | 42,630 | 85,260 | 18,886 | 22.151 | 12.357 | 31.945 | 22,005 |

计数来自仅计数构建 `qn_count`（不参与计时）；left_checks=left_skips+left_evals、up 同理，全部成立。

## 2 计时、硬件计数器与统计方法

- 环境：Intel i9-9900K（8 核实测 16 逻辑，WSL2，16 GiB RAM）；GCC/G++ 16.2.1；Python 3.14.10；liblz4 1.11.1；`perf_event_paranoid=2`；WSL 无 cpufreq sysfs（未锁频/未读动态频率）。完整快照见 [results/environment.md](results/environment.md) 与 [results/environment.json](results/environment.json)。
- 计时：`CLOCK_MONOTONIC_RAW`；每 job 先 warmup，再每 sample 至少 1 个完整 pass，持续到 elapsed ≥ target_ms；每 round 按固定 seed Fisher–Yates 随机交错全部 job；MB/s = raw bytes / 10^6 s（各插件统一 raw 分母）。`layout_mbps` 为实际 codec 布局字节分母：除 `qoy_core` 外与 raw 相同；`qoy_core` 在奇尺寸原生块按 2×2 对齐含填充（i420_strat 5/25 项，最大 2,058 B）。
- 分配路径：公开模式 qn_* 每次调用 `qoi_next_encode/decode`（malloc/realloc 输出、调用方 free）；prealloc 模式用新增 `*_into` 固定缓冲 writer 与调用方共享输出/workspace；QOI/LZ4 的 public/prealloc 也走不同库入口（QOI allocator hook；LZ4 extState）；QOY 用 allocator hook 指向调用方缓冲，`qoy_e2e` 还使用调用方 workspace 做布局转换。因此 prealloc/public 对比是**整条路径**对比，不是纯 allocator 对照；QOY core vs e2e 才是同算法下布局转换成本对照。
- 采样：Window A 每 job 7 samples、target 120 ms、warmup 120 ms；Window B 每 job RGB/I420 3 samples、RGBA/YUVA 5 samples、target 1 ms（至少 1 pass/sample）、每 job 1 个 warmup pass。固定 seeds：strat 1411–1414、refstrat 1431–1434、full 1421–1424、reffull 1442/1444（见 [results/final_runs.json](results/final_runs.json)）。
- 统计：median、p10/p90（线性插值）、min/max、mean、stdev、CV%；配对对比按同一 round 的 raw MB/s 相除，给中位、p10–p90、10,000 次 bootstrap 中位 95% CI、A/B 更快轮数与各自中位 MB/s（[results/pairwise.csv](results/pairwise.csv)）。全部样本保留，未剔除离群。
- 硬件计数器：`perf_event_open` 打开 `PERF_TYPE_HARDWARE` 的 instructions/cycles，`exclude_kernel=1`、`exclude_hv=1`，线程级、pin CPU6；每 sample arm/read，原始 `instructions,cycles,hw_ok` 保留在 raw 样本中。`hw_ok=1` 的样本才进入 instr/B、cycles/B（分母 = passes × layout_bytes）；cycles/ns 作为等效频率参考。driver 未记录 time_enabled/time_running，不区分复用缩放；本轮全部 1300/1300 样本 `hw_ok=1`，单 sample CPU=6。
- 窗口：Window A 00:39:25–00:55:00（Asia/Shanghai；suite elapsed 合计 927.65s，wall 约 15m35s），8 套件、924 samples；Window B 01:01:37–01:45:35（suite elapsed 合计 2637.32s，wall 约 44m04s），6 套件、376 samples。每次 `run_final.py` 调用前后运行 `check_quiet.sh` 写 `results/quiet_<tag>_{before,after}.txt`；Window A before 全 16 CPU 0%、after CPU6 0%（个别 1% 空闲噪声），loadavg 约 0.59–1.13；Window B before 01:01:36 全 CPU 0%（CPU13 1%），after 01:45:35 CPU6 0%（cpu0/1/2/5 为 2/1/4/2% 空闲噪声），suite 边界 loadavg 0.98–1.18，无其他重进程。Window B 实际比预排 30–34min 长（约 +10–14min），主要来自完整集吞吐低于 strat 与 i420_full 1517.6s（25.29min）；按 lead 指示完整跑完、未裁剪。

## 3 数据集

| 集合 | 项数 | raw bytes | 说明 |
|---|---:|---:|---|
| rgb_full59 | 59 | 1,161,307,146 | 既有 RGB 完整回归集 |
| rgba_full148 | 148 | 318,129,564 | RGBA full144（313,405,260） + new4 4 项；用于完整计时与字节审计 |
| i420_full320 | 320 | 2,078,679,780 | I420 306 + round9 video14 |
| yuva_full119 | 119 | 187,906,340 | YUVA 完整集；Alpha 旧/新素材 |
| rgb_strat | 12 | 203,866,488 | perf13 main + 分组/类别 min/median/max 压缩比选取，cap 32 |
| rgba_strat | 32 | 51,220,004 | 同上规则 |
| i420_strat | 25 | 95,595,682 | 同上规则 |
| yuva_strat | 32 | 52,126,010 | 同上规则 |
| new4_{rgba,i420,yuva} | 4/4/4 | 4,724,304 / 1,771,814 / 2,952,890 | round12 新素材派生 |
| bear_{rgba,i420,yuva} | 1/1/1 | 8,388,608 / 3,145,728 / 5,242,880 | round13 BearSheet r13n00 |

全部为既有设计/回归语料，不是新留出/未见数据；manifest 中 raw 路径相对 worktree，逐项大小与 SHA-256 经 `manifest_audit.csv`（906 行，0 失败）核对。分层集选取规则与压缩比 min/median/max 记录在 [results/manifest_summary.json](results/manifest_summary.json)。本轮未创建/下载新素材（新素材与 Alpha 联合分析由其他工作流负责）；本轮使用已有 new4/bear 作为新素材回归。

## 4 Window A：分层集结果（7 samples/120 ms，pin CPU6）

下表为 public 模式 raw MB/s 中位数（括号为 CV%）；完整 median/p10/p90/stdev/指令周期见 [results/timing_summary.csv](results/timing_summary.csv) 与 [results/derived_tables.md](results/derived_tables.md)。

| 布局 | op | qn_base | qn_common | qn_pruned | qn_nogap | qoy_core | qoy_e2e | qoi_c | lz4_fast |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| rgb_strat | encode | 68.9 (12.0%) | 88.1 (13.5%) | 82.5 (11.4%) | — | — | — | 347.8 (10.5%) | 858.2 (7.3%) |
| rgb_strat | decode | 103.5 (9.7%) | 160.5 (10.3%) | 163.5 (7.4%) | — | — | — | 459.6 (18.8%) | 2787.3 (17.3%) |
| rgba_strat | encode | 172.3 (10.3%) | 195.4 (15.6%) | 198.4 (10.1%) | — | — | — | 596.6 (23.7%) | 1397.7 (16.0%) |
| rgba_strat | decode | 215.1 (18.3%) | 332.6 (16.5%) | 324.9 (13.6%) | — | — | — | 1349.6 (7.5%) | 4630.5 (18.8%) |
| i420_strat | encode | 44.7 (14.2%) | 65.9 (13.1%) | 64.2 (6.1%) | — | 403.1 (6.4%) | 369.9 (18.2%) | — | 660.9 (11.3%) |
| i420_strat | decode | 54.7 (18.4%) | 83.7 (6.7%) | 83.8 (9.6%) | — | 600.4 (10.9%) | 454.7 (17.0%) | — | 2910.7 (13.5%) |
| yuva_strat | encode | 89.7 (4.8%) | 121.4 (9.5%) | 170.2 (4.1%) | 180.4 (11.2%) | 982.1 (8.0%) | 641.8 (12.0%) | — | 1245.1 (14.0%) |
| yuva_strat | decode | 192.9 (6.0%) | 339.7 (6.8%) | 325.5 (10.7%) | 302.4 (7.9%) | 1146.1 (5.3%) | 698.2 (14.1%) | — | 4248.4 (9.9%) |

参考 strat（public）中位 MB/s：

| 布局 | op | qn798 | qn_copy799_orig | qn_merged | qn_base | qn_pruned |
|---|---|---:|---:|---:|---:|---:|
| ref_rgb_strat | encode | 71.4 | 75.0 | 72.1 | 74.7 | 84.5 |
| ref_rgb_strat | decode | 100.3 | 104.5 | 103.8 | 98.0 | 160.1 |
| ref_rgba_strat | encode | 165.1 | 175.6 | 170.5 | 173.9 | 199.1 |
| ref_rgba_strat | decode | 265.2 | 254.1 | 269.6 | 247.1 | 363.2 |
| ref_i420_strat | encode | 44.3 | 44.4 | 43.1 | 44.5 | 67.0 |
| ref_i420_strat | decode | 55.8 | 49.2 | 69.2 | 55.7 | 84.8 |
| ref_yuva_strat | encode | 88.6 | 94.3 | 94.7 | 91.4 | 161.5 |
| ref_yuva_strat | decode | 203.6 | 185.5 | 275.4 | 211.6 | 326.2 |

关键配对（public；A/B 中位速度比、95% bootstrap CI、A 更快轮数）：
- 工程 vs copy799 基线：`qn_pruned/qn_base` RGB 1.167×（1.028–1.382，6/7）enc、1.654×（1.606–1.714，7/7）dec；RGBA 1.152×（1.011–1.204，6/7）、1.394×（1.186–1.746，6/7）；I420 1.512×（1.436–1.648，7/7）、1.565×（1.549–1.626，7/7）；YUVA 1.902×（1.836–1.950，7/7）、1.669×（1.505–1.723，7/7）。
- 首步公共路径：`qn_common/qn_base` 四布局 enc 1.197/1.147/1.508/1.353、dec 1.599/1.547/1.562/1.732（全 6–7/7）。
- gap8 剪枝：`qn_pruned/qn_common` 仅 YUVA encode 1.409×（1.286–1.446，7/7）显著；RGB/RGBA/I420 的 enc/dec CI 均跨 1。`qn_nogap/qn_pruned` YUVA enc 1.076×（1.013–1.167，6/7，输出不同流）、dec 0.937×（0.875–1.003，2/7）。
- 参考：`qn_pruned/qn798` RGB 1.155/1.547、RGBA 1.138/1.276、I420 1.543/1.576、YUVA 1.731/1.533（enc/dec，全部 6–7/7）。`qn_merged/qn798` enc RGB 1.016、RGBA 1.039、I420 0.973（0.928–0.993，1/7）、YUVA 1.050；dec RGB 1.005、RGBA 1.012、I420 1.282（7/7）、YUVA 1.325（6/7）。`qn_merged/qn_copy799_orig` I420/YUVA dec 1.419×/1.515×（7/7）。`qn_copy799_orig/qn798` RGBA enc 1.040×（0.913–1.179，4/7）、dec 0.987×（0.955–1.020）。
- 参考异常：`qn_copy799_orig/qn798` 在 I420/YUVA 的 decode 为 0.884×/0.903×（0/7 与 1/7），但 `qn_base/qn798` 对应 0.997×/1.003×；copy799 只改编码策略、解码源代码相同，故该 decode 差异只能归因于独立编译/代码布局或 n=7 限制，不作编码策略结论。
- QOY 布局：`qoy_core/qoy_e2e` I420 enc 1.162×（1.031–1.587，6/7）、dec 1.335×（1.262–1.469，7/7）；YUVA enc 1.406×（1.356–1.612，7/7）、dec 1.710×（1.548–1.981，7/7）。
- 上游（qn_pruned 为 B）：QOI RGB 4.189×/2.945×、RGBA 3.274×/3.985×；LZ4 RGB 10.887×/18.269×、RGBA 7.190×/13.867×、I420 10.269×/35.304×、YUVA 7.166×/13.156×；QOY core（仅 QOY 口径）I420 6.280×/7.062×、YUVA 5.768×/3.540×；QOY e2e I420 5.568×/5.454×、YUVA 3.749×/2.110×（enc/dec）。
- 预分配 vs 公开：整体无一致收益，多数配对 CI 跨 1。个别 CI 排除 1 的差异方向不一致（RGB qn_pruned enc prealloc/public 1.127×，RGBA qn_pruned enc 0.896×，YUVA qn_common dec 0.922× 等），且 QNC/QOI/LZ4 public 与 prealloc 走不同写入/分配路径，不解释为 allocator 成本。

硬件指令/周期（Window A public，qn_base→qn_pruned；instr/B 与 cycles/B 以 layout 字节计）：

| suite | op | MB/s base→pruned | instr/B base→pruned | cycles/B base→pruned |
|---|---|---:|---:|---:|
| rgb_strat | encode | 68.9→82.5 | 101.23→83.89 | 56.63→48.38 |
| rgb_strat | decode | 103.5→163.5 | 100.40→54.50 | 39.94→24.79 |
| rgba_strat | encode | 172.3→198.4 | 35.50→31.14 | 21.77→19.76 |
| rgba_strat | decode | 215.1→324.9 | 33.39→21.83 | 17.00→12.06 |
| i420_strat | encode | 44.7→64.2 | 194.59→108.12 | 92.10→62.61 |
| i420_strat | decode | 54.7→83.8 | 154.13→64.32 | 75.29→47.99 |
| yuva_strat | encode | 89.7→170.2 | 89.88→49.71 | 45.39→24.38 |
| yuva_strat | decode | 192.9→325.5 | 44.39→20.00 | 20.78→12.70 |

对照：YUVA encode qn_nogap 46.71 instr/B / 22.56 cyc/B（170.2 MB/s 的 pruned 为 49.71/24.38；无 gap8 略低指令但少压缩）；QOY e2e I420/YUVA encode 19.33/12.25 instr/B、11.09/6.26 cyc/B；LZ4 I420/IUVA encode 9.47/3.24 instr/B，decode 2.33/1.47 instr/B；QOI RGBA encode 9.48 instr/B、decode 5.29 instr/B。等效频率约 3.4–4.2 GHz。

## 5 Window B：完整集结果（full_refs_alpha）

表为 raw MB/s 中位数（public/prealloc）；Window B 完整集每 sample 至少一个完整 pass，RGB/I420 n=3、RGBA/YUVA n=5。

| 集合 | op | mode | qn_base | qn_pruned | qn_nogap | qoy_e2e | qoi_c | lz4_fast |
|---|---|---|---:|---:|---:|---:|---:|---:|
| rgba_full | encode | public | 131.4 | 140.2 | — | — | 557.1 | 867.3 |
| rgba_full | encode | prealloc | 132.4 | 151.2 | — | — | 560.1 | 925.9 |
| rgba_full | decode | public | 184.7 | 259.0 | — | — | 816.2 | 3764.2 |
| rgba_full | decode | prealloc | 184.2 | 226.8 | — | — | 668.0 | 2172.5 |
| yuva_full | encode | public | 63.4 | 124.8 | 140.5 | 549.1 | — | 861.6 |
| yuva_full | encode | prealloc | 66.0 | 119.7 | 130.7 | 517.7 | — | 968.6 |
| yuva_full | decode | public | 126.9 | 187.8 | 200.2 | 532.1 | — | 2622.3 |
| yuva_full | decode | prealloc | 127.4 | 206.2 | 186.9 | 662.5 | — | 3830.6 |
| rgb_full | encode | public | 65.0 | 76.0 | — | — | 333.8 | 627.7 |
| rgb_full | encode | prealloc | 66.2 | 76.6 | — | — | 344.7 | 680.9 |
| rgb_full | decode | public | 86.4 | 146.6 | — | — | 404.7 | 2961.2 |
| rgb_full | decode | prealloc | 85.7 | 144.0 | — | — | 420.4 | 1972.3 |
| i420_full | encode | public | 37.0 | 63.2 | — | 360.7 | — | 606.2 |
| i420_full | encode | prealloc | 40.9 | 57.3 | — | 343.6 | — | 634.1 |
| i420_full | decode | public | 50.5 | 76.6 | — | 412.0 | — | 1521.6 |
| i420_full | decode | prealloc | 48.1 | 74.7 | — | 376.1 | — | 1993.8 |

Window B 参考（public；ref_rgba_full/ref_yuva_full）：

| 集合 | op | qn798 | qn_copy799_orig | qn_merged | qn_base | qn_pruned |
|---|---|---:|---:|---:|---:|---:|
| ref_rgba_full | encode | 138.3 | 138.6 | 140.2 | 141.5 | 155.0 |
| ref_rgba_full | decode | 201.6 | 196.9 | 205.9 | 192.7 | 273.4 |
| ref_yuva_full | encode | 71.6 | 70.7 | 68.9 | 70.5 | 126.8 |
| ref_yuva_full | decode | 134.5 | 123.7 | 181.6 | 136.0 | 218.7 |

关键完整集配对（public；A/B、CI、轮数）：
- 工程 vs copy799 基线：RGBA enc 1.090×（0.968–1.282，4/5）、dec 1.371×（1.144–1.718，5/5）；YUVA enc 1.966×（1.868–2.285，5/5）、dec 1.407×（0.964–2.253，4/5）；RGB enc 1.152×（1.138–1.171，3/3）、dec 1.698×（1.475–1.700，3/3）；I420 enc 1.710×（1.593–1.722，3/3）、dec 1.554×（1.404–1.595，3/3）。
- gap8：YUVA `qn_nogap/qn_pruned` enc 1.089×（0.984–1.151，4/5）、dec 1.142×（0.771–1.426，3/5）；`qn_nogap/qn_base` enc 2.241×（1.869–2.351，5/5）。完整集无 qn_common，故 `pruned/common` 的 1.409× 只在 strat 测得。
- 参考：RGBA `qn_copy799_orig/qn798` enc 1.002×（0.950–1.135）、dec 0.975×（0.957–1.044）；`qn_merged/qn798` enc 1.016×（0.990–1.178）、dec 1.030×（0.990–1.056）；`qn_merged/qn_copy799_orig` enc 1.038×（0.979–1.069）、dec 1.054×（1.011–1.102）。YUVA `qn_copy799_orig/qn798` enc 0.975×（0.938–1.013）、dec 0.923×（0.890–0.953，0/5）；`qn_merged/qn798` enc 0.937×（0.931–1.045，2/5）、dec 1.344×（1.265–1.360，5/5）；`qn_merged/qn_copy799_orig` enc 0.991×（0.955–1.037）、dec 1.456×（1.421–1.467，5/5）。`qn_pruned/qn798` RGBA 1.130×/1.401×、YUVA 1.825×/1.639×（enc/dec，全 5/5）。
- 上游：`qoi_c/qn_pruned` RGBA 4.067×/3.106×、RGB 4.341×/2.924×；`lz4_fast/qn_pruned` RGBA 6.181×/13.573×、YUVA 6.724×/21.769×、RGB 8.385×/22.218×、I420 9.729×/19.883×；`qoy_e2e/qn_pruned` I420 5.705×/5.245×、YUVA 4.497×/3.409×（enc/dec）。
- 完整集预分配 vs 公开：同样无一致收益，多数 CI 跨 1；有方向不一的个别差异（如 YUVA qoy_e2e decode prealloc/public 1.183×（1.035–1.335，5/5），YUVA qn_pruned enc 0.952×（0.674–0.995，0/5），I420 qoy_e2e enc 0.961×（0.949–0.970，0/3）、dec 0.904×（0.874–1.107，1/3），I420 qn_pruned enc 0.920×（0.893–1.014，1/3））。n=3/5 与路径差异使这些不宜作 allocator 结论。

完整集硬件指令/周期（public，qn_base→qn_pruned）：

| suite | op | MB/s base→pruned | instr/B base→pruned | cycles/B base→pruned |
|---|---|---:|---:|---:|
| rgba_full | encode | 131.4→140.2 | 51.06→43.09 | 30.37→26.96 |
| rgba_full | decode | 184.7→259.0 | 51.18→30.54 | 21.75→15.05 |
| yuva_full | encode | 63.4→124.8 | 111.30→60.17 | 61.61→32.40 |
| yuva_full | decode | 126.9→187.8 | 64.74→28.09 | 31.54→20.62 |
| rgb_full | encode | 65.0→76.0 | 117.44→97.19 | 62.57→53.43 |
| rgb_full | decode | 86.4→146.6 | 121.98→65.87 | 47.13→27.69 |
| i420_full | encode | 37.0→63.2 | 205.98→114.55 | 103.09→64.06 |
| i420_full | decode | 50.5→76.6 | 162.56→67.87 | 79.69→50.95 |

参考完整集 HW：RGBA qn798 decode 51.10 instr/B、20.34 cyc/B，qn_merged decode 41.80/19.86；YUVA qn798 decode 64.74/30.31，qn_merged 35.48/22.66（与 decode 加速一致）；YUVA qn_merged encode 111.96/58.82 与 qn798 111.89/57.26 基本同指令但吞吐点估计略低。全部样本 hw_ok=1。

完整集与分层集说明：字节节省/记录 SHA 使用最完整的 RGBA full144/full148、YUVA full119、I420 320、RGB 59；完整集只测 public+prealloc 主变体与 ref RGBA/YUVA（ref full RGB/I420 未计时，见限制）。

## 6 限制与未做

- 仅 WSL2 i9-9900K 标量整图 `-O2`；无 SIMD/CUDA、无 `-O3`、无 -march=native、未锁频、无产品集成；相对/绝对速度都可能随宿主与频率变化。
- 语料为既有设计/回归集，不是新留出或未见数据；Alpha 联合分析、新素材抓取属于其他工作流，本报告只测现有 RGBA/YUVA/new4/bear。
- 完整集样本数低（RGB/I420 3、RGBA/YUVA 5；每 job 1 warmup pass + 1 pass/sample），bootstrap CI 偏宽；部分 CV 高（如 RGBA LZ4 public decode 50.7%），完整集小 CI 不作强推断。
- 按 lead 决定，Window B 去掉了中间变体 qn_common，并在 ref_rgba_full/ref_yuva_full 只测参考；因此完整集：1) 无法单独分离 gap8 剪枝 vs 公共路径（pruned/common 仅 strat）；2) RGB/I420 的参考/merged 速度未在完整集测（Window C 未跑），仅 RGBA/YUVA 完整参考已测；3) qoy_core 未在完整集测（仅 strat，e2e 已测完整集）。
- 完整集 prealloc 字节验证：i420_full320 与 rgb_full59 的 probe modes 为 public only（prealloc own verify 仅覆盖 strat/new4/bear 与 RGBA/YUVA full）；prealloc 计时仍覆盖全部 full 套件。`verify_timing_sets` 不覆盖 ref full 的全量 prealloc（参考插件无 into API，仅 public 计时）。
- QOY/QOI/LZ4 的码流格式/输出布局与 QNC2 不同，所有上游倍率是计算成本对照，不是压缩率排名；`qoy_core` 返回/接收原生块布局，布局字节可能因奇数尺寸 2×2 填充略大于 raw（i420_strat 5/25 项，max 2,058B），report 同时给出 raw 与 layout 口径。
- prealloc/public 对比同时改变分配器与编码/解码写入路径（QNC into writer、QOI/LZ4 不同入口、QOY allocator hook + e2e workspace），不是纯 allocator 对照；本轮未测单独的 malloc/free 成本。
- 硬件计数器可用（1300/1300 hw_ok=1），但 driver 未记录 time_enabled/time_running，无法判断 PMU 复用缩放；计数包含计时循环内调用与 driver 开销，按 layout 字节归一；cycles/ns 等效频率约 3.4–4.2 GHz，非锁频实测；未收 branches/cache miss。
- `qn_copy799_orig` 的 I420/YUVA decode 相对 qn798 偏低（strat 0.884×/0.903×，YUVA full 0.923×），与 copy799 只改编码器的源码事实及 `qn_base/qn798`≈1 矛盾；本报告不将其归因于编码策略或解码算法，疑为独立编译/代码布局或测量限制。
- 旧 verify 日志曾记录一次中断期 i420 row-count mismatch；现有文件完整且复跑/独立 verify14 复算 0 mismatch。未对计时驱动或全部验证流做 ASan/UBSan（参考 C 侧的 sanitizer 证据在 c99ref14 工作流），未做随机 fuzz。

## 7 结论与建议

1. **标量工程路径有效但不足以追平上游**：宽读、CRC 表、Rice 展开与 gap8 剪枝对四布局均有实际收益（strat：编码 1.15–1.90×、解码 1.39–1.65×；完整集：编码 1.09–1.97×、解码 1.37–1.70×），指令/周期下降明显；但完整集相对 QOI/QOY e2e/LZ4 仍慢约 2.9–22×。如目标包含“指令数/时间胜过 LZ4 Fast”，本轮标量结果证明未达到，后续若要求该目标需重新评估算法或 SIMD/CUDA（本轮按决定未做）。
2. **gap8 剪枝和发射成本**：gap8 对 YUVA 压缩贡献 2.122786%（full119，473,912B），下界剪枝相对未剪枝公共路径的编码收益 1.409×（strat）；即使保留 gap8，相对无 gap8 只再慢约 8–9%（full `nogap/pruned` 1.089× CI 含 1）。建议工程实现保留剪枝与 gap8，无 gap8 仅作对照；完整集不保留 qn_common 的限制下，跨布局结论分别引用 strat（剪枝）与 full（端到端/字节）。
3. **copy799 与合并候选**：copy799 的 RGBA 字节收益 0.33%–1.24%（full148/full144/main7），完整 RGBA encode 1.002×（0.950–1.135）未见代价；合并候选（c99ref14）在 YUV decode 相对 798 有 1.28–1.34× 的实际收益，I420 strat encode 点估计 0.973×（CI 上界 0.993），YUVA full encode 0.937×（CI 0.931–1.045），提示“读路径合并”的收益主要在 decode、I420/YUVA encode 存在小幅代价风险。建议保留 copy799/合并候选作为正式参考（其预算/规范验证另行），工程实现继续独立管理；若要消除 I420/YUVA encode 的约 3–6% 点估计代价，需在工程实现或下一轮参考中针对读路径做方向性优化，但不应据此回退合并。
4. **QOY 必须按布局端到端口径评估**：`qoy_core` 与 `qoy_e2e` 之间仅布局转换就有 14–41% 的吞吐差（YUVA decode core/e2e 1.710×）；完整集只有 e2e，因此产品/竞争对照应引用 e2e 数据，原生块布局 core 仅作理论上限/布局成本分解。I420=3 通道、YUVA=4 通道已核实；奇数尺寸原生块有对齐填充，引用 MB/s 时注明 raw vs layout。
5. **统一预分配未显示一致速度收益**：public/prealloc 对比 CI 多数跨 1且方向不稳定，原因是代码路径不同；预分配 API 的收益可能是避免 per-call malloc/free（本轮未单独量化），而不是本轮测得的吞吐提升。是否保留 into 接口由 API/分配策略决定，不应宣称显著加速。
6. **分层集适合配对消融，完整集决定绝对性能与字节结论**：RGBA/YUVA 的 full 绝对吞吐明显低于 strat；完整集还暴露 RGBA encode、YUVA decode 的配对估计不显著。后续签收性能以完整集为主，分层集用于更高重复/更细消融；若需要 full RGB/I420 参考速度或 qn_common full 分解，可追加 Window C（`ref_rgb_full,ref_i420_full` 预计 ~30min）或补 full qn_common（~10min）。
7. **本轮无正式代码/规范改动**：`c99ref14`/`qnc2-spec14` 的正式采纳、同步示例/流式/黄金 SHA 与 C++ 工程实现由 lead/用户决定；本次仅提供性能与验证证据。

## 8 复跑与文件

- 命令见 [README.md](README.md)：make_variants → make_manifests → build → run_verify --reuse → cross_ref/verify_timing_sets/check_qoy/check_upstream →（GO_A）`run_final.py --suites strat` →（GO_B）`run_final.py --suites full_refs_alpha` → analyze。
- 关键结果：`results/verify_items.csv`、`verification_summary.json`、`cross_decode_798.json`、`timing_sets_verify.*`、`qoy_channel_check.json`、`upstream_known_check.*`、`gap8_counters.csv`、`gap8_summary.*`、`timing_summary.*`、`pairwise.*`、`byte_summary.*`、`derived_tables.md`、`metrics.json`、`final_runs.json`、`raw_samples/*.csv`、`stream_sizes/*.csv`、`environment.*`、`quiet_*_{before,after}.txt`。
- 大体积原始流 dump 与驱动日志在 ignored `bin/qoi-next-research/build-perf14/verify/`；最终计时日志在 ignored `bin/qoi-next-research/build-perf14/final/`；过程草稿已清理，结论与证据以本报告/results为准。