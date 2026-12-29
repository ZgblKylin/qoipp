# gate15 REPORT：第十五轮性能硬门槛最终验收（GA 静默窗口已执行）

- 任务：Timeline `tree-21b19fe07dab03c8`，`gate15` / 共享 `task-84`；工作树 `feat-qoi-next`，基线 HEAD `15b9eee`。
- 写入范围：仅 `research/qoi-next/gate15/` 与 ignored `bin/qoi-next-research/build-gate15/`。未修改其他 scope、用户 staged 的 `research/qoi-next/bench-rounds/` 或任何实现/参考目录；未 `git add`/`commit`/stage。
- 口径：预注册（测量前冻结）见 [PREREGISTRATION.md](PREREGISTRATION.md) / [PREREGISTRATION.json](PREREGISTRATION.json)；最终计时按 lead 正式 GA（2026-12-29 ~04:18 Asia/Shanghai）在单一静默窗口执行。本报告中的 gate15 计时/verify/字节/行数均为实际运行结果。
- **最终判定：FAIL（ref15 与 eng15 分别均 FAIL）。未达到追平并超过上游 QOI/QOY C 的硬门槛；逐条码流尺寸也 FAIL。**

## 0. 最终结论

| 硬门槛 | ref15（正式参考） | eng15（工程实现） | 证据 |
|---|---|---|---|
| 整体吞吐：每布局编码/解码严格 >1 | **0/8 通过（8 项 FAIL）**，R = 0.121–0.285 | **0/8 通过（8 项 FAIL）**，R = 0.280–0.526 | 表 §1；`overall_matrix.csv` |
| 固定类别吞吐 ≥0.95 | **2/60 通过，58 FAIL** | **5/60 通过，55 FAIL** | §2；`category_matrix.csv` |
| holdout 吞吐 ≥0.95 | **0/10 通过，10 FAIL** | **2/10 通过，8 FAIL** | §3；`category_matrix.csv` |
| 逐条完整码流严格小于上游 | **649/665 胜，16 FAIL**（+80,101 B） | **649/665 胜，16 FAIL**（+80,101 B） | §4；`size_failures.csv` |
| Alpha 全分辨率/隐藏颜色/flags | **通过**（285/285 条；flags 0x24/0x15） | **通过**（285/285 条） | §5；`alpha_stats.csv` |
| C99 参考 ≤800 counted | **通过**（800 counted / 850 physical） | 不适用（1362/1418，不纳预算） | §5；`line_count.json` |
| LZ4 Fast | 独立记录，不参与 pass/fail | 独立记录 | §6 |

- **判定依据（预注册）**：PASS 需两候选全部标准成立；任一已测门槛失败 → FAIL。最终计时 156 个吞吐单元全部测得（4 overall + 30 category + 5 holdout；每单元 2 候选），无缺失；**无一单元 CI 跨阈值，无需 +5 复跑**；点估计失败侧直接 FAIL。所有样本保留。
- **相对既有 perf14 的工程提升（同口径 public full vs 上游）**：eng15 R 由 qn_pruned 的 RGB 0.230/0.342→0.370/0.496、RGBA 0.246/0.322→0.411/0.440、I420 0.175/0.191→0.303/0.345、YUVA 0.222/0.293→0.280/0.526；有提升但距严格 >1 仍差 1.9–3.6 倍吞吐（需再削减 47–72% 耗时）。
- **用户原意/口径（lead 04:06 确认）**：吞吐/单场景硬门槛验收针对**工程实现**；正式参考 ref15 用于 800 行/码流等价/对照分列，不应视为交付工程失败（两者 wire 相同，逐流尺寸 FAIL 对两者都成立）。预注册已冻结两候选都判、不能事后改；本报告保留各候选独立结果并写明该解释；下一轮可把 `applies_to` 修订为 engineering-only。当前两者吞吐均远未达且尺寸均 FAIL，总结果不受影响。

## 1. 整体吞吐（GA 窗口；public；同 suite 同轮配对；n=3）

MB/s 为 raw 字节口径；R = 候选/上游逐轮配对中位数；CI 为 10,000 次 bootstrap 中位数 95% CI（seed 20261515）；cut = 1−R（追平需削减耗时）。

| 候选 | 布局 | 编码 R [CI] | 编码 MB/s 候选/上游 | 编码 cut | 解码 R [CI] | 解码 MB/s 候选/上游 | 解码 cut | 判定 |
|---|---|---|---:|---:|---|---:|---:|---|
| ref15 | RGB24 | 0.2133 [0.2090,0.2270] | 75.05 / 351.79 | 78.67% | 0.2542 [0.2392,0.2678] | 107.10 / 446.10 | 74.58% | FAIL |
| ref15 | RGBA32 | 0.2529 [0.2366,0.2771] | 164.44 / 650.28 | 74.71% | 0.2699 [0.2534,0.2705] | 248.51 / 962.37 | 73.01% | FAIL |
| ref15 | I420 | 0.1306 [0.1281,0.1308] | 51.47 / 396.36 | 86.94% | 0.1645 [0.1640,0.1722] | 81.43 / 496.39 | 83.55% | FAIL |
| ref15 | YUVA420P | 0.1214 [0.1161,0.1229] | 82.23 / 681.38 | 87.86% | 0.2849 [0.2524,0.2895] | 201.34 / 742.45 | 71.51% | FAIL |
| eng15 | RGB24 | 0.3699 [0.3480,0.3753] | 130.13 / 351.79 | 63.01% | 0.4959 [0.4757,0.5640] | 221.24 / 446.10 | 50.41% | FAIL |
| eng15 | RGBA32 | 0.4108 [0.3847,0.4669] | 267.14 / 650.28 | 58.92% | 0.4405 [0.4345,0.4812] | 426.14 / 962.37 | 55.95% | FAIL |
| eng15 | I420 | 0.3032 [0.2889,0.3072] | 121.76 / 396.36 | 69.68% | 0.3450 [0.3415,0.3691] | 169.63 / 496.39 | 65.50% | FAIL |
| eng15 | YUVA420P | 0.2802 [0.2761,0.2912] | 195.47 / 681.38 | 71.98% | 0.5256 [0.4436,0.5416] | 382.80 / 742.45 | 47.44% | FAIL |

- 上游定义：RGB24/RGBA32 = `third_party/qoi.h` C（channels 3/4）；I420 = `third_party/qoy.h` C **QOY3**；YUVA420P = **QOY4**；QOY 平面↔2×2 原生块转换在计时调用内（e2e）。
- 上游锚点（verify 阶段）精确匹配：QOI RGB 445,288,855 B、QOI RGBA 54,569,269 B、QOY3 I420 782,840,259 B、QOY4 YUVA 27,562,904 B，并与 perf14 逐项上游字节零 mismatch。
- 所有整体单元 R 点估计与 CI 均在 1 以下；ref15 最高 0.285，eng15 最高 0.526（YUVA 解码）；无单元接近 1，不存在复跑判定问题。

## 2. 固定内容类别吞吐（30 类别 × 2 操作 × 2 候选 = 120 单元）

- **ref15：2 PASS / 58 FAIL**；**eng15：5 PASS / 55 FAIL**。全部 4 个布局的 **window / window_screenshot** 单元均 FAIL（16/16）：

| 候选 | 布局 | window 类别 | 编码 R [CI] | 解码 R [CI] | 判定 |
|---|---|---|---|---|---|
| ref15 | RGB24 | window（3 项/1.12%） | 0.2360 [0.2254,0.2468] | 0.2762 [0.2627,0.2768] | FAIL |
| eng15 | RGB24 | window | 0.4003 [0.3711,0.4537] | 0.5737 [0.4819,0.5795] | FAIL |
| ref15 | I420 | window（20 项/1.86%） | 0.1868 [0.1850,0.1912] | 0.2383 [0.2361,0.2522] | FAIL |
| eng15 | I420 | window | 0.4050 [0.4010,0.4362] | 0.5322 [0.4993,0.5494] | FAIL |
| ref15 | RGBA32 | window_screenshot（1 项/1.16%） | 0.2258 [0.2247,0.2316] | 0.2537 [0.2502,0.2633] | FAIL |
| eng15 | RGBA32 | window_screenshot | 0.3231 [0.3073,0.3297] | 0.4111 [0.3809,0.4196] | FAIL |
| ref15 | YUVA420P | window_screenshot（1 项/1.23%） | 0.1126 [0.1096,0.1162] | 0.1699 [0.1535,0.1731] | FAIL |
| eng15 | YUVA420P | window_screenshot | 0.3113 [0.3034,0.3178] | 0.3528 [0.3400,0.3738] | FAIL |

- **全部 category PASS 单元（7 个；非 FAIL 合计 9 = 7 category + 2 holdout，2 个 holdout PASS 见 §3；均为特定布局/内容/操作，不代表整体）**：

| 候选 | 布局 | 类别 | 操作 | R [95% CI] | 候选/上游 MB/s |
|---|---|---|---|---|---|
| eng15 | RGBA32 | ui_system | encode | 1.579 [1.578,1.702] | 2173.86 / 1372.70 |
| eng15 | RGBA32 | ui_system | decode | 1.787 [1.773,1.800] | 5333.78 / 2985.79 |
| eng15 | YUVA420P | ui_system | encode | 1.196 [1.047,1.248] | 1224.00 / 1023.65 |
| ref15 | YUVA420P | ui_system | decode | 2.849 [2.643,3.050] | 2840.16 / 931.14 |
| eng15 | YUVA420P | ui_system | decode | 4.495 [4.118,4.624] | 4149.35 / 931.14 |
| ref15 | YUVA420P | icon_illustration | decode | 1.064 [1.035,1.065] | 973.65 / 913.99 |
| eng15 | YUVA420P | icon_illustration | decode | 1.645 [1.582,1.662] | 1451.52 / 913.99 |

- 其余类别（photo/game/ui_screen/auto/ui_control/video/character_art/reaction_small/photo_cutout/texture_material/icon_illustration 多数/software_ui_graphics/r9_alpha_holdout/game_screenshot/synthetic_fixtures 等）均在不同布局/操作上 FAIL。失败侧最接近阈值的是 eng15 RGBA32 `icon_illustration` encode 0.870（CI [0.7917, 0.9359]）、decode 0.785（CI [0.7747, 0.7868]）；ref15 最大失败 R 0.671；通过侧最低 R 1.064（CI 下界 1.035）。**没有单元落在 CI 跨 0.95 的情形**（0 个 RERUN_REQUIRED）。
- 解读：ui_system（16 项：new_sysui_fresh 13 + new_ui_logo 2 + ui_card_alpha 1）与 icon_illustration（7 项）在 YUVA/RGBA 上偶有高于上游的吞吐，但同一布局其它类别（character_art、reaction_small、r9_alpha_holdout、game_screenshot、window_screenshot 等）远低于 0.95；不能由个别类别替代整体/全类别门槛。

## 3. 固定 holdout 块（2 布局 newdata14 + 3 布局 BearSheet；10 单元/候选）

| 候选 | 块/布局 | 编码 R | 解码 R | MB/s 候选/上游（编/解） | 判定 |
|---|---|---|---|---|---|
| ref15 | newdata14 RGBA | 0.2230 | 0.2422 | 130.21/581.88；195.19/805.22 | FAIL |
| eng15 | newdata14 RGBA | 0.3956 | 0.4199 | 230.90/581.88；338.13/805.22 | FAIL |
| ref15 | newdata14 YUVA | 0.1190 | 0.2697 | 80.56/674.42；175.27/676.02 | FAIL |
| eng15 | newdata14 YUVA | 0.3521 | 0.5774 | 235.03/674.42；390.32/676.02 | FAIL |
| ref15 | BearSheet RGBA | 0.2902 | 0.2871 | 356.34/1225.62；695.46/2422.74 | FAIL |
| eng15 | BearSheet RGBA | 0.8194 | 0.9378 | 999.31/1225.62；2272.15/2422.74 | FAIL（解码 0.938<0.95） |
| ref15 | BearSheet I420 | 0.3502 | 0.5871 | 244.95/699.45；432.25/718.47 | FAIL |
| eng15 | BearSheet I420 | 0.5827 | **1.1292** | 420.96/699.45；821.77/718.47 | 编码 FAIL / 解码 PASS |
| ref15 | BearSheet YUVA | 0.2632 | 0.6920 | 220.49/836.57；611.30/900.24 | FAIL |
| eng15 | BearSheet YUVA | 0.3857 | **1.0893** | 327.65/836.57；955.75/900.24 | 编码 FAIL / 解码 PASS |

- holdout 合计：ref15 0/10 PASS，eng15 2/10 PASS（仅 BearSheet I420/YUVA 解码）；newdata14 8 项自然抠图在两候选、两布局、编/解全部低于 0.95（0.119–0.577）。

## 4. 逐条完整码流尺寸（verify 阶段；ref15 与 eng15 流逐字节相同）

- 每个候选审计 665 条目（4 个 overall + 5 个 holdout）：**649 严格更小，16 失败**；两候选失败集合与字节完全相同（`ref_eng_byte_differences=[]`）。

| 布局/块 | 上游 | 失败条目（候选 vs 上游，delta B） | 小计 |
|---|---|---|---:|
| RGBA32 整体 | qoi_c | `r11a10` 1,625 vs 1,588（+37） | +37 B |
| YUVA420P 整体（13 项） | qoy_e2e QOY4 | `r10a31` 12,096/12,083(+13)、`r10a33` 8,802/8,392(+410)、`r10a37` 11,238/10,876(+362)、`r10a41` 8,895/8,264(+631)、`r10a42` 13,411/13,244(+167)、`r10a44` 12,467/12,196(+271)、`r10a52` 9,627/8,629(+998)、`r10a54` 6,612/6,345(+267)、`r10u07` 6,285/5,992(+293)、`real_icon_family` 19,762/15,913(+3,849)、`real_icon_ignore` 4,810/4,707(+103)、`real_icon_ribbon` 16,232/14,250(+1,982)、`syn_icon_antialiased` 34,409/29,639(+4,770) | +14,116 B |
| holdout BearSheet I420 | qoy_e2e QOY3 | 203,325 vs 170,480（+32,845） | +32,845 B |
| holdout BearSheet YUVA | qoy_e2e QOY4 | 262,061 vs 228,958（+33,103） | +33,103 B |
| **合计** | | **16 项** | **+80,101 B** |

- 其余通过：RGB24 59/59；I420 整体 320/320；RGBA 整体 147/148 + newdata14 8/8 + BearSheet RGBA 胜；YUVA 整体 106/119 + newdata14 8/8。
- 附加（不属固定 gate 集，仅披露）：`r11a12` YUVA 11,496 vs QOY4 11,026（+470）；round14-alpha 16 项失败集 = full119 13 项 + r11a12 + BearSheet YUVA + r11a10 RGBA。
- **逐流尺寸硬门槛 FAIL**。该失败不是 ref/eng 实现差异（流逐字节相同），而是当前 QNC2 比特流相对 QOI/QOY 的尺寸缺口；BearSheet I420/YUVA 的失败为 gate15 verify 新增实证（此前 round14-alpha 已披露 YUVA，I420 由本次对齐上游 QOY3 首次列出）。

## 5. Alpha、C99 预算与 verify 正确性

- **Alpha 285/285 通过**：RGBA（148 full + 8 newdata14 + 1 Bear = 157）与 YUVA（119 + 8 + 1 = 128）raw 结构尺寸正确；候选 public 编码→解码与输入 raw 逐字节相等（ref15/eng15 各 665/665 verify rows）；A==0 隐藏统计：alpha-zero 合计 119,900,456 像素、隐藏非零 RGB/Y 96,335,486、隐藏非零 chroma 14,775,532；候选流 flags = 0x24 / 0x15（probe 通过）。全分辨率 alpha 与隐藏颜色保留。
- **C99 参考预算**：ref15 800 counted / 850 physical（≤800 通过，余 0）；eng15 1362 counted / 1418 physical（工程不纳 800 行预算）。
- **verify**：1,995 rows；ref15/eng15 own public roundtrip 各 665/665，0 失败；ref/eng 流 665 条逐字节相同；raw audit 665 唯一文件 / 1,311 行 size+SHA 0 失败；上游锚点精确（见 §1）。
- **中间快照回归（已修复，不属最终候选）**：eng15 快照 51e69959/c3bd83fc 在 `r8win00` RGB roundtrip 失败（首个差异 offset 5166）；v2 99c54813 修复后全量 verify 通过；最终 c9612a5a 与 99c54813 仅差 `qn_gw_put` 的 `const` 形参，重编后 verify 通过。

## 6. LZ4 Fast 独立记录（同轮 overall，附记；不参与 pass/fail）

`lz4_fast` 相对各标签的配对吞吐比（中位数，编/解）：

| 布局 | LZ4 / ref15 | LZ4 / eng15 | LZ4 / 上游 |
|---|---|---|---|
| RGB24 | 9.686 / 25.289 | 5.943 / 12.906 | 2.081 / 6.773（qoi_c） |
| RGBA32 | 6.020 / 18.591 | 3.573 / 11.009 | 1.478 / 4.783（qoi_c） |
| I420 | 13.810 / 38.393 | 5.889 / 18.301 | 1.769 / 6.314（qoy_e2e） |
| YUVA420P | 14.886 / 21.952 | 6.206 / 12.094 | 1.808 / 6.140（qoy_e2e） |

- 即 LZ4 仍比 eng15 快约 3.6–18.3×（编/解），比上游 QOI/QOY e2e 快约 1.5–6.8×；属远期目标，按预注册不作本轮门槛。

## 7. 测量有效性、窗口与可复现性

- **窗口**：2026-12-29 04:17:57–04:45:49（Asia/Shanghai）；39 suite 串行，suite elapsed 合计 **1,669.1 s（27.82 min）**；`run_gate.py --go --ga-message-file … --window all --tag gate_all`。GA 文本见 `results/ga_message_gate_all.txt`。
- **样本**：39 个 raw_samples 文件，726 行数据（overall 4×(4 插件×2 操作×3 轮)=96；category 30×18=540；holdout 5×18=90）；全部 `cpu=6`、`hw_ok=1`、`public`、rounds 0/1/2 各 242 行；无缺失/无剔除。
- **安静性**：`quiet_gate_all.txt` before 04:17:56 loadavg 1.07/2.33/2.95、各 CPU 0–4%（cpu6 4% 为自身 runner 启动）；after 04:45:46 loadavg 1.00/1.03/1.35、各 CPU 0–4%；窗口内各 suite loadavg 前后 1-min 范围 1.00–1.25（5-min 起点 2.33 为窗口前残留）；监控时仅见自身 `build-gate15/perf_driver`；无外来 perf_driver/重进程。
- **GA 时刻重叠核查**：exp15 `run_time_v9quiet` 记录 start 04:17:31 / end 04:17:46（14.93 s，CPU6），我的预检 04:17:49 clean、run_gate BEFORE 04:17:56 clean、自身 perf_driver 启动约 04:17:57；exp15 在我启动前约 11 s 已结束，**无重叠污染**。
- **候选/插件锁定**：build_info（04:11:29，真实路径）：ref15=`research/qoi-next/c99ref15` SHA `18cbf01b…b295`；eng15=`research/qoi-next/eng15` SHA `c9612a5a…e721`。插件 SHA：ref15.so `30eb3924…c102`、eng15.so `b1c27779…1781`、qoi_c.so `7f67becf…2975`、qoy_e2e.so `979012cc…0e90`、lz4_fast.so `fd85f82a…7707`；driver 源 `07044314…aad6`。`run_gate.py` 启动时校验候选头当前 SHA 与 build_info 一致、预注册 hash 与 frozen_manifest 一致。
- **预注册冻结**：`PREREGISTRATION.md` SHA `fdcdd29964e1b243e5834b31c3c7799d7a5408fd8a649656eb6ae9023b8389bf`；`PREREGISTRATION.json` SHA `0d410190484747bbf969236193e0f45b8b862f8e8886107ddb2a30660d4f4f9b`；`frozen_manifest.json`（03:46:33）的 `files` 字典记录 44 个文件 hash（含 PREREGISTRATION.md/json 与 manifests/results 先验文件；`record_freeze.py` 打印的 46 是 `len(files)+2` 把两个预注册文件重复计数的显示口径，manifest 本身的 44 项未变且与冻结时哈希全匹配）。测量后未修改类别/阈值/统计/预注册。
- **统计**：每单元 R = 同 suite 同轮 MB/s(candidate)/MB/s(upstream)；n=3；中位数；10,000 次 bootstrap 中位数 95% CI，seed 20261515。本窗口 **0 个 RERUN_REQUIRED**，按预注册未做 +5 复跑。

## 8. 限制 / 未做

- 仅 WSL2（i9-9900K）标量 `-O2`、single-thread、CPU6、public 整图 API；无锁频（WSL 无 cpufreq），无 SIMD/CUDA；未测 prealloc/into 模式（不属本轮门槛）。
- n=3/单元（perf14 完整集先例）；CI 仅反映本轮内轮次波动，不覆盖跨日/跨宿主/频率变化。所有整体单元与阈值相距甚远（R≤0.526），失败结论稳健；类别/ holdout 通过单元（如 eng15 ui_system R=1.196–4.495）仅代表本轮该内容/布局，不能外推到其它分布。
- 类别为既有完整集按固定规则合并（条目 ID 冻结）；newdata14/BearSheet 为固定小 holdout，单列不并入整体；不代表未见数据总体。
- 未测 I422/I444（无原生采样，不属 gate 固定集）、新操作码、SIMD/CUDA、完整集 ASan/UBSan；Alpha 审计为 raw 结构/逐字节回环/隐藏像素统计，不是色彩空间语义或产品级 alpha 载荷冻结。
- LZ4 只记录 raw block；不参与 pass/fail；其 header/checksum 口径与 QNC2/QOI/QOY 不同，仅计算成本对照。
- 未修改参考/工程/规范/其他目录；未 stage/commit；最终是否采用/如何下一轮追平由 lead/用户决定。

## 9. 建议（下一阶段）

1. 硬门槛保持：工程实现需整体每布局编/解严格 >上游、每固定类别 ≥0.95、逐流严格更小；当前整体 R 仅 0.28–0.53（eng15），需再削减 47–72% 耗时，且 16 条逐流尺寸失败（+80,101 B）需从比特流/语法层面解决（BearSheet I420/YUVA 占 +65,948 B）。
2. 优先级：先解 I420/YUVA 编码吞吐（R 0.28–0.35，最慢）与 YUVA/RGBA 流尺寸缺口；window/小占比类别虽已单独测得 FAIL，仍不得在后续裁剪中删去。
3. 类别通过单元（ui_system、icon_illustration YUVA 解码）可用于分析“哪些内容已追平”，但不改变整体/逐流门槛。
4. 下一轮预注册可把 `applies_to` 明确为 engineering-only，并保留 ref15 作为 800 行参考与码流等价对照的独立报告。

## 10. 证据索引

- 预注册/冻结：[PREREGISTRATION.md](PREREGISTRATION.md)、[PREREGISTRATION.json](PREREGISTRATION.json)、[results/frozen_manifest.json](results/frozen_manifest.json)、[manifests/suites.json](manifests/suites.json)。
- 最终结果：[results/gate_status.json](results/gate_status.json)、[gate_matrix.csv](results/gate_matrix.csv)、[overall_matrix.csv](results/overall_matrix.csv)、[category_matrix.csv](results/category_matrix.csv)、[results/final_runs.json](results/final_runs.json)、[results/raw_samples/](results/raw_samples/)、[results/stream_sizes/](results/stream_sizes/)、[results/quiet_gate_all.txt](results/quiet_gate_all.txt)、[results/ga_message_gate_all.txt](results/ga_message_gate_all.txt)、[results/environment_gate_all.json](results/environment_gate_all.json)。
- Verify：[results/verify_summary.json](results/verify_summary.json)、[size_audit.csv](results/size_audit.csv)、[size_failures.csv](results/size_failures.csv)、[alpha_stats.csv](results/alpha_stats.csv)、[results/line_count.json](results/line_count.json)、[results/build_info.json](results/build_info.json)、[results/raw_audit.json](results/raw_audit.json)。
- 既有先验：[results/current_gap.json](results/current_gap.json)、[current_gap.csv](results/current_gap.csv)。
- 脚本：`freeze_prereg.py`、`make_manifests.py`、`make_newdata14_raw.py`、`build.sh`、`audit_raw.py`、`count_candidate_lines.py`、`verify_gate.py`、`run_gate.py`、`analyze_gate.py`、`current_gap.py`、`record_freeze.py`、`roundtrip_probe.c`、`alpha_stats.c`、`flag_probe.c`、`check_quiet.sh`。
