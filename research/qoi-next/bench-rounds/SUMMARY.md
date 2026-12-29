# qoi-next 14 轮性能实测总结（SUMMARY）

> 本文件是 `research/qoi-next/bench-rounds/` 的总结入口。跨轮比较数字统一来自 **master-all 同一次 run**（`results/master-all/`）：18 个 label（16 个主实现/变体 + 2 个 upstream）在单次 `run_bench.sh` 调用中完成，`ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229`，flock 串行、CPU6。各组逐轮报告只作为配置、补充变体与分轮背景的索引；不同分组的独立 run 不能拼接成跨轮配对。
>
> 各轮码流格式/语法/约束不同，且早期 C++/原型实现与 R9–R14 标量 C99 参考属于不同实现类别。跨轮倍率只表示同布局同操作的实现吞吐成本，不是同一码流、同一语法能力下的等价压缩率或纯算法回退。

## 1. 模板与固定数据集

### 1.1 模板

- 位置：`research/qoi-next/bench-rounds/template/`；入口说明见 [README.md](README.md)。
- `bench_plugin.h` 定义统一插件 C ABI（`qnb_mask`/`qnb_name`/`qnb_info`/`qnb_encode`/`qnb_decode`/`qnb_free`）；布局编号 `0=rgb24, 1=rgba32, 2=i420, 3=yuva420p`，mask 低 4 位为 encode、高 4 位为 decode，driver 要求对称。
- `driver.cpp`：C++14、单线程；每个 job 先 warmup，再按 `mt19937_64(seed)` 做 Fisher–Yates 随机交错；每个 sample 至少累计到 `TARGET_MS`；计时使用 `CLOCK_MONOTONIC_RAW`；可选的硬件计数通过 `perf_event_open` 读取线程级 instructions/cycles（`exclude_kernel=1`、`exclude_hv=1`）。
- `run_bench.sh`：先跑 `check_manifest.py`（在锁外）；随后在仓库根获取 `bin/qoi-next-research/build-bench-rounds/bench.lock` 的 `flock -x` 排他锁，用 `taskset -c 6` 启动 driver，并记入 `run_before.txt`/`run_after.txt`。
- `run_bench.sh` 的标准环境变量：`ROUNDS`、`TARGET_MS`、`WARMUP_MS`、`SEED`；本总结的 master-all 固定为 `7 / 120 / 150 / 20261229`。
- 编译口径：gcc/g++ `-O2`，各轮按其实现要求使用 C99/C++14/C++17/C++20；master-all 的主实现插件均未使用 `-march=native` 或额外 ISA 编译开关。
- 上游基线：`upstream_qoi`（`third_party/qoi.h`，RGB24/RGBA32）与 `upstream_qoy`（`third_party/qoy.h`，I420/YUVA420P；采用布局端到端口径，planar↔QOY 原生 2×2 块转换与临时 malloc/free 计入计时调用）。
- 统计：`analyze.py` 校验 verify/stream_sizes/raw_samples 的一致性；median MB/s 取 7 个 round 样本中位数；相对 upstream 为同一 run 内按 round 配对的 `plugin/upstream` 比值中位数；95% CI 为对配对比值做 2000 次有放回重采样（固定 seed 20261229）的 percentile bootstrap；bpp = stream_bytes×8/该布局总像素数；instr/B、cycles/B 仅取 `hw_ok=1` 的样本后取中位数。

### 1.2 固定数据集（29 项，raw 合计 64,503,286 B）

| 布局 | manifest | items | raw bytes |
|---|---|---:|---:|
| RGB24 | `manifests/rgb_main.tsv` | 7 | 25,176,552 |
| RGBA32 | `manifests/rgba_main.tsv` | 7 | 10,335,248 |
| I420 | `manifests/i420_main.tsv` | 8 | 17,011,956 |
| YUVA420P | `manifests/yuva_main.tsv` | 7 | 11,979,530 |
| **合计** | | **29** | **64,503,286** |

- raw 文件位于 ignored 的 `bin/qoi-next-research/data/` 与 `bin/qoi-next-research/build-*`；`check_manifest.py` 在计时前校验存在性、字节数、宽高计算值与 SHA-256。
- 固定计数的布局项数在 `analyze.py` 中再次强制为 7/7/8/7、总数 29；本 master-all 的实测覆盖与之一致。

## 2. 逐轮报告索引

| 轮次 | 主实现 | 逐轮报告 | 分组结果目录 | 分组合并报告 |
|---:|---|---|---|---|
| 1 | `r01_proto` | [round01.md](reports/round01.md)、[round01-notes.md](reports/round01-notes.md) | `results/rounds01-02/` | [rounds01-02.md](reports/rounds01-02.md) |
| 2 | `r02_tiers_full` | [round02.md](reports/round02.md)、[round02-notes.md](reports/round02-notes.md) | `results/rounds01-02/` | [rounds01-02.md](reports/rounds01-02.md) |
| 3 | `r03_lean_tiers` | [round03.md](reports/round03.md)、[round03-notes.md](reports/round03-notes.md) | `results/rounds03-04/` | [rounds03-04.md](reports/rounds03-04.md) |
| 4 | `r04_lean_hot` | [round04.md](reports/round04.md)、[round04-notes.md](reports/round04-notes.md) | `results/rounds03-04/` | [rounds03-04.md](reports/rounds03-04.md) |
| 5 | `r05_alpha` | [round05.md](reports/round05.md)、[round05-notes.md](reports/round05-notes.md) | `results/rounds05-06/` | [rounds05-06.md](reports/rounds05-06.md) |
| 6 | `r06_integrate_alpha` | [round06.md](reports/round06.md)、[round06-notes.md](reports/round06-notes.md) | `results/rounds05-06/` | [rounds05-06.md](reports/rounds05-06.md) |
| 7 | `r07_w8`（变体 `r07_gw8`） | [round07.md](reports/round07.md)、[round07-notes.md](reports/round07-notes.md) | `results/rounds07-08/` | [rounds07-08.md](reports/rounds07-08.md) |
| 8 | `r08_rgb8` / `r08_yuv8` | [round08.md](reports/round08.md)、[round08-notes.md](reports/round08-notes.md) | `results/rounds07-08/` | [rounds07-08.md](reports/rounds07-08.md) |
| 9 | `r09_c99ref` | [round09.md](reports/round09.md)、[round09-notes.md](reports/round09-notes.md) | `results/rounds09-10/` | [rounds09-10.md](reports/rounds09-10.md) |
| 10 | `r10_c99ref10` | [round10.md](reports/round10.md)、[round10-notes.md](reports/round10-notes.md) | `results/rounds09-10/` | [rounds09-10.md](reports/rounds09-10.md) |
| 11 | `r11_c99ref11` | [round11.md](reports/round11.md)、[round11-notes.md](reports/round11-notes.md) | `results/rounds11-12/` | [rounds11-12.md](reports/rounds11-12.md) |
| 12 | `r12_c99ref12` | [round12.md](reports/round12.md)、[round12-notes.md](reports/round12-notes.md) | `results/rounds11-12/` | [rounds11-12.md](reports/rounds11-12.md) |
| 13 | `r13_copy799` | [round13.md](reports/round13.md)、[round13-notes.md](reports/round13-notes.md) | `results/rounds13-14/` | [rounds13-14.md](reports/rounds13-14.md) |
| 14 | `r14_c99ref14` | [round14.md](reports/round14.md)、[round14-notes.md](reports/round14-notes.md) | `results/rounds13-14/` | [rounds13-14.md](reports/rounds13-14.md) |
| **全部 14 轮同 run** | 16 主实现/变体 + 2 upstream | [master-all.md](reports/master-all.md)、[master-all-deltas.md](reports/master-all-deltas.md)、[master-all-notes.md](reports/master-all-notes.md) | `results/master-all/` | 本文件 [SUMMARY.md](SUMMARY.md) |

- 分组合并报告另有 notes 版：`rounds01-02-notes.md`、`rounds03-04-notes.md`、`rounds05-06-notes.md`、`rounds07-08-notes.md`、`rounds09-10-notes.md`、`rounds11-12-notes.md`、`rounds13-14-notes.md`（均在 `reports/`）。
- 各轮实现盘点见 [notes/round-implementations.md](notes/round-implementations.md)。
- 分组报告由各组自己的 run 生成（参数见各组脚本/报告，通常不是同一次 run）；本文件跨轮结论一律以 master-all 为准，分组报告用于查看同轮补充变体（例如 SIMD unpack 变体、其它策略）及其配置。

## 3. master-all 同 run 口径与自查

- 运行环境：Intel Core i9-9900K（16 threads），Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；`run_before` 2026-12-28T18:42:33Z（本地 2026-12-29 02:42:33 +08:00），`run_after` 2026-12-28T18:45:09Z；loadavg 0.22/0.98/0.97 → 0.95/1.00/0.99；driver `g++ 16.2.1` 构建。
- 覆盖：18 labels（`upstream_qoi`、`upstream_qoy` + 16 个主实现/变体）；52 个 plugin×layout 组合 × 2 op = 104 jobs × 7 rounds = **728** 条 `raw_samples.csv`。
- 校验：`verify.csv` 380 行全部 `status=ok` 且 `encode_ok=decode_ok=roundtrip_ok=1`；`stream_sizes.csv` 380 行；29 items、raw 64,503,286 B；`hw_ok=1` 728/728；`cpu=6` 728/728；`seed=20261229` 728/728；`target_ms=120` 728/728；每个 `(plugin,layout,op)` 覆盖 round 0..6。
- 自查脚本 [adapters/master/check_master.py](adapters/master/check_master.py) 输出 `results/master-all/selfcheck.txt`，`errors=0`。
- 事实证据：`results/master-all/driver.log` 仅一条 `measurement done: rows=728 jobs=104 rounds=7 target_ms=120 warmup_ms=150 seed=20261229 cpu=6 hw_ok_samples=728`；`run_before.txt`/`run_after.txt` 指向同一 out_dir。
- 产物：`results/master-all/` 下 `verify.csv`、`stream_sizes.csv`、`raw_samples.csv`、`env.txt`、`driver.log`、`run_before.txt`、`run_after.txt`、`summary.json`、`summary.csv`、`pairwise_rounds.csv`、`round_primary_table.csv`、`selfcheck.txt`。

## 4. 主轨迹同 run 对比结论

以下全部比值按 `A/B` 定义（>1 表示 A 更快），来自 `pairwise_rounds.csv` 的同 run 逐 round 配对；95% CI 为 seed 20261229、2000 次重采样的 paired bootstrap。`A 更快/B 更快` 指 7 轮中严格更快轮数。

### 4.1 关键结论

- **R1→R2**：`r02_tiers_full / r01_proto` 的共同 RGB24/I420 × enc/dec 4 个单元格为 **3.278–7.648×**，R2 全部 7/7 更快，且 CI 均明显高于 1。
- **R2→R3**：`r03_lean_tiers / r02_tiers_full` 的 4 个单元格为 **1.414–1.705×**，R3 全部 7/7 更快。
- **R3→R4**：`r04_lean_hot / r03_lean_tiers` 混合为 **0.966–1.214×**；显著项为 RGB encode 1.038×（CI [1.004, 1.117]）与 I420 decode 1.214×（CI [1.111, 1.409]）；I420 encode 0.966×、RGB decode 0.992× 的 CI 均包含 1。
- **R4→R5**：`r05_alpha / r04_lean_hot` 共同 RGB24/I420 为 **0.955–1.029×**；其中 RGB encode 0.956×（CI [0.845, 0.999]）刚好触及显著下降，其余 CI 均包含 1。
- **R5→R6**：`r06_integrate_alpha / r05_alpha` 的 8 个单元格为 **0.922–1.121×**；显著项为 RGB decode 1.121×（CI [1.068, 1.159]）与 RGBA decode 0.936×（CI [0.859, 0.998]），其余 CI 包含 1。
- **R6→R7（幅度最大的阶段）**：`r07_w8 / r06_integrate_alpha` 在 RGB24/I420 上为 **0.10–0.16×**（encode 0.101–0.105×，decode 0.145–0.152×）；GW8 变体（`r07_gw8 / r06`）同为 **0.10–0.16×**（encode 0.101–0.114×，decode 0.157–0.159×）。全部 8 个单元格均为 R6 7/7 更快、CI 上界 < 1，是本主轨迹相邻对比中的最大跌幅，发生在**第 7 轮（R6→R7）**。
- **R7→R8**：`r08_yuv8 / r07_w8` 的 I420 **encode 0.418×（CI [0.379, 0.494]）、decode 0.748×（CI [0.688, 0.831]）**，均 7/7 为 R7 更快；`r08_rgb8 / r07_w8` 的 RGB decode 1.366×（CI [1.312, 1.470]，7/7 R8 更快）有提升，RGB encode 0.885×（CI [0.817, 1.154]，2/7 vs 5/7）不显著。
- **R8→R9**：`r09_c99ref / r08_rgb8` 的 RGB **encode 0.863×（CI [0.755, 0.938]）、decode 0.683×（CI [0.594, 0.738]）**；`r09_c99ref / r08_yuv8` 的 I420 decode 0.643×（CI [0.570, 0.673]），encode 1.018×（CI [0.989, 1.075]）基本持平。
- **主轨迹整体**：80 个轨迹相邻单元格（含 GW8 的 4 个）中，ratio_median < 1 共 43 项，95% CI 上界 < 1 的显著回退 23 项；其余 37 项中既有提升（如 R1→R2、R2→R3、R8 RGB decode），也有 CI 含 1 的不确定项。逐项完整数据见 `results/master-all/pairwise_rounds.csv` 与 [master-all-deltas.md](reports/master-all-deltas.md)。

### 4.2 R6→R7、R7→R8、R8→R9 同 run 配对明细

| A | B | 布局 | op | A median MB/s | B median MB/s | A/B | 95% CI | A 更快 | B 更快 |
|---|---|---|---|---:|---:|---:|---|---:|---:|
| r07_w8 | r06_integrate_alpha | RGB24 | encode | 145.71 | 1343.28 | 0.105 | [0.101, 0.110] | 0/7 | 7/7 |
| r07_w8 | r06_integrate_alpha | RGB24 | decode | 150.26 | 1032.32 | 0.145 | [0.136, 0.157] | 0/7 | 7/7 |
| r07_w8 | r06_integrate_alpha | I420 | encode | 140.89 | 1396.27 | 0.101 | [0.093, 0.105] | 0/7 | 7/7 |
| r07_w8 | r06_integrate_alpha | I420 | decode | 139.35 | 871.56 | 0.152 | [0.146, 0.169] | 0/7 | 7/7 |
| r07_gw8 | r06_integrate_alpha | RGB24 | encode | 150.03 | 1343.28 | 0.114 | [0.111, 0.121] | 0/7 | 7/7 |
| r07_gw8 | r06_integrate_alpha | RGB24 | decode | 158.38 | 1032.32 | 0.159 | [0.146, 0.167] | 0/7 | 7/7 |
| r07_gw8 | r06_integrate_alpha | I420 | encode | 138.39 | 1396.27 | 0.101 | [0.095, 0.106] | 0/7 | 7/7 |
| r07_gw8 | r06_integrate_alpha | I420 | decode | 139.57 | 871.56 | 0.157 | [0.154, 0.172] | 0/7 | 7/7 |
| r08_rgb8 | r07_w8 | RGB24 | encode | 128.92 | 145.71 | 0.885 | [0.817, 1.154] | 2/7 | 5/7 |
| r08_rgb8 | r07_w8 | RGB24 | decode | 205.86 | 150.26 | 1.366 | [1.312, 1.470] | 7/7 | 0/7 |
| r08_yuv8 | r07_w8 | I420 | encode | 59.56 | 140.89 | 0.418 | [0.379, 0.494] | 0/7 | 7/7 |
| r08_yuv8 | r07_w8 | I420 | decode | 107.56 | 139.35 | 0.748 | [0.688, 0.831] | 0/7 | 7/7 |
| r09_c99ref | r08_rgb8 | RGB24 | encode | 111.20 | 128.92 | 0.863 | [0.755, 0.938] | 0/7 | 7/7 |
| r09_c99ref | r08_rgb8 | RGB24 | decode | 142.38 | 205.86 | 0.683 | [0.594, 0.738] | 0/7 | 7/7 |
| r09_c99ref | r08_yuv8 | I420 | encode | 61.18 | 59.56 | 1.018 | [0.989, 1.075] | 4/7 | 3/7 |
| r09_c99ref | r08_yuv8 | I420 | decode | 64.57 | 107.56 | 0.643 | [0.570, 0.673] | 0/7 | 7/7 |

说明：`r07_gw8` 的 `green_transform=true` 只作用于 RGB24；I420 路径与 W8 相同（同为 `green_transform=false`），两者 I420 数值差按同路径 run 内波动理解。

### 4.3 主实现相对 upstream 的倍率矩阵（同一 run）

下表为 `summary.csv` 的 `ratio_median`（插件/upstream，>1 更快）；`—` 表示该插件不支持该布局（按真实 mask 未测试）。完整 CI、更快轮数、instr/B、cycles/B 见 [master-all.md](reports/master-all.md)。

| label | RGB24 enc | RGB24 dec | RGBA32 enc | RGBA32 dec | I420 enc | I420 dec | YUVA420P enc | YUVA420P dec |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| r01_proto | 0.315× | 0.270× | 0.128× | 0.109× | 0.256× | 0.368× | 0.186× | 0.277× |
| r02_tiers_full | 1.865× | 1.054× | — | — | 1.960× | 1.200× | — | — |
| r03_lean_tiers | 2.994× | 1.489× | — | — | 3.355× | 1.621× | — | — |
| r04_lean_hot | 3.055× | 1.478× | — | — | 3.436× | 1.913× | — | — |
| r05_alpha | 2.960× | 1.506× | 3.562× | 1.989× | 3.434× | 1.976× | 4.449× | 3.888× |
| r06_integrate_alpha | 3.127× | 1.647× | 3.231× | 1.888× | 3.135× | 1.764× | 4.673× | 3.939× |
| r07_w8 | 0.334× | 0.239× | — | — | 0.345× | 0.270× | — | — |
| r07_gw8 | 0.358× | 0.255× | — | — | 0.311× | 0.276× | — | — |
| r08_rgb8 | 0.298× | 0.332× | — | — | — | — | — | — |
| r08_yuv8 | — | — | — | — | 0.137× | 0.202× | — | — |
| r09_c99ref | 0.256× | 0.220× | 0.267× | 0.298× | 0.143× | 0.138× | 0.329× | 0.473× |
| r10_c99ref10 | 0.219× | 0.213× | 0.252× | 0.228× | 0.134× | 0.115× | 0.407× | 0.535× |
| r11_c99ref11 | 0.224× | 0.199× | 0.278× | 0.294× | 0.107× | 0.119× | 0.336× | 0.646× |
| r12_c99ref12 | 0.214× | 0.207× | 0.276× | 0.283× | 0.135× | 0.139× | 0.343× | 0.684× |
| r13_copy799 | 0.224× | 0.203× | 0.283× | 0.272× | 0.131× | 0.121× | 0.331× | 0.633× |
| r14_c99ref14 | 0.219× | 0.218× | 0.286× | 0.303× | 0.134× | 0.184× | 0.340× | 0.877× |
| upstream_qoi | 1.000× | 1.000× | 1.000× | 1.000× | — | — | — | — |
| upstream_qoy | — | — | — | — | 1.000× | 1.000× | 1.000× | 1.000× |

- R3–R6 的 RGB24/I420（以及 R5/R6 的 RGBA32/YUVA420P）相对 upstream 均高于 1×，约 **1.48–4.67×**（R2 RGB decode 1.054× 的 CI [0.973, 1.062] 含 1，其余 R2 项 >1）；R5/R6 的 RGBA32/YUVA420P 为 **1.89–4.67×**。
- R7、R8 及 R9–R14 在各自支持的布局/op 上相对 upstream 均低于 1×，约 **0.10–0.88×**；R14 最高的是 YUVA420P decode 0.877×（CI [0.872, 0.924]），仍未追平 upstream。

### 4.4 bpp（压缩率）与速度：第 7 轮起改善，但速度骤降

下表为每个 label×布局的 `bpp = stream_bytes×8/该布局总像素数`（同 `summary.csv`；未支持布局为 `—`）。

| label | RGB24 | RGBA32 | I420 | YUVA420P |
|---|---:|---:|---:|---:|
| r01_proto | 9.6783 | 5.8053 | 4.8306 | 2.4575 |
| r02_tiers_full | 8.2876 | — | 4.2011 | — |
| r03_lean_tiers | 9.2899 | — | 4.6935 | — |
| r04_lean_hot | 9.2899 | — | 4.6935 | — |
| r05_alpha | 9.2899 | 7.0727 | 4.6935 | 2.7321 |
| r06_integrate_alpha | 9.2899 | 7.0727 | 4.6935 | 2.7321 |
| r07_w8 | 7.0360 | — | 3.5613 | — |
| r07_gw8 | 6.4133 | — | 3.5613 | — |
| r08_rgb8 | 5.3734 | — | — | — |
| r08_yuv8 | — | — | 2.7532 | — |
| r09_c99ref | 5.3734 | 1.2797 | 2.6828 | 0.8065 |
| r10_c99ref10 | 5.3733 | 1.2456 | 2.6827 | 0.6431 |
| r11_c99ref11 | 5.3733 | 1.0194 | 2.6827 | 0.6129 |
| r12_c99ref12 | 5.3733 | 1.0194 | 2.6827 | 0.6129 |
| r13_copy799 | 5.3733 | 1.0068 | 2.6827 | 0.6129 |
| r14_c99ref14 | 5.3733 | 1.0068 | 2.6827 | 0.6129 |
| upstream_qoi | 6.1396 | 1.5960 | — | — |
| upstream_qoy | — | — | 3.2986 | 0.6952 |

- **早期轮次 bpp 更大**：R2–R6 的 RGB24 bpp 为 8.29–9.29、I420 为 4.20–4.69、RGBA32 为 7.07、YUVA420P 为 2.73（R1 的各布局另有差异）；**第 7 轮起压缩率明显改善**：R7 W8/GW8 RGB bpp 7.04/6.41、I420 3.56；R8 rgb8 5.37、yuv8 2.75；R9 起 RGB/I420 为 5.37/2.68，RGBA32 1.28→1.01、YUVA420P 0.81→0.61。
- **改善伴随速度骤降**：R6→R7 在 RGB/I420 上速度降至 0.10–0.16×；R7→R8 I420 encode 0.418×、decode 0.748×；R8→R9 RGB encode 0.863×/decode 0.683×。因此 R7 起的高压缩率不能被当作早期格式的“免费优化”，也不能把不同格式的 bpp 与 MB/s 简单合并成单一效率排序。

## 5. C99 谱系 r09→r14

`r09_c99ref` 是 legacy QNRG/QNA9/QNY9 的 C99 四布局实现；`r10_c99ref10` 起为 QNC2，R10 的 RGBA/I420/YUVA layoutflags 为 0x04/0x01/0x0D，R11 起为 0x24/0x01/0x15（YUVA 均使用 ROW_RUN）。`r13_copy799` 仅对 RGBA32 增加短 RUN→COPY_UP 编码策略，解码器逻辑不变；`r14_c99ref14` 在四布局上与 R13 同 flags，并包含 copy799 E（源码另支持八布局，但本 ABI/数据集只测四布局）。

### 5.1 显著回退项（95% CI 上界 < 1.000，共 8 项）

| A | B | 布局 | op | A/B | 95% CI | A 更快 | B 更快 | A median MB/s | B median MB/s |
|---|---|---|---|---:|---|---:|---:|---:|---:|
| r10_c99ref10 | r09_c99ref | RGB24 | encode | **0.855** | [0.771, 0.865] | 0/7 | 7/7 | 95.17 | 111.20 |
| r10_c99ref10 | r09_c99ref | RGBA32 | decode | **0.812** | [0.690, 0.940] | 0/7 | 7/7 | 431.92 | 570.02 |
| r10_c99ref10 | r09_c99ref | I420 | decode | **0.877** | [0.807, 0.942] | 0/7 | 7/7 | 58.49 | 64.57 |
| r11_c99ref11 | r10_c99ref10 | I420 | encode | **0.794** | [0.731, 0.841] | 0/7 | 7/7 | 44.28 | 57.38 |
| r11_c99ref11 | r10_c99ref10 | YUVA420P | encode | **0.786** | [0.740, 0.866] | 0/7 | 7/7 | 242.19 | 312.29 |
| r12_c99ref12 | r11_c99ref11 | RGB24 | encode | **0.957** | [0.874, 0.995] | 1/7 | 6/7 | 95.40 | 97.08 |
| r13_copy799 | r12_c99ref12 | I420 | decode | **0.894** | [0.827, 0.971] | 0/7 | 7/7 | 62.46 | 68.37 |
| r13_copy799 | r12_c99ref12 | YUVA420P | decode | **0.876** | [0.827, 0.961] | 0/7 | 7/7 | 530.60 | 589.58 |

- 以上均为本次 run 实测的同布局同 op 配对中位倍率（A/B）及 paired bootstrap 95% CI；注意 R10→R11 同时发生 RGBA/YUVA 的 flags 语法变化，不能当作同码流纯实现回退。
- **R13 的 I420/YUVA decode 下降需要特别标注**：按源码盘点，R13 只改 RGBA32 的编码策略，I420/YUVA 解码器未改；但本次 run 观测到 0.894×/0.876× 且 0/7 轮更快、CI 上界 < 1。这属于**代码布局/编译产物或 run 环境层面的疑点**，不能直接归因于 R13 的预期算法改动；同一现象也提示跨轮比较对代码布局敏感，后续应重复 run 或做二进制级定位再下因果结论。

### 5.2 r14 decode 提升（相对 r13 1.11–1.51×；相对 r12 1.08–1.30×）

| A | B | 布局 | op | A/B | 95% CI | A 更快 | B 更快 | A median MB/s | B median MB/s |
|---|---|---|---|---:|---|---:|---:|---:|---:|
| r14_c99ref14 | r13_copy799 | RGBA32 | decode | 1.111 | [1.039, 1.135] | 6/7 | 1/7 | 573.26 | 516.19 |
| r14_c99ref14 | r13_copy799 | I420 | decode | 1.510 | [1.319, 1.548] | 7/7 | 0/7 | 90.89 | 62.46 |
| r14_c99ref14 | r13_copy799 | YUVA420P | decode | 1.425 | [1.374, 1.515] | 7/7 | 0/7 | 768.78 | 530.60 |
| r14_c99ref14 | r12_c99ref12 | RGBA32 | decode | 1.078 | [1.029, 1.320] | 6/7 | 1/7 | 573.26 | 543.48 |
| r14_c99ref14 | r12_c99ref12 | I420 | decode | 1.281 | [1.184, 1.417] | 7/7 | 0/7 | 90.89 | 68.37 |
| r14_c99ref14 | r12_c99ref12 | YUVA420P | decode | 1.297 | [1.221, 1.352] | 7/7 | 0/7 | 768.78 | 589.58 |

- R14 相对 R13 的编码项均不显著：RGB24 encode 0.976× CI [0.943, 1.021]、RGBA32 encode 0.984× [0.972, 1.004]、I420 encode 0.959× [0.857, 1.048]、YUVA420P encode 0.927× [0.897, 1.025]；RGB24 decode 1.048× [0.951, 1.128] 也不显著。
- 因此 R14 的明确收益集中在 **RGBA32/I420/YUVA420P 解码**（对 R13 为 1.11–1.51×；对 R12 为 1.08–1.30×），编码端没有显著提升。

### 5.3 其余显著提升与不显著项

- **R10/R9（容器/语法切换）**：除上述 RGB encode、RGBA decode、I420 decode 回退外，YUVA420P encode 1.249× [1.105, 1.411]（7/7）、decode 1.087× [1.050, 1.273]（6/7）显著提升；RGBA encode 1.012× [0.830, 1.101]、RGB decode 0.938× [0.864, 1.263]、I420 encode 0.953× [0.903, 1.032] 均不显著。
- **R11/R10**：除 I420/YUVA encode 显著回退外，RGBA encode 1.070× [1.025, 1.120]（6/7）、RGBA decode 1.208× [1.128, 1.370]（7/7）、I420 decode 1.040× [1.001, 1.109]（6/7）、YUVA decode 1.137× [1.110, 1.179]（7/7）显著提升；RGB encode 1.053× [0.978, 1.096]、RGB decode 0.975× [0.796, 1.084] 不显著。
- **R12/R11**：除 RGB encode 显著回退外，RGB decode 1.081× [1.015, 1.163]（6/7）、I420 encode 1.264× [1.153, 1.338]（7/7）、I420 decode 1.142× [1.071, 1.163]（7/7）、YUVA decode 1.071× [1.039, 1.167]（6/7）显著提升；RGBA encode 1.069× [0.986, 1.093]、RGBA decode 0.945× [0.734, 1.161]、YUVA encode 1.082× [0.994, 1.114] 不显著。
- **R13/R12**：仅 I420/YUVA decode 两项显著低于 1（见 5.1）；RGB encode 1.031× [0.961, 1.058]、RGB decode 0.990× [0.932, 1.043]、RGBA encode 1.007× [0.975, 1.018]、RGBA decode 0.950× [0.847, 1.188]、I420 encode 1.030× [0.968, 1.034]、YUVA encode 0.968× [0.920, 1.049] 均不显著。
- **R14/R13、R14/R12**：除 5.2 的 decode 提升外，编码项和 R14/R13 RGB decode 均不显著（见 5.2 底部）。
- 汇总：C99 谱系 48 个配对单元格中 ratio_median < 1 共 22 项，其中 8 项 CI 上界 < 1（显著回退），其余 14 项 CI 包含 1.000，按本次 7 轮 run 不判为显著；完整 48 项（含 r14/r12 跨步）见 [master-all-deltas.md](reports/master-all-deltas.md) 与 `pairwise_rounds.csv`。

### 5.4 C99 谱系结论

- r09→r14 **不是单调提升**：R10 相对 R9 有 RGB encode、RGBA/I420 decode 显著回退；R11 相对 R10 有 I420/YUVA encode 显著回退；R12 相对 R11 有 RGB encode 小幅显著回退；R13 相对 R12 的 I420/YUVA decode 显著低于 1（源码未改，按代码布局/环境疑点处理）；R14 的 decode 在 RGBA32/I420/YUVA420P 上显著提升 1.11–1.51×。
- 全程四布局相对 upstream 仍低于 1×（约 0.11–0.88×，R14 YUVA decode 最高 0.877×），但码流 bpp 显著低于早期轮次（如 RGBA32 1.01 vs R6 7.07；YUVA420P 0.61 vs R6 2.73；RGB24 5.37 vs R6 9.29；I420 2.68 vs R6 4.69）。这再次说明不能用早期格式的 MB/s 或 bpp 直接与 C99/QNC2 做“等价”回退判断。

## 6. 数据口径与噪声限制

- **同 run 配对**：跨轮数字全部取自 `results/master-all/raw_samples.csv`；`ROUNDS=7`、每 round 随机交错，A/B 为同一 round 内 mbps 比值；bootstrap seed 20261229、2000 次重采样、percentile 95% CI。
- **样本少**：7 个 round 的 CI 只反映本次 run 内 round 抽样波动；不能覆盖跨 run 频率、温度、后台负载、内核调度与代码布局差异；显著/不显著的二分只针对本次 run 的 95% CI，不等于因果显著性。
- **格式语义不同**：R1–R8 各自实验格式/头/CRC，R9 legacy QNRG/QNA9/QNY9，R10+ QNC2 且 R11 起 flags 改变；同一轮次间不能互相解码。跨轮只能比较同布局同操作的实现吞吐成本，不能混为同一码流的压缩率或纯算法收益。
- **实现类别不同**：早期轮次为 C++/C 原型与实验实现（x86-64 SSE2 基线编译；R2–R6 主 label 解码用 `UNPACK_SCALAR`，R3/R4 的 SIMD unpack 补充变体不在 master-all；R7/R8 为标量 C++），R9–R14 为标量 C99 参考（legacy/QNC2）。**SIMD 原型族与标量 C99 参考不是同一实现类别的等价回退**；R4 hot-loop 的 SIMD 收益也不能由主 label 的 scalar decode 代表。
- **bpp 不可直接等同压缩率**：bpp 是该轮格式在固定数据集上的码流字节/像素汇总，受格式语法、flags、容器开销和 item 像素构成影响；早期轮次 bpp 更大（压缩率更低），R7 起压缩率改善的同时速度骤降，不能把两者合并成单一效率排序。
- **未测项/边界**：master-all 只测各插件真实 mask 支持的布局（R2–R4/R7 无 RGBA/YUVA，R8 分插件）；R1 要求 I420/YUVA 偶宽高（数据集均满足）；R14 的新增 I422/I444 等不在固定数据集/ABI 内；`upstream_qoy` 为布局端到端口径；`cycles/B` 未按 `time_enabled`/`time_running` 缩放，只作近似参考。
- **无因果归因**：尤其 R13 I420/YUVA decoder 源码未变却测得显著下降，建议用重复 run / 代码布局检查验证，不应写成 R13 解码算法回退；本总结只报告该 run 的实测观测。

## 7. 交付物索引

- 结果与机器可读表：`results/master-all/{verify.csv,stream_sizes.csv,raw_samples.csv,env.txt,driver.log,run_before.txt,run_after.txt,summary.json,summary.csv,pairwise_rounds.csv,round_primary_table.csv,selfcheck.txt}`
- 报告：[master-all.md](reports/master-all.md)（analyze.py 生成，含相对 upstream 完整表与备注）、[master-all-deltas.md](reports/master-all-deltas.md)（同 run 配对跨轮表与自动摘要）、[master-all-notes.md](reports/master-all-notes.md)（逐 label 源文件/配置/SIMD/布局支持/限制）
- 脚本：`adapters/master/pairwise_rounds.py`、`adapters/master/round_primary_table.py`、`adapters/master/check_master.py`
- 模板与固定数据集：[README.md](README.md)、[template/](template/)、[manifests/](manifests/)、[notes/round-implementations.md](notes/round-implementations.md)
