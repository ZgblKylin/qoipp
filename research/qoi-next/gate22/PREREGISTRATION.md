# gate22 PREREGISTRATION：QOI Next 第22轮正式独占静默验收（测量前冻结）

- 任务：Timeline tree `tree-f98d717a2e44818d`，共享任务板 `task-119`，agent `gate22`；工作树 `feat-qoi-next`（`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/gate22/` 与 ignored `bin/qoi-next-research/build-gate22/`；未修改任何实现/规范/数据目录；未执行 `git add/commit/stage`；未启动其他重 CPU 任务或并行编译。
- **冻结时间：2026-12-30T18:16:00+08:00（Asia/Shanghai）**，早于任何 gate22 计时结果；冻结时环境 loadavg 0.54/0.40/0.46（刚完成预冻结 raw SHA 审计 I/O，正式窗口开始前将再次检查安静并记录于 results/quiet_checks.jsonl）。机器可读版本见 [PREREGISTRATION.json](PREREGISTRATION.json)；全部输入 SHA 见 results/frozen_inputs_sha256.json 与 results/inputs_audit.json。
- 冻结声明：自本文件落盘起，套件成员、阈值、统计方法、seed、轮数、复跑规则与静默判据均不得修改；仅结果文件与 REPORT 可后写。候选/基线实现与数据在本轮 gate22 中只读冻结。

## 1. 冻结输入与角色

| 角色 | 标签/来源 | SHA-256 |
|---|---|---|
| QP 主核候选（2 头，750 counted） | `c99ref21_core/qoi_unified.h` + `qoi_unified_core.h`，插件 `qpu21` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` / `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` |
| QNC4 扩展核候选（单头） | `c99ref21_yuv/qoi_yuv.h`，插件 `ref21yuv` | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` |
| 上游 QOI C | `third_party/qoi.h`（`qoi_c`） | `34e75142624c233469a08a2b30e5549cce07f03c6b44bb0d4b74f06fcacf12ac` |
| 上轮基线 RGB/RGBA | `exp19_rgb/qoi_plus.h`（`qoi_plus19`） | `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c` |
| 上游 QOY3/QOY4 e2e | `third_party/qoy.h`（`qoy_e2e`，平面↔原生块转换在计时调用内） | `be5bd3225fc4670ed5f3436895cc3793b718024932bfd84fd8f3b8b6e1ebdb53` |
| 上轮基线 YUV | `exp19_yuv/qoi_yuv.h` + `qoi_yuv_api.h`（`exp19yuv`） | `6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200` / `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` |
| LZ4 远期参考 | liblz4 1.11.1 raw block accel=1（`lz4_fast`），仅记录 | — |

- driver / 插件 / 框架源码 SHA 见 [PREREGISTRATION.json](PREREGISTRATION.json) 的 `frozen_inputs_sha256` 与 `binaries_sha256`（含 `perf14/perf_driver.cpp`、`perf14/plugins/*`、`qpu_plugin.c`、`exp19_plugin.c`、`qoi_plus_plugin.c`、`c99ref21_plugin.c`、`yuvbench.c`、`bench_gate422.c`、`run_gate22.py`、`analyze_gate22.py`、`build_gate22.sh`、`audit_inputs.py`、`check_quiet.sh` 与全部编译产物）。
- 预冻结审计（results/inputs_audit.json）：8 个套件 manifest 的 747 个 raw 与 4×102 子集 raw 全部文件存在、大小一致、SHA-256 与 manifest 一致（0 失败）；422 子集 102 项 ID 与 `timing_422_subset_ids.txt` 完全一致、四布局 raw 字节与 `timing_422_subset.json` 完全一致。审计耗时 72.3 s。

## 2. 套件、集合与轮数（预注册）

| 套件 | manifest | 条目 | raw 字节 | 格式 | 候选 | 基线（门槛）| 记录 | n / target_ms / warmup_ms | seed |
|---|---|---:|---:|---|---|---|---|---|---:|
| `rgb_strat` | `rgb_strat.tsv` | 12 | 203,866,488 | rgb24 | `qpu21` | qoi_c, qoi_plus19 | — | 7 / 120 / 30 | 2201 |
| `rgb_full59` | `rgb_full59.tsv` | 59 | 1,161,307,146 | rgb24 | `qpu21` | qoi_c, qoi_plus19 | — | 5 / 1 / 0 | 2202 |
| `rgba_strat` | `rgba_strat.tsv` | 32 | 51,220,004 | rgba32 | `qpu21` | qoi_c, qoi_plus19 | — | 7 / 120 / 30 | 2203 |
| `rgba_full148` | `rgba_full148.tsv` | 148 | 318,129,564 | rgba32 | `qpu21` | qoi_c, qoi_plus19 | — | 5 / 1 / 0 | 2204 |
| `i420_strat` | `i420_strat.tsv` | 25 | 95,595,682 | i420 | `ref21yuv` | qoy_e2e, exp19yuv | lz4_fast | 7 / 120 / 30 | 2205 |
| `i420_full320` | `i420_full320.tsv` | 320 | 2,078,679,780 | i420 | `ref21yuv` | qoy_e2e, exp19yuv | lz4_fast | 5 / 1 / 0 | 2206 |
| `yuva_strat` | `yuva_strat.tsv` | 32 | 52,126,010 | yuva420p | `ref21yuv` | qoy_e2e, exp19yuv | lz4_fast | 7 / 120 / 30 | 2207 |
| `yuva_full119` | `yuva_full119.tsv` | 119 | 187,906,340 | yuva420p | `ref21yuv` | qoy_e2e, exp19yuv | lz4_fast | 5 / 1 / 0 | 2208 |

- 主核 4 套件：rgb_strat、rgb_full59、rgba_strat、rgba_full148（`qpu21` vs `qoi_c` + `qoi_plus19`）。full 套件 `target_ms=1` 完整 pass、`warmup_ms=0`（每 job 恰好 1 个 warmup pass）n=5；strat 套件 `target_ms=120`、`warmup_ms=30` n=7。
- 扩展 420 4 套件：i420_strat、i420_full320、yuva_strat、yuva_full119（`ref21yuv` vs `qoy_e2e` + `exp19yuv`，附 `lz4_fast` 记录，不设 LZ4 门槛）；n 同上。
- 同 suite 内候选与全部基线由同一 driver 调用加载、按固定 seed 每轮随机交错；每轮每 label 每操作一个原始样本；full 套件一轮即一个完整 pass。
- 422 补充（`bench_gate422`，见 §3）：固定 102 项子集（复用 `timing_422_subset_ids.txt` / `subset_manifests`），n=7、target_ms=120、warmup_ms=30、seed=2209、CPU6；16 个 job（4 布局 × {codec 编, codec 解, LZ4 编, LZ4 解}）每轮随机交错。
- 444 补充（`yuvbench time`）：I444（3840×2160×3）与 YUVA444P（2700×1800×4）各 7 轮 × 120 ms、warmup 30 ms、CPU6；仅参考记录，不设阈值（550 MB/s 不作硬阻断）。

## 3. 422 子集与 444 参考（预注册）

- 422 数据：102 项、30 个类别、像素 40,399,915；raw 字节 i420 60,605,445 / i422 80,804,225 / yuva420p 101,005,360 / yuva422p 121,204,140；派生自 RGB/RGBA 的确定性 4:2:2 数据（非原生采集，无 QOY 4:2:2 基线）。
- 422 格式：QNC4 flags `0x01`（I420）、`0x41`（I422）、`0x15`（YUVA420P）、`0x55`（YUVA422P）；codec = `ref21yuv`（public `qoi_next_encode/decode`，每次调用分配输出）；LZ4 = 系统 liblz4 1.11.1 `LZ4_compress_fast(accel=1)` raw block + `LZ4_decompress_safe`（每次调用 malloc）。
- 422 门槛（按轮配对，候选/基线 = 422/420）：I422/I420 编/解 ≥0.85×；YUVA422P/YUVA420P 编/解 ≥0.85×。LZ4 的 422/420 比值仅记录。
- 444 工具：`bin/qoi-next-research/build-gate22/yuvbench`（来自冻结 `c99ref21_core/tests/yuvbench.c`）；QPU 平面 API `qpu_encode_planar444/decode_planar444`（调用方缓冲区，该公共 API 契约）+ 同字节 QOI 参考（每轮分配）；job 顺序执行、非随机交错（局限如实披露），记录 hw 计数。

## 4. 计时协议与静默判定

- 运行环境：WSL2 Linux 6.18.58.1-microsoft-standard-WSL2，x86-64，Intel i9-9900K（16 逻辑 CPU）；gcc/g++ 16.2.1；`perf_event_paranoid=2`；无 cpufreq（WSL 无锁频，记录为 no-cpufreq）。
- **单线程、绑定逻辑 CPU6**（`sched_setaffinity`；每样本记录 `sched_getcpu` 实际 CPU）；`CLOCK_MONOTONIC_RAW`；统一 public 整图 API（每次调用分配输出）；**`gcc -O2 -std=c99` / `g++ -O2 -std=c++14`，无 `-march=native`、无 SIMD 标志**。
- **硬件计数器**：`perf_event_open` 用户态 instructions/cycles（`exclude_kernel=1, exclude_hv=1`），每个计时样本必须 `hw_ok=1`；报告 `instr/B`、`cycles/B` 及每轮相对极差 `(max-min)/median`（>2% 标记不稳定并披露）。
- **静默判据**（`gate22/check_quiet.sh`，基于 `perf14/check_quiet.sh` 并增加 pgrep 外部进程检查）：
  1. `/proc/loadavg` 1 分钟负载 **< 0.30**；
  2. CPU6 1 秒采样 `busy_pct < 5.0`；
  3. 无其他 `perf_driver|bench_gate422|bench_yuv|yuvbench|gcc|cc1` 进程（`pgrep -af`，排除 pgrep 自身）。
- 快照时机：窗口开始/结束、每个 suite/422/444 运行**前后各一次**；每次检查（含重试）完整记录到 `results/quiet_checks.jsonl` 与 `build-gate22/quiet/`。窗口开始前及每个 suite 前最多等待 24 次 × 5 s；若无法达到安静则停止并如实报告 INCOMPLETE——**忙时数据不得当静默验收**。
- 无效运行规则：一次运行仅当 rc=0 且运行前后快照均满足静默判据才有效；前后任一失败则该 attempt 的 raw/verify/sizes 移入 `raw_samples/invalid/` 全程保留，同一 suite 最多重试 3 次；没有有效安静运行的必需 suite 记为 UNMEASURED/INCOMPLETE，不得 PASS。

## 5. 统计方法（预注册）

- **逐轮配对**：`R_i = MB/s(candidate, round i) / MB/s(baseline, round i)`，同 suite、同来源（initial/rerun）、同 round、同 op；`MB/s = total_bytes × 1000 / elapsed_ns`（raw 字节口径，perf_driver 口径）。
- **点估计**：全部 `R_i` 的中位数（`statistics.median`）；**零样本剔除**，所有有效安静样本全部保留。
- **95% CI**：固定 seed `20261230` 的 10,000 次**中位数 percentile bootstrap**：每个比较单元独立初始化 `random.Random(20261230)`，每次有放回抽 n 个下标（`randrange(n)`）取 `R_i`，求中位数；将 10,000 个重采样中位数升序排序，95% CI = `[sorted[249], sorted[9749]]`（nearest-rank 2.5% / 97.5%）；同时报告上界。
- **通过线**（每个 gated 判定单元 = suite × op × 比较；点估计与 CI 下界都须在通过侧）：

| 布局/套件 | 候选 vs 基线 | 编 | 解 |
|---|---|---|---|
| RGB（rgb_strat、rgb_full59） | qpu21 vs qoi_c | >1.05× | >1.05× |
| RGB（同上） | qpu21 vs qoi_plus19 | ≥0.97× | ≥0.97× |
| RGBA（rgba_strat、rgba_full148） | qpu21 vs qoi_c | >1.70× | >1.45× |
| RGBA（同上） | qpu21 vs qoi_plus19 | ≥0.97× | ≥0.97× |
| I420（i420_strat、i420_full320） | ref21yuv vs qoy_e2e | ≥1.05× | ≥1.35× |
| I420（同上） | ref21yuv vs exp19yuv | ≥0.98× | ≥0.98× |
| YUVA420P（yuva_strat、yuva_full119） | ref21yuv vs qoy_e2e | ≥1.10× | ≥1.75× |
| YUVA420P（同上） | ref21yuv vs exp19yuv | ≥0.98× | ≥0.98× |
| 422/420 子集 | I422/I420、YUVA422P/YUVA420P | ≥0.85× | ≥0.85× |
| 444 | 参考记录 | 无阈值 | 无阈值 |
| LZ4 | 仅记录 | 无阈值 | 无阈值 |

- **判定与复跑规则**：点估计在失败侧 → 直接 `FAIL_POINT`（最终 FAIL，不复跑）；点估计在通过侧且 CI 下界在通过侧 → `PASS`；点估计在通过侧但 CI 下界未达通过侧 → `CI_CROSS_RETRY`。仅对触发单元所在 suite 全程同条件补跑 **+5 轮**（新 seed = 原 seed + 1000：strat 7→12、full 5→10、422 7→12），合并全部初始+补跑样本重算配对与 bootstrap；每 suite 至多补跑一次、合并总轮数 ≤12；合并后 CI 下界仍失败 → `FAIL_CI`。补跑期间初始样本全部保留。
- 严格性：`>` 为严格大于（点估计与 CI 下界均严格），`≥` 为非严格；bootstrap 的 seed/B/CI 索引固定不变。
- 总判定：所有 gated 单元 PASS 且 8 套件 + 422 均有有效安静运行、444 参考已记录 → **PASS**；任一 `FAIL_POINT`/`FAIL_CI` → **FAIL**；任何必需 suite/422/444 缺失 → **INCOMPLETE**。看到结果后不修改阈值，不修改实现。
- **已知边界**（预注册时如实记录，非结果）：上轮短筛显示 YUVA420P vs exp19yuv 约 0.95–1.00×、I420 vs exp19yuv 约 0.955–1.09×、RGBA 解码 vs QOI 约 1.39–1.59×，均可能跨线；若正式静默 gate 显示点估计或 CI 失败，将如实判 FAIL 并给出 instr/B、cycles/B 与根因分析，不自行改实现/门槛。

## 6. 冻结后规则与复现命令

- 冻结后禁止修改：套件/条目/类别成员、阈值、统计方法与 seed、轮数、复跑规则、静默判据；禁止事后挑选轮次或删除样本。
- 若冻结头文件/插件/driver/manifest 在计时后发生变化：该次运行标 invalid 并重测；本目录所有源/二进制 SHA 已在冻结时记录。
- 复现命令（WSL，worktree 根）：

```sh
bash research/qoi-next/gate22/build_gate22.sh
python3 -B research/qoi-next/gate22/audit_inputs.py
python3 -B research/qoi-next/gate22/run_gate22.py --stage initial   # 8 suites + 422 + 444 + initial analysis
python3 -B research/qoi-next/gate22/run_gate22.py --stage rerun     # only CI_CROSS_RETRY suites (+5 rounds, seed+1000)
python3 -B research/qoi-next/gate22/analyze_gate22.py final
```

## 7. 交付物

- `PREREGISTRATION.md` / `PREREGISTRATION.json`（冻结时间/哈希/阈值/seed/命令）；
- `raw_samples/*.csv`（全部原始样本，含 `invalid/` 无效尝试与 `__rerun.csv`）；
- `results/`：`environment.json`、`build_info.json`、`inputs_audit.json`、`frozen_inputs_sha256.json`、`quiet_checks.jsonl`、`run_log.jsonl`、`window*.json`、`summary_{initial,final}.{json,csv}`、`pairs_{initial,final}.{json,csv}`、`analysis_{initial,final}.json`、`gate_status{,_initial,_final}.json`；
- `REPORT.md`（安静证据、环境、逐 suite/标签/操作的中位/CI/判定表、失败项与根因、限制）；
- ignored `bin/qoi-next-research/build-gate22/`：编译产物、日志、verify CSV、quiet 原文、sizes CSV。

