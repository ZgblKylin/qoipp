# QOI Next 第22轮 gate22 正式独占静默验收报告

- 执行者：agent `gate22`；共享任务板 `task-119`；Timeline tree `tree-f98d717a2e44818d`；工作树 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（分支 `feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/gate22/` 与 ignored `bin/qoi-next-research/build-gate22/`；**未修改任何实现/规范/数据目录**；未执行 `git add/commit/stage`；未启动重 CPU 并行任务（测量窗口内仅单线程 perf_driver/bench_gate422/yuvbench 及 1 秒静默采样）。
- 时间线：预注册冻结 **2026-12-30T18:16:00+08:00**；初始静默窗口 **2026-12-30T18:19:42+08:00 → 2026-12-30T18:36:04+08:00**；补跑静默窗口 **2026-12-30T18:36:31+08:00 → 2026-12-30T18:46:17+08:00**；本报告生成于测量之后（结果只读汇总，未再运行任何计时）。
- 冻结文件 SHA-256：`PREREGISTRATION.json` `ad5a583f9f4619d91a40a657238cf689913ac9e12a161184f712820a1cd2eee0`；`PREREGISTRATION.md` `3362f03d715fdee5dbc761156918b2aef1e7b44d50de11fe589bd1a51b3a313a`（冻结后未修改）。

## 0. 结论摘要

**gate22 正式判定：FAIL_POINT（未通过，FAIL）**。36 个 gated 判定单元（8 套件 × 4 比较 + 422 × 4）：**PASS 22 / FAIL_POINT 6 / FAIL_CI 8**；无 UNMEASURED。

| 套件 | 判定 | 说明 |
|---|---|---|
| `rgb_strat` | **PASS** | 4/4 PASS（vs QOI 编 1.133/解 1.194；vs exp19 编 1.078/解 1.022） |
| `rgb_full59` | **PASS** | 4/4 PASS（vs QOI 编 1.069/解 1.188；vs exp19 编 1.034/解 1.017） |
| `rgba_strat` | **FAIL** | vs QOI 编 1.855/解 1.510 PASS；vs exp19 编 0.990 点估计过线但 CI 下界 0.964<0.97 FAIL_CI；解 PASS |
| `rgba_full148` | **FAIL** | vs QOI 编 1.446（<1.70）/解 1.263（<1.45）FAIL_POINT；vs exp19 编/解 PASS |
| `i420_strat` | **FAIL** | vs QOY3 编 1.128 PASS / 解 1.431 点估计过线但 CI 下界 1.346<1.35 FAIL_CI；vs exp19 编 1.010/解 1.027 均 CI 下界<0.98 FAIL_CI |
| `i420_full320` | **FAIL** | vs QOY3 编 1.066 点估计过线但 CI 下界 1.046<1.05 FAIL_CI / 解 1.382 PASS；vs exp19 编 0.995 CI 下界<0.98 FAIL_CI、解 0.957<0.98 FAIL_POINT |
| `yuva_strat` | **FAIL** | vs QOY4 编 1.259/解 1.956 PASS；vs exp19 编 0.986 CI 下界<0.98 FAIL_CI、解 0.964<0.98 FAIL_POINT |
| `yuva_full119` | **FAIL** | vs QOY4 编 1.069（<1.10）/解 1.678（<1.75）FAIL_POINT；vs exp19 编 1.013 PASS、解 1.025 CI 下界<0.98 FAIL_CI |
| `422_subset` | **PASS** | I422/I420 编 1.050/解 1.012、YUVA422P/YUVA420P 编 0.991/解 0.956，4/4 PASS（≥0.85） |
| `444_reference` | RECORD_ONLY | 仅参考记录（无阈值）：I444 编 407.0/解 559.2 MB/s；YUVA444P 编 585.4/解 861.9 MB/s（CPU6） |

- 证据质量：全部 72 个 (suite/422 layout × label × op) 汇总行 `hw_ok_all=1`、全部样本 `cpu=6`；`instr/B` 逐轮相对极差最大 **2.7e-5**（≈逐位稳定）；每个 verify CSV 的 `own_public_ok` 失败数为 **0**（public 模式回环 100% 通过）。
- 预注册阈值、套件成员、seed、bootstrap 方法均未因结果修改；实现/规范/数据未改。失败项如实判 FAIL。

## 1. 冻结、输入审计与两处执行偏差（如实披露）

### 1.1 预注册冻结（测量前）

- `PREREGISTRATION.md/json` 于 2026-12-30T18:16:00+08:00 落盘，早于任何 gate22 计时样本（首条计时样本 18:16:36，且该次运行因事后静默不满足被判无效并保留）。机器可读冻结内容包括：候选/基线头文件 SHA、插件/driver/框架源码与编译产物 SHA、8 套件 manifest SHA、422 子集 manifest/IDs SHA、444 fixture SHA、阈值、轮数、seed、bootstrap seed=20261230/B=10000、静默判据、复跑规则与命令。
- 输入审计（`results/inputs_audit.json`，冻结前执行）：8 套件 747 个 raw 文件 + 4×102 个 422 子集 raw 文件全部存在、大小一致、SHA-256 与 manifest 一致（**0 失败**）；422 子集 102 项 ID/raw 字节与 `timing_422_subset.json`、`timing_422_subset_ids.txt` 完全一致。审计耗时 72.3 s。

| 文件 | SHA-256 |
|---|---|
| `research/qoi-next/c99ref21_core/qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` |
| `research/qoi-next/c99ref21_core/qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` |
| `research/qoi-next/c99ref21_yuv/qoi_yuv.h` | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` |
| `research/qoi-next/exp19_rgb/qoi_plus.h` | `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c` |
| `research/qoi-next/exp19_yuv/qoi_yuv.h` | `6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200` |
| `research/qoi-next/exp19_yuv/qoi_yuv_api.h` | `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` |
| `third_party/qoi.h` | `34e75142624c233469a08a2b30e5549cce07f03c6b44bb0d4b74f06fcacf12ac` |
| `third_party/qoy.h` | `be5bd3225fc4670ed5f3436895cc3793b718024932bfd84fd8f3b8b6e1ebdb53` |
| `research/qoi-next/gate22/bench_gate422.c` | `6e55f54542b905ea1fc6d36b651c907fdd72eb60dbfcda2145886bbdcd044509` |
| `research/qoi-next/gate22/analyze_gate22.py` | `fcd302a71fabd3332f53c5f02fa82868f03de386f7b75450c507b8f7cc824150` |
| `bin/qoi-next-research/build-gate22/perf_driver` | `b55ec7893f3948430488b8d0dec185fb167983f30e4fab542fbff5f540fc70bf` |

完整清单见 `results/frozen_inputs_sha256.json` 与 `PREREGISTRATION.json`（41 个源码/输入 + 24 个二进制产物）。

### 1.2 偏差 1：运行后静默快照需等待自身 loadavg 尾迹（runner 实现修正）

- 现象：首条计时尝试 `rgb_strat` attempt1（18:16:36–18:17:00，rc=0）运行结束时立即快照得 `loadavg(1m)=0.53`。原因是**单线程计时进程本身在运行期间计入系统 loadavg**（约 23 s 满载 → 1m loadavg 由 0.29 升至 0.53），并非外部负载。
- 处置：冻结规则要求运行前后快照都满足 loadavg<0.30 / CPU6 busy<5% / 无外部进程。为**按字面执行冻结规则**，runner 修改为：每次运行结束后等待自身 loadavg 尾迹衰减（最多 24×5 s）直到满足同一静默判据，再采 after 快照并判定有效；窗口结束同样等待后再采 `window_after`。**静默判据、阈值、统计、seed、轮数、套件成员均未改变**。
- 记录：`results/runner_amendment.json`；`run_gate22.py` 冻结 SHA `652e5f298877c5ec6da5f257134778eb08ae978b1d1794fa2b7d8783b2d20624` → 修订 SHA `5b031a00d3a5d2c3f14a4d9adc08115df13ea3acb1a5479562f82cc2addcc94d`。首个无效 attempt 的 raw/verify/sizes 完整保留在 `raw_samples/invalid/`（`rgb_strat__attempt1__rgb_strat.csv`），未进入任何判定。
- 该修正也意味着每次运行后有 30–75 s 的静默回落等待（全部记录在 `quiet_checks.jsonl`），这是总墙钟 26.5 min 的主要原因。

### 1.3 偏差 2：补跑轮数误用初始轮数（strat 补跑 7 轮而非 +5），主分析按预注册上限截断

- 现象：冻结 runner 的补跑复用套件初始 samples 配置，导致 3 个 strat 套件（rgba_strat、i420_strat、yuva_strat）补跑产生 **7 轮**（初始 7 + 补跑 7 = 14 > 预注册合并上限 12）；3 个 full 套件补跑 5 轮（5+5=10，符合）；422 未触发补跑。
- 处置（未改任何统计/阈值/成员）：**主分析**按预注册规则 `+5 轮、合并上限 12` 确定性保留补跑文件的第 0..4 轮（前 5 轮），与初始 7 轮合并 = 12 轮；full 套件保留全部 5 个补跑轮（合计 10）。**全部 14 轮未截断结果**保留为敏感性分析 `*_final_uncapped14.*`。记录见 `results/rerun_deviation.json`、`gate_status.json.kept_rows`；被截断的 2 轮原始样本仍在 `raw_samples/<suite>__rerun.csv` 中（未删除）。
- 敏感性：未截断 14 轮合并 = PASS 23 / FAIL_POINT 6 / FAIL_CI 7；主分析（12 轮）= PASS 22 / FAIL_POINT 6 / FAIL_CI 8。唯一状态差异：`i420_strat ref21yuv/qoy_e2e decode` 在 14 轮为 PASS（1.448, CI 1.376–1.500），在 12 轮为 FAIL_CI（1.431, CI 1.346–1.455）。**总体判定两者均为 FAIL_POINT，结论不变。**

## 2. 静默窗口证据

- 静默脚本：`research/qoi-next/gate22/check_quiet.sh`（基于 perf14，增加外部进程 pgrep 检查）；判据：**loadavg(1m) < 0.30 且 CPU6 1s busy_pct < 5.0 且无其他 perf_driver/bench_gate422/bench_yuv/yuvbench/gcc/cc1 进程**。
- 共记录 **177** 次快照：满足判据 41 次、不满足 136 次。所有不满足项均为：(a) 首次开始前审计 I/O 尾迹（load1 0.31）；(b) 本计时进程自身运行后的 loadavg 衰减等待（0.30–1.09，foreign 始终为空）；(c) 衰减等待中个别 1 s 采样 CPU6 busy 7.0%/10.1% 被拒绝继续等。**没有任何有效运行的前后快照超出阈值，也没有任何快照发现外部 perf_driver/gcc 等进程（foreign_processes 恒为空）**。
- 首窗口：开始前 18:19:42 检查 load1 **0.25**、CPU6 **1.0%**、foreign 空；结束后 18:36:04 检查 load1 **0.26**、CPU6 **0.0%**、foreign 空。
- 补跑窗口：开始前 18:36:31 检查 load1 **0.17**、CPU6 **0.0%**、foreign 空；结束后 18:46:17 检查 load1 **0.24**、CPU6 **1.0%**、foreign 空。
- 每个 suite/422/444 运行前后均快照；下表 before/after 为有效运行的前后 load1 与 CPU6 busy%（全部满足 <0.30 / <5.0）：

| 运行 | 有效 | rc | 运行秒 | before load1/CPU6 | after load1/CPU6 |
|---|---|---:|---:|---|---|
| `rgb_strat` | 否（保留在 invalid/） | 0 | 23.26 | 0.29 / 0.0% | 0.53 / 3.9% |
| `rgb_strat` | 是 | 0 | 24.0 | 0.23 / 0.0% | 0.29 / 0.0% |
| `rgb_full59` | 是 | 0 | 135.72 | 0.29 / 0.0% | 0.29 / 0.0% |
| `rgba_strat` | 是 | 0 | 6.98 | 0.29 / 0.0% | 0.26 / 0.0% |
| `rgba_full148` | 是 | 0 | 17.82 | 0.26 / 0.0% | 0.27 / 1.0% |
| `i420_strat` | 是 | 0 | 13.97 | 0.25 / 0.0% | 0.25 / 0.0% |
| `i420_full320` | 是 | 0 | 232.37 | 0.25 / 0.0% | 0.26 / 0.0% |
| `yuva_strat` | 是 | 0 | 10.19 | 0.26 / 0.0% | 0.29 / 0.0% |
| `yuva_full119` | 是 | 0 | 12.91 | 0.29 / 0.0% | 0.29 / 0.0% |
| `gate422` | 是 | 0 | 25.96 | 0.27 / 0.0% | 0.29 / 0.0% |
| `444_i444` | 是 | 0 | 6.92 | 0.29 / 0.0% | 0.27 / 0.0% |
| `444_yuva444p` | 是 | 0 | 6.31 | 0.25 / 0.0% | 0.29 / 1.0% |
| `i420_full320__rerun` | 是 | 0 | 223.03 | 0.17 / 0.0% | 0.28 / 3.0% |
| `i420_strat__rerun` | 是 | 0 | 14.31 | 0.28 / 0.0% | 0.29 / 0.0% |
| `rgba_full148__rerun` | 是 | 0 | 18.17 | 0.29 / 0.0% | 0.27 / 0.0% |
| `rgba_strat__rerun` | 是 | 0 | 6.7 | 0.27 / 0.0% | 0.28 / 0.0% |
| `yuva_full119__rerun` | 是 | 0 | 13.43 | 0.28 / 0.0% | 0.29 / 0.0% |
| `yuva_strat__rerun` | 是 | 0 | 9.34 | 0.29 / 0.0% | 0.24 / 0.0% |

## 3. 环境与计时协议

- 环境：Linux Desktop-ZgblKylin 6.18.58.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Tue Oct 27 00:24:11 UTC 2026 x86_64 GNU/Linux；gcc gcc (GCC) 16.2.1 20260810；g++ g++ (GCC) 16.2.1 20260810；liblz4 1.11.1；perf_event_paranoid=2；CPU6 频率 `no-cpufreq`（WSL 无 cpufreq，未锁频）。
- CPU/拓扑：`Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`，16 逻辑 CPU（8 核 ×2 HT，WSL2）；全部样本 `cpu=6`（`sched_setaffinity`，驱动记录 `sched_getcpu`）。
- 编译：driver: g++ -O2 -std=c++14; plugins: gcc -O2 -std=c99 (strict -Wall -Wextra -Wpedantic -Werror for ref/core/exp19yuv); no -march=native, no SIMD flags。
- 计时口径：单线程；`CLOCK_MONOTONIC_RAW`；public 整图 API（每次调用分配输出）；full 套件 `target_ms=1, warmup_ms=0`（每 job 1 warmup pass + 每轮 ≥1 完整 pass）n=5；strat 套件 `target_ms=120, warmup_ms=30` n=7；同 suite 内候选/基线每轮随机交错（perf_driver `std::mt19937_64`；422 驱动 xorshift64* Fisher–Yates）；422 102 项子集 16 job（4 布局 × {codec 编, codec 解, LZ4 编, LZ4 解}）7×120ms；444 `yuvbench time` 7×120ms（顺序 job，非随机，仅参考）。
- 硬件计数器：`perf_event_open` 用户态 instructions/cycles（exclude_kernel=1, exclude_hv=1）。**所有样本 `hw_ok=1`**；`instr/B` 逐轮相对极差最大 2.7e-5（rgba_full148 解码等），其余 0.0；无 instr/B 不稳定。**所有样本 CPU=6、mode=public**。
- verify：8 套件每次有效运行（含补跑）均生成 verify CSV；`own_public_ok` 失败 0、`own_prealloc_ok` 均 -1（public 模式）；行数：rgb_strat 36、rgb_full59 177、rgba_strat 96、rgba_full148 444、i420_strat 100、i420_full320 1280、yuva_strat 128、yuva_full119 476（每套 = items × labels）。422 驱动在计时前逐项 encode→decode 回环全部通过（日志 `VERIFY layout=...` 四行）。

## 4. 每 suite / 标签 / 操作结果（主分析，静默窗口原始样本汇总）

MB/s 为 raw 字节口径的逐轮中位数（min–max）；instr/B、cycles/B 为逐轮中位数；全部 72 行 hw_ok=1、CPU=6。

| suite | label | op | n | MB/s 中位 (min–max) | instr/B | cycles/B |
|---|---|---|---:|---|---:|---:|
| `rgb_strat` | `qoi_c` | encode | 7 | 391.46 (383.72–399.89) | 18.311 | 9.997 |
| `rgb_strat` | `qoi_c` | decode | 7 | 551.69 (466.60–558.82) | 12.771 | 7.545 |
| `rgb_strat` | `qoi_plus19` | encode | 7 | 410.42 (399.85–450.43) | 16.683 | 9.420 |
| `rgb_strat` | `qoi_plus19` | decode | 7 | 639.60 (527.01–675.59) | 10.867 | 6.276 |
| `rgb_strat` | `qpu21` | encode | 7 | 450.41 (419.53–457.45) | 16.697 | 8.827 |
| `rgb_strat` | `qpu21` | decode | 7 | 653.11 (611.54–670.08) | 10.326 | 6.165 |
| `rgb_full59` | `qoi_c` | encode | 5 | 360.42 (352.45–364.86) | 20.677 | 10.943 |
| `rgb_full59` | `qoi_c` | decode | 5 | 450.53 (446.95–454.59) | 15.103 | 8.746 |
| `rgb_full59` | `qoi_plus19` | encode | 5 | 369.37 (368.39–373.93) | 19.079 | 10.625 |
| `rgb_full59` | `qoi_plus19` | decode | 5 | 522.21 (520.13–534.52) | 13.319 | 7.511 |
| `rgb_full59` | `qpu21` | encode | 5 | 385.15 (377.17–388.00) | 19.095 | 10.227 |
| `rgb_full59` | `qpu21` | decode | 5 | 533.38 (530.91–535.68) | 12.585 | 7.418 |
| `rgba_strat` | `qoi_c` | encode | 12 | 997.27 (899.13–1034.89) | 9.476 | 4.096 |
| `rgba_strat` | `qoi_c` | decode | 12 | 1574.34 (1489.66–1665.39) | 5.292 | 2.580 |
| `rgba_strat` | `qoi_plus19` | encode | 12 | 1856.43 (1799.90–1992.11) | 4.147 | 2.189 |
| `rgba_strat` | `qoi_plus19` | decode | 12 | 2352.48 (2195.38–2398.49) | 2.666 | 1.775 |
| `rgba_strat` | `qpu21` | encode | 12 | 1867.45 (1813.16–1997.56) | 4.147 | 2.164 |
| `rgba_strat` | `qpu21` | decode | 12 | 2358.29 (2199.79–2512.87) | 2.519 | 1.680 |
| `rgba_full148` | `qoi_c` | encode | 10 | 702.26 (673.52–730.95) | 11.451 | 5.734 |
| `rgba_full148` | `qoi_c` | decode | 10 | 1016.20 (965.84–1040.67) | 7.171 | 3.999 |
| `rgba_full148` | `qoi_plus19` | encode | 10 | 1031.04 (988.34–1072.81) | 6.433 | 3.919 |
| `rgba_full148` | `qoi_plus19` | decode | 10 | 1189.41 (1166.00–1243.44) | 4.847 | 3.361 |
| `rgba_full148` | `qpu21` | encode | 10 | 1025.66 (981.17–1071.02) | 6.433 | 3.929 |
| `rgba_full148` | `qpu21` | decode | 10 | 1293.61 (1221.22–1361.36) | 4.537 | 3.170 |
| `i420_strat` | `ref21yuv` | encode | 12 | 447.43 (401.01–473.65) | 18.376 | 9.077 |
| `i420_strat` | `ref21yuv` | decode | 12 | 742.04 (630.02–797.97) | 10.851 | 5.493 |
| `i420_strat` | `exp19yuv` | encode | 12 | 440.47 (330.78–478.29) | 18.228 | 9.021 |
| `i420_strat` | `exp19yuv` | decode | 12 | 739.25 (691.56–777.35) | 10.778 | 5.351 |
| `i420_strat` | `qoy_e2e` | encode | 12 | 393.40 (372.71–415.23) | 19.331 | 10.262 |
| `i420_strat` | `qoy_e2e` | decode | 12 | 520.57 (391.72–550.56) | 17.001 | 7.631 |
| `i420_strat` | `lz4_fast` | encode | 12 | 738.47 (318.85–790.54) | 9.472 | 5.415 |
| `i420_strat` | `lz4_fast` | decode | 12 | 3160.24 (2897.20–3555.73) | 2.325 | 1.262 |
| `i420_full320` | `ref21yuv` | encode | 10 | 432.10 (365.06–441.47) | 19.506 | 9.413 |
| `i420_full320` | `ref21yuv` | decode | 10 | 722.26 (637.63–749.34) | 11.399 | 5.500 |
| `i420_full320` | `exp19yuv` | encode | 10 | 421.43 (385.25–442.19) | 19.337 | 9.354 |
| `i420_full320` | `exp19yuv` | decode | 10 | 754.06 (730.53–769.24) | 11.326 | 5.331 |
| `i420_full320` | `qoy_e2e` | encode | 10 | 405.49 (326.97–413.19) | 19.754 | 9.917 |
| `i420_full320` | `qoy_e2e` | decode | 10 | 523.59 (502.35–528.46) | 17.541 | 7.717 |
| `i420_full320` | `lz4_fast` | encode | 10 | 715.08 (586.16–728.64) | 9.779 | 5.622 |
| `i420_full320` | `lz4_fast` | decode | 10 | 3266.67 (2087.32–3384.91) | 2.514 | 1.224 |
| `yuva_strat` | `ref21yuv` | encode | 12 | 956.61 (895.11–1009.21) | 8.173 | 4.216 |
| `yuva_strat` | `ref21yuv` | decode | 12 | 1642.35 (1363.05–1730.26) | 4.519 | 2.447 |
| `yuva_strat` | `exp19yuv` | encode | 12 | 962.22 (913.22–1036.02) | 8.308 | 4.232 |
| `yuva_strat` | `exp19yuv` | decode | 12 | 1653.50 (1523.46–1800.55) | 4.486 | 2.420 |
| `yuva_strat` | `qoy_e2e` | encode | 12 | 772.00 (687.60–823.66) | 12.251 | 5.293 |
| `yuva_strat` | `qoy_e2e` | decode | 12 | 828.59 (753.61–885.24) | 9.504 | 4.833 |
| `yuva_strat` | `lz4_fast` | encode | 12 | 1565.12 (1381.74–1654.55) | 3.242 | 2.601 |
| `yuva_strat` | `lz4_fast` | decode | 12 | 4795.27 (4321.74–5171.15) | 1.471 | 0.846 |
| `yuva_full119` | `ref21yuv` | encode | 10 | 746.25 (708.23–795.18) | 10.268 | 5.395 |
| `yuva_full119` | `ref21yuv` | decode | 10 | 1374.41 (1260.24–1429.56) | 5.777 | 2.941 |
| `yuva_full119` | `exp19yuv` | encode | 10 | 749.15 (696.06–784.16) | 10.440 | 5.502 |
| `yuva_full119` | `exp19yuv` | decode | 10 | 1350.22 (1276.27–1398.76) | 5.745 | 2.987 |
| `yuva_full119` | `qoy_e2e` | encode | 10 | 689.51 (667.13–732.54) | 12.954 | 5.923 |
| `yuva_full119` | `qoy_e2e` | decode | 10 | 799.95 (776.88–855.92) | 10.152 | 5.027 |
| `yuva_full119` | `lz4_fast` | encode | 10 | 1256.10 (1105.82–1317.05) | 4.743 | 3.231 |
| `yuva_full119` | `lz4_fast` | decode | 10 | 4666.13 (4053.25–5329.18) | 1.615 | 0.841 |
| `422_subset:i420` | `ref21yuv` | encode | 7 | 586.23 (543.59–624.30) | 13.428 | 6.867 |
| `422_subset:i420` | `ref21yuv` | decode | 7 | 1062.87 (962.77–1077.74) | 7.941 | 3.892 |
| `422_subset:i420` | `lz4_fast` | encode | 7 | 976.34 (881.20–1039.70) | 6.613 | 4.183 |
| `422_subset:i420` | `lz4_fast` | decode | 7 | 4484.15 (4188.90–4588.23) | 1.891 | 0.932 |
| `422_subset:i422` | `ref21yuv` | encode | 7 | 637.20 (592.83–662.86) | 13.281 | 6.498 |
| `422_subset:i422` | `ref21yuv` | decode | 7 | 1068.19 (1005.49–1095.99) | 7.977 | 3.920 |
| `422_subset:i422` | `lz4_fast` | encode | 7 | 996.86 (952.24–1052.74) | 6.333 | 4.108 |
| `422_subset:i422` | `lz4_fast` | decode | 7 | 4228.03 (4125.54–4346.68) | 1.925 | 0.942 |
| `422_subset:yuva420p` | `ref21yuv` | encode | 7 | 871.72 (809.84–895.86) | 9.336 | 4.772 |
| `422_subset:yuva420p` | `ref21yuv` | decode | 7 | 1502.79 (1404.40–1615.30) | 5.382 | 2.694 |
| `422_subset:yuva420p` | `lz4_fast` | encode | 7 | 1534.64 (1338.83–1594.57) | 4.516 | 2.723 |
| `422_subset:yuva420p` | `lz4_fast` | decode | 7 | 5848.30 (5626.08–6198.47) | 1.292 | 0.683 |
| `422_subset:yuva422p` | `ref21yuv` | encode | 7 | 845.53 (817.11–888.22) | 9.964 | 4.812 |
| `422_subset:yuva422p` | `ref21yuv` | decode | 7 | 1442.33 (1376.70–1543.82) | 5.852 | 2.846 |
| `422_subset:yuva422p` | `lz4_fast` | encode | 7 | 1362.01 (1267.69–1382.28) | 4.679 | 2.985 |
| `422_subset:yuva422p` | `lz4_fast` | decode | 7 | 5489.73 (5124.37–5723.80) | 1.420 | 0.746 |

## 5. 判定表（同轮配对 R_i 中位数 + 10,000 次固定 seed bootstrap 95% CI）

方法：`R_i = MB/s(cand, round i) / MB/s(base, round i)`（同 suite/来源/轮/op）；点估计 = `median(R_i)`；95% CI = 固定 seed `20261230` 的 10,000 次中位数 percentile bootstrap（`random.Random(20261230)`，nearest-rank `sorted[249]..sorted[9749]`）；**零样本剔除**。通过要求点估计与 CI 下界均在通过侧（`>` 严格、`≥` 非严格）；点估计失败 → FAIL_POINT（不复跑）；点估计过线但 CI 跨线 → 补跑 +5 轮合并后复算（主分析上限 12 轮）；合并后仍跨线 → FAIL_CI。

| 套件 | 候选/基线 | op | n | R 中位 | 95% CI | 阈值 | 判定 |
|---|---|---|---:|---:|---|---:|---|
| `rgb_strat` | qpu21/qoi_c | encode | 7 | **1.1330** | [1.0985, 1.1612] | >1.05 | **PASS** |
| `rgb_strat` | qpu21/qoi_c | decode | 7 | **1.1942** | [1.1614, 1.2481] | >1.05 | **PASS** |
| `rgb_strat` | qpu21/qoi_plus19 | encode | 7 | **1.0775** | [1.0000, 1.1163] | >=0.97 | **PASS** |
| `rgb_strat` | qpu21/qoi_plus19 | decode | 7 | **1.0221** | [0.9826, 1.0477] | >=0.97 | **PASS** |
| `rgb_full59` | qpu21/qoi_c | encode | 5 | **1.0686** | [1.0560, 1.0701] | >1.05 | **PASS** |
| `rgb_full59` | qpu21/qoi_c | decode | 5 | **1.1878** | [1.1679, 1.1906] | >1.05 | **PASS** |
| `rgb_full59` | qpu21/qoi_plus19 | encode | 5 | **1.0339** | [1.0221, 1.0462] | >=0.97 | **PASS** |
| `rgb_full59` | qpu21/qoi_plus19 | decode | 5 | **1.0167** | [0.9979, 1.0287] | >=0.97 | **PASS** |
| `rgba_strat` | qpu21/qoi_c | encode | 12 | **1.8546** | [1.8217, 1.9749] | >1.7 | **PASS** |
| `rgba_strat` | qpu21/qoi_c | decode | 12 | **1.5103** | [1.4603, 1.5519] | >1.45 | **PASS** |
| `rgba_strat` | qpu21/qoi_plus19 | encode | 12 | **0.9899** | [0.9637, 1.0586] | >=0.97 | **FAIL_CI** |
| `rgba_strat` | qpu21/qoi_plus19 | decode | 12 | **1.0125** | [0.9769, 1.0342] | >=0.97 | **PASS** |
| `rgba_full148` | qpu21/qoi_c | encode | 10 | **1.4458** | [1.4039, 1.5293] | >1.7 | **FAIL_POINT** |
| `rgba_full148` | qpu21/qoi_c | decode | 10 | **1.2634** | [1.2291, 1.3152] | >1.45 | **FAIL_POINT** |
| `rgba_full148` | qpu21/qoi_plus19 | encode | 10 | **1.0062** | [0.9767, 1.0213] | >=0.97 | **PASS** |
| `rgba_full148` | qpu21/qoi_plus19 | decode | 10 | **1.0826** | [1.0334, 1.1059] | >=0.97 | **PASS** |
| `i420_strat` | ref21yuv/qoy_e2e | encode | 12 | **1.1283** | [1.0686, 1.1608] | >=1.05 | **PASS** |
| `i420_strat` | ref21yuv/qoy_e2e | decode | 12 | **1.4312** | [1.3457, 1.4550] | >=1.35 | **FAIL_CI** |
| `i420_strat` | ref21yuv/exp19yuv | encode | 12 | **1.0098** | [0.9730, 1.0506] | >=0.98 | **FAIL_CI** |
| `i420_strat` | ref21yuv/exp19yuv | decode | 12 | **1.0272** | [0.9759, 1.0519] | >=0.98 | **FAIL_CI** |
| `i420_full320` | ref21yuv/qoy_e2e | encode | 10 | **1.0664** | [1.0457, 1.0837] | >=1.05 | **FAIL_CI** |
| `i420_full320` | ref21yuv/qoy_e2e | decode | 10 | **1.3822** | [1.3688, 1.4092] | >=1.35 | **PASS** |
| `i420_full320` | ref21yuv/exp19yuv | encode | 10 | **0.9947** | [0.9668, 1.0291] | >=0.98 | **FAIL_CI** |
| `i420_full320` | ref21yuv/exp19yuv | decode | 10 | **0.9574** | [0.9464, 0.9773] | >=0.98 | **FAIL_POINT** |
| `yuva_strat` | ref21yuv/qoy_e2e | encode | 12 | **1.2587** | [1.2033, 1.3218] | >=1.1 | **PASS** |
| `yuva_strat` | ref21yuv/qoy_e2e | decode | 12 | **1.9562** | [1.9085, 2.0354] | >=1.75 | **PASS** |
| `yuva_strat` | ref21yuv/exp19yuv | encode | 12 | **0.9865** | [0.9621, 1.0079] | >=0.98 | **FAIL_CI** |
| `yuva_strat` | ref21yuv/exp19yuv | decode | 12 | **0.9644** | [0.9419, 1.0293] | >=0.98 | **FAIL_POINT** |
| `yuva_full119` | ref21yuv/qoy_e2e | encode | 10 | **1.0690** | [1.0470, 1.1065] | >=1.1 | **FAIL_POINT** |
| `yuva_full119` | ref21yuv/qoy_e2e | decode | 10 | **1.6782** | [1.6380, 1.7787] | >=1.75 | **FAIL_POINT** |
| `yuva_full119` | ref21yuv/exp19yuv | encode | 10 | **1.0129** | [0.9812, 1.0471] | >=0.98 | **PASS** |
| `yuva_full119` | ref21yuv/exp19yuv | decode | 10 | **1.0251** | [0.9701, 1.0515] | >=0.98 | **FAIL_CI** |
| `422_subset:i422/i420` | i422/i420 | encode | 7 | **1.0496** | [1.0113, 1.1408] | >=0.85 | **PASS** |
| `422_subset:i422/i420` | i422/i420 | decode | 7 | **1.0119** | [0.9639, 1.0606] | >=0.85 | **PASS** |
| `422_subset:yuva422p/yuva420p` | yuva422p/yuva420p | encode | 7 | **0.9915** | [0.9489, 1.0019] | >=0.85 | **PASS** |
| `422_subset:yuva422p/yuva420p` | yuva422p/yuva420p | decode | 7 | **0.9557** | [0.9482, 0.9805] | >=0.85 | **PASS** |

### 5.1 失败单元（14/36）

| 套件 | 候选/基线 | op | R 中位 | 95% CI | 阈值 | 判定 | cand/base MB/s | instr/B (cand vs base) | cycles/B (cand vs base) |
|---|---|---|---:|---|---:|---|---|---|---|
| `rgba_strat` | qpu21/qoi_plus19 | encode | 0.9899 | [0.9637, 1.0586] | >=0.97 | **FAIL_CI** | 1867.45 / 1856.43 | 4.147 vs 4.147 | 2.164 vs 2.189 |
| `rgba_full148` | qpu21/qoi_c | encode | 1.4458 | [1.4039, 1.5293] | >1.7 | **FAIL_POINT** | 1025.66 / 702.26 | 6.433 vs 11.451 | 3.929 vs 5.734 |
| `rgba_full148` | qpu21/qoi_c | decode | 1.2634 | [1.2291, 1.3152] | >1.45 | **FAIL_POINT** | 1293.61 / 1016.20 | 4.537 vs 7.171 | 3.170 vs 3.999 |
| `i420_strat` | ref21yuv/qoy_e2e | decode | 1.4312 | [1.3457, 1.4550] | >=1.35 | **FAIL_CI** | 742.04 / 520.57 | 10.851 vs 17.001 | 5.493 vs 7.631 |
| `i420_strat` | ref21yuv/exp19yuv | encode | 1.0098 | [0.9730, 1.0506] | >=0.98 | **FAIL_CI** | 447.43 / 440.47 | 18.376 vs 18.228 | 9.077 vs 9.021 |
| `i420_strat` | ref21yuv/exp19yuv | decode | 1.0272 | [0.9759, 1.0519] | >=0.98 | **FAIL_CI** | 742.04 / 739.25 | 10.851 vs 10.778 | 5.493 vs 5.351 |
| `i420_full320` | ref21yuv/qoy_e2e | encode | 1.0664 | [1.0457, 1.0837] | >=1.05 | **FAIL_CI** | 432.10 / 405.49 | 19.506 vs 19.754 | 9.413 vs 9.917 |
| `i420_full320` | ref21yuv/exp19yuv | encode | 0.9947 | [0.9668, 1.0291] | >=0.98 | **FAIL_CI** | 432.10 / 421.43 | 19.506 vs 19.337 | 9.413 vs 9.354 |
| `i420_full320` | ref21yuv/exp19yuv | decode | 0.9574 | [0.9464, 0.9773] | >=0.98 | **FAIL_POINT** | 722.26 / 754.06 | 11.399 vs 11.326 | 5.500 vs 5.331 |
| `yuva_strat` | ref21yuv/exp19yuv | encode | 0.9865 | [0.9621, 1.0079] | >=0.98 | **FAIL_CI** | 956.61 / 962.22 | 8.173 vs 8.308 | 4.216 vs 4.232 |
| `yuva_strat` | ref21yuv/exp19yuv | decode | 0.9644 | [0.9419, 1.0293] | >=0.98 | **FAIL_POINT** | 1642.35 / 1653.50 | 4.519 vs 4.486 | 2.447 vs 2.420 |
| `yuva_full119` | ref21yuv/qoy_e2e | encode | 1.0690 | [1.0470, 1.1065] | >=1.1 | **FAIL_POINT** | 746.25 / 689.51 | 10.268 vs 12.954 | 5.395 vs 5.923 |
| `yuva_full119` | ref21yuv/qoy_e2e | decode | 1.6782 | [1.6380, 1.7787] | >=1.75 | **FAIL_POINT** | 1374.41 / 799.95 | 5.777 vs 10.152 | 2.941 vs 5.027 |
| `yuva_full119` | ref21yuv/exp19yuv | decode | 1.0251 | [0.9701, 1.0515] | >=0.98 | **FAIL_CI** | 1374.41 / 1350.22 | 5.777 vs 5.745 | 2.941 vs 2.987 |

PASS 单元（22/36）见 `results/pairs_final.csv` 或上表；未在失败清单中的 gated 行均为 PASS。

## 6. 422 补充、LZ4 记录与 444 参考

### 6.1 422/420 按轮配对（102 项子集，7×120ms，CPU6，seed 2209，hw_ok=1）

| 配对 | op | n | R 中位 | 95% CI | 阈值 | 判定 | cand/base MB/s |
|---|---|---:|---:|---|---:|---|---|
| i422/i420 | encode | 7 | **1.0496** | [1.0113, 1.1408] | ≥0.85 | **PASS** | 637.20 / 586.23 |
| i422/i420 | decode | 7 | **1.0119** | [0.9639, 1.0606] | ≥0.85 | **PASS** | 1068.19 / 1062.87 |
| yuva422p/yuva420p | encode | 7 | **0.9915** | [0.9489, 1.0019] | ≥0.85 | **PASS** | 845.53 / 871.72 |
| yuva422p/yuva420p | decode | 7 | **0.9557** | [0.9482, 0.9805] | ≥0.85 | **PASS** | 1442.33 / 1502.79 |

LZ4 Fast（liblz4 1.11.1，raw block accel=1，仅记录，不设阈值）：i422/i420 encode = 1.0726 [0.9354, 1.0809]；i422/i420 decode = 0.9337 [0.9215, 1.0183]；yuva422p/yuva420p encode = 0.8798 [0.8663, 0.9061]；yuva422p/yuva420p decode = 0.9350 [0.9102, 0.9749]。

### 6.2 444 参考记录（yuvbench，7×120ms，CPU6；仅参考，无阈值）

| 模型 | label | op | n | MB/s 中位 (min–max) | instr/B | cycles/B | stream B | raw B |
|---|---|---|---:|---|---:|---:|---:|---:|
| i444 | `qpu_i444` | encode | 7 | 407.01 (389.35–431.77) | 19.398 | 9.764 | 7568870 | 24883200 |
| i444 | `qpu_i444` | decode | 7 | 559.25 (534.09–602.94) | 13.038 | 7.146 | 24883200 | 24883200 |
| i444 | `qpu_rgb_ref` | encode | 7 | 388.17 (353.11–411.74) | 18.345 | 10.538 | 8484384 | 24883200 |
| i444 | `qpu_rgb_ref` | decode | 7 | 524.46 (460.93–534.01) | 12.015 | 7.664 | 24883200 | 24883200 |
| i444 | `qoi_rgb_ref` | encode | 7 | 375.67 (360.25–410.94) | 19.491 | 10.828 | 10950028 | 24883200 |
| i444 | `qoi_rgb_ref` | decode | 7 | 473.02 (458.05–504.80) | 13.540 | 8.351 | 24883200 | 24883200 |
| yuva444p | `qpu_yuva444p` | encode | 7 | 585.44 (551.55–595.77) | 14.878 | 7.013 | 3511067 | 19440000 |
| yuva444p | `qpu_yuva444p` | decode | 7 | 861.91 (776.27–886.98) | 9.995 | 4.748 | 19440000 | 19440000 |
| yuva444p | `qpu_rgb_ref` | encode | 7 | 735.79 (672.84–762.00) | 10.200 | 5.316 | 3579890 | 19440000 |
| yuva444p | `qpu_rgb_ref` | decode | 7 | 964.02 (944.54–974.05) | 7.379 | 4.267 | 19440000 | 19440000 |
| yuva444p | `qoi_rgb_ref` | encode | 7 | 567.49 (527.52–576.91) | 14.925 | 7.366 | 4246943 | 19440000 |
| yuva444p | `qoi_rgb_ref` | decode | 7 | 742.93 (725.69–792.66) | 9.647 | 5.260 | 19440000 | 19440000 |

- 444 说明：I444 fixture = `auto_cam00_f00`（3840×2160，raw 24,883,200 B，码流 7,568,870 B）；YUVA444P fixture = `r14n05`（2700×1800，raw 19,440,000 B，码流 3,511,067 B）；均为最近邻上采样派生 4:4:4 输入（非原生采集）。QPU 使用 `qpu_encode_planar444/decode_planar444`（调用方缓冲区为该公共 API 契约）；`qpu_rgb_ref`/`qoi_rgb_ref` 为同字节 RGB/RGBA 模型参考。job 顺序执行、非随机交错（局限）；全部 hw_ok=1、CPU=6。

## 7. 失败项根因分析（只读观察；不修改实现/门槛）

1. **RGBA full148 vs QOI（编 1.446 < 1.70，解 1.263 < 1.45）**：这是本轮最大失败。完整 148 项（318.1 MB）与 strat 32 项（51.2 MB）内容分布不同：qpu21 与 exp19 逐字节等价、编码器 instr/B 完全相同（`qpu21` 6.4326 = `qoi_plus19` 6.4326），相对 QOI 则是 6.4326 vs 11.4506（指令少 43.8%），但 MB/s 仅 1.446（qpu21 1025.7 vs QOI 702.3）；strat 上 instr 比 4.1474 vs 9.4759（少 56.2%）、速度为 1.855。说明 full 集里有更多低压缩/高熵 RGBA 内容（r9_alpha_holdout、大截图、角色立绘），QOI 每字节指令上升且 QPU 的每指令周期/存储行为相对变差（cycles/B 3.929 vs 5.734 → 仅 1.46×，而 strat 2.164 vs 4.096 → 1.89×）。解码同理：full qpu21 1293.6 vs QOI 1016.2（1.263），instr/B 4.537 vs 7.171、cycles/B 3.170 vs 3.999；strat 1.510。**预注册的 1.70/1.45 线源自 strat 短筛口径，full 集未达到；非正确性/字节问题（verify 0 失败、与 exp19 字节等价）。**
2. **I420 full320 vs exp19 解 0.957（点估计失败）；strat 与 full 对 exp19 的 CI 下界均 <0.98**：full 320 项（2,078.7 MB）ref21yuv instr/B 11.399 vs exp19 11.326（+0.64%）、cycles/B 5.500 vs 5.331（+3.2%）、MB/s 722.3 vs 754.1（0.957）；编码 instr/B 19.506 vs 19.337（+0.87%）。strat：instr/B 10.851 vs 10.778（+0.68%）、cycles/B 5.493 vs 5.351（+2.7%）、MB/s 编 447.4 vs 440.5（1.010，CI 下界 0.973）、解 742.0 vs 739.2（1.027，CI 下界 0.976）。即 QNC4 共享 420/422 trait 实现相对 exp19 在**指令数上有 +0.6~0.9% 的小幅增加**，在 full 大集上放大为解码 ~3% 周期劣势（点估计 0.957）；hw 计数稳定（极差 0），不是计数漂移。该结果与上轮短筛“I420 ≥0.98”一致方向但更严格：**full 解码点估计确实 <0.98**，如实 FAIL。
3. **YUVA420P vs exp19（strat 解 0.964 FAIL_POINT、编 0.986 FAIL_CI；full 解 1.025 FAIL_CI、编 1.013 PASS）**：ref21yuv 与 exp19 的 instr/B 极接近（strat 编 8.173 vs 8.308、解 4.519 vs 4.486；full 编 10.268 vs 10.440、解 5.778 vs 5.745），差异在 ±1.7% 内；但 cycles/B 与 MB/s 波动使 strat 解码中位数 0.964（CI 0.942–1.029），full 解码 1.025（CI 0.970–1.051）。即 YUVA 对 exp19 的“≥0.98”硬线在静默窗口下**仍不成立**（上轮短筛 0.950/0.958 的担忧被证实部分存在，位于约 0.96–1.03 区间）；不是由错误/字节变化导致（506 项 payload diffs=0，verify 0 失败）。
4. **YUVA full119 vs QOY4（编 1.069 < 1.10，解 1.678 < 1.75）**：strat 为 1.259/1.956，full 降至 1.069/1.678。full 119 项（187.9 MB）ref21yuv instr/B 编 10.268 vs strat 8.173、QOY4 12.954 vs 12.251；解 ref 5.778 vs 4.519、QOY4 10.152 vs 9.504——full 集内容使 QOY 相对更有利（大游戏/alpha 截图）。相对 QOY4 仍为正收益 1.07/1.68，但**未达到预注册的 1.10/1.75**；如实 FAIL。
5. **其它 FAIL_CI（CI 下界不满）**：rgba_strat vs exp19 编（中位 0.990、CI 下界 0.964；QPU 与 exp19 instr/B 完全相同 4.147，中位 MB/s 1867 vs 1856，属亚百分级布局/噪声）、i420_strat vs QOY3 解（1.431，CI 下界 1.346，阈值 1.35 边界）、i420_full320 vs QOY3 编（1.066，CI 下界 1.046 <1.05）。均为边界失败，按预注册规则判 FAIL，不放宽阈值。
6. **422/420 全部通过**：I422/I420 编 1.050（CI 1.011–1.141）、解 1.012（0.964–1.061）；YUVA422P/YUVA420P 编 0.991（0.949–1.002）、解 0.956（0.948–0.980），均 ≥0.85。I422 解码绝对 MB/s 1068 vs I420 1063，YUVA422P 1442 vs YUVA420P 1503；422 无明显退化（之前 verify21 短筛 0.586 的失真未复现）。

## 8. 限制与未决项

- **正式判定为 FAIL**；任何 YUVA vs exp19 <0.98 / RGBA full / I420 full / YUVA full 的失败项均保留，未改实现或阈值。是否接受这些差距、是否调整目标/换阈值、是否针对 full 集优化，需 lead/用户决定（gate22 不自行改代码）。
- 444 为参考记录：`yuvbench` job 顺序执行（无随机交错）、QPU 使用调用方缓冲区（该平面 API 的契约），QOI 参考与 QPU 字节模型不同，不能据此宣称对原生 4:4:4 上游的优势；无硬阈值。
- 422 数据为 RGB 确定性派生（非原生采集），无 QOY 4:2:2 基线；仅 102 项子集（30 类，40.4 M 像素），非全 449 项计时；LZ4 仅参考。
- 轮数：full 套件初测 n=5（+补跑 5 = 10），strat 补跑后 n=12；每轮随机交错但单轮样本量有限，CI 反映轮间变异；bootstrap 为中位数 percentile（不是 BCa），已预注册固定 seed/B/索引。
- WSL2 共享虚拟化环境，无 cpufreq/锁频；测量期间 foreign 进程始终为空、静默判据每 suite/每次运行前后均满足，但宿主侧不可见。WSL `/proc/loadavg` 为 Linux 侧；`perf_event_paranoid=2` 允许用户态计数。
- 首条无效尝试与 136 次非静默中间快照（自身 loadavg 衰减/残余 I/O）全部保留在 `quiet_checks.jsonl`；有效判定仅用前后快照均满足判据的运行。
- 偏差记录（§1.2 静默快照等待、§1.3 补跑轮数截断）是本次执行中唯一两处与冻结脚本/预注册字面执行的修正；两者均在结果文件中显式记录与量化（含未截断敏感性），未改变阈值/成员/统计/seed/轮数规则/静默判据。

## 9. 交付物与复现

- 预注册：`PREREGISTRATION.md`、`PREREGISTRATION.json`；输入审计：`results/inputs_audit.json`、`results/frozen_inputs_sha256.json`；构建/运行脚本：`bench_gate422.c`、`build_gate22.sh`、`audit_inputs.py`、`run_gate22.py`、`analyze_gate22.py`、`analyze_gate22_capped.py`、`check_quiet.sh`。
- 原始样本：`raw_samples/*.csv`（8 套件初始 + 6 套件补跑 + `gate422.csv` + 2 个 444 CSV；`invalid/` 保留失效 attempt）；结果：`results/summary_final.csv/json`、`results/pairs_final.csv/json`、`results/analysis_final.json`（主分析=12/10 轮截断）、`results/analysis_final_uncapped14.json`（14/10 轮敏感性）、`results/gate_status.json`、`results/window*.json`、`results/run_log.jsonl`、`results/quiet_checks.jsonl`、`results/environment.json`、`results/build_info.json`、`results/runner_amendment.json`、`results/rerun_deviation.json`。
- 构建/日志/verify/quiet/sizes 在 ignored `bin/qoi-next-research/build-gate22/`（`build_sha256.txt`、`logs/`、`verify/`、`quiet/`、`sizes/`、`capped_raw/`）。
- 复现命令（WSL，worktree 根）：`bash research/qoi-next/gate22/build_gate22.sh`；`python3 -B research/qoi-next/gate22/audit_inputs.py`；`python3 -B research/qoi-next/gate22/run_gate22.py --stage initial`；`python3 -B research/qoi-next/gate22/run_gate22.py --stage rerun`；`python3 -B research/qoi-next/gate22/analyze_gate22_capped.py`。
- 合规：本目录外仅写入 ignored `bin/qoi-next-research/build-gate22/`；无实现/规范/数据修改；无 git add/commit/stage。

## 10. 结论

**gate22 正式静默验收不通过（FAIL_POINT）。** 全部 36 个 gated 单元中 22 PASS、6 FAIL_POINT、8 FAIL_CI；RGB（strat+full）与 422 子集全部达标；RGBA full、I420 full/strat、YUVA full/strat 存在超线失败。全部样本 hw_ok=1、CPU6 绑定、instr/B 稳定、verify 0 失败、静默窗口前后 loadavg<0.30/CPU6<5%/无外部进程。失败项与两处执行偏差已如实记录；未修改任何实现、规范、数据、阈值或预注册统计规则。**

