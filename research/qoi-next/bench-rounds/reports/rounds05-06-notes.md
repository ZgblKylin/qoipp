### 本组（g3）第 5–6 轮 label、配置与编译口径

- **label↔轮次**：第 5 轮主实现 `r05_alpha`（四布局）、可选 `r05_geom`（RGB24/I420，任意几何 SIMD）；第 6 轮主实现 `r06_intalpha`（四布局，canonical 头）、可选 `r06_core`（RGB24/I420，-mavx2 ISA 变体）；上游固定基线 `upstream_qoi`（RGB24/RGBA32）与 `upstream_qoy`（I420/YUVA420P，布局端到端）。同一 run 共 6 个插件/32 jobs/160 samples。
- **源文件**：`research/qoi-next/alpha/qn_alpha_encode.hpp` + `qn_alpha_decode.hpp`；`research/qoi-next/geometry/qn_geom_encode.hpp` + `qn_geom_decode.hpp`；`research/qoi-next/integrate-alpha/qn_int_encode.hpp` + `qn_int_decode.hpp`（内含 `../integrate-core/qn_canonical.hpp`）；`research/qoi-next/integrate-core/qn_core_encode.hpp` + `qn_core_decode.hpp`。适配器：`research/qoi-next/bench-rounds/adapters/round05/{r05_alpha.cpp,r05_geom.cpp,build.sh}`、`adapters/round06/{r06_intalpha.cpp,r06_core.cpp,build.sh}`；产物：ignored `bin/qoi-next-research/build-bench-rounds/groups/g3/plugins/*.so`。
- **主配置（两轮统一主推 `{2,4,5}`）**：`r05_alpha` 用 `POLICY_2_4_5=2`（QNXT 实验 flags 中 mask `0x0D`）、`unpack=UNPACK_SCALAR`；`r06_intalpha` 用 `tier_mask=0x0D`（canonical flags `0x8000000D`）、`unpack=UNPACK_SCALAR`；均无字典、LEFT、16 样本块、32 B 头。可选：`r05_geom`/`r06_core` 同为 `{2,4,5}`（policy 2 / mask 0x0D）、`unpack=SCALAR`。
- **支持布局/mask**：`r05_alpha`、`r06_intalpha` 为 RGB24/RGBA32/I420/YUVA420P，mask=`0xFF`；`r05_geom`、`r06_core` 为 RGB24/I420，mask=`0x55`（RGBA32/YUVA420P N/A，alpha=0 实现）；四布局均不使用 NV12/NV12A（码流实现支持但固定数据集/ABI 未暴露）。
- **编译**：均 `-O2`、C++14、`-DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter`，无 `-march=native`。`r05_alpha`/`r05_geom`/`r06_intalpha` 无额外 ISA 开关；`r06_core` 按 integrate-core `build.sh` 文档默认加 `-mavx2`（ISA/SIMD 变体，不与纯标量直接横比）。x86-64 基线 SSE2 会编译进三个非 AVX2 插件的头内 SSE2 分支（`QNL_HAVE_SSE2=1`），解码按任务要求 `unpack=SCALAR`；因此它们不是纯标量构建。完整命令见 `reports/round05-notes.md` / `reports/round06-notes.md` 与各 `build.sh`。
- **验证**：`verify.csv` 117 行全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1）：`r05_alpha` 29、`r05_geom` 15、`r06_intalpha` 29、`r06_core` 15、`upstream_qoi` 14、`upstream_qoy` 15；`stream_sizes.csv` 117 行；`raw_samples.csv` 160 行（32 jobs × 5 rounds）；`hw_ok=160/160`；driver 计时前完成 29 项 raw 的存在性/字节数/SHA-256 校验。
- **实测日期/环境**：2026-12-29 02:38:04–02:38:27 +08:00（UTC 2026-12-28T18:38:04Z–18:38:27Z）；WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，hostname=Desktop-ZgblKylin，Intel Core i9-9900K @3.60GHz，nproc=16，pin CPU6，gcc/g++ 16.2.1 20260810，glibc 2.44，Python 3.14.10，driver 构建时间 Dec 29 2026 02:27:56；run_before/run_after loadavg=1.68→1.85；`flock -x` 串行 + CPU6，单线程 driver。
- **运行命令**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh research/qoi-next/bench-rounds/results/rounds05-06 "upstream_qoi=..." "upstream_qoy=..." "r05_alpha=..." "r05_geom=..." "r06_intalpha=..." "r06_core=..."`；`env.txt`、`run_before/after.txt`、`driver.log`、`summary.json/csv` 均在结果目录。
- **源文件 sha256（本次编译取用版本）**：`alpha/qn_alpha_encode.hpp` 43d45ad0ae12e83226240801eb5112fe255d795405c1b8d56bc7fa014d96dc66；`alpha/qn_alpha_decode.hpp` 7713f3ee382c5564565eb3ee85028608cd617fec3c7851e8e2bb631d6fdb7ef2；`geometry/qn_geom_encode.hpp` f4f27864aac44d4fc73d59c97193e9822b41d243d7bd063bc44cfc5ee664b059；`geometry/qn_geom_decode.hpp` b68dd564610f54a34abe665c9226cfd2ce785ef214122ba22801933a95afadbf；`integrate-alpha/qn_int_encode.hpp` 4a6cd63def7713fede287d3a9b65d8fdc95dae7bdb42948ff2b9c4794a05bf02；`integrate-alpha/qn_int_decode.hpp` 74c6b031b0be539232ececabb998a0dbae5302b203a2489b42a1eaa5cd92a168；`integrate-core/qn_canonical.hpp` 871ef0c89e802fa6c84f29e388fdf0bf8c743dc773417c40863e939c305a3102（当前 HEAD 的 O(1) parse_header 版本）；`integrate-core/qn_core_encode.hpp` 6cbb09a8fba2f69cba443c08f96078e6eb15202be9d29070b14f8443ce245129；`integrate-core/qn_core_decode.hpp` df4e689730fab0aab0b89f0b6de3b36fe5d176b47a159bd4ed3ed5a894f366ea。

### 整组结果（同一 run，median MB/s；完整表见本报告主表与两个轮次报告）

| 布局 | 操作 | r05_alpha | r05_geom | r06_intalpha | r06_core | upstream | r05_alpha 相对 upstream | r06_intalpha 相对 upstream |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 1166.55 | 1013.01 | 1115.29 | 2043.71 | 409.26 | 2.804× [2.383,3.203] | 2.747× [1.645,3.462] |
| RGB24 | decode | 827.87 | 796.71 | 826.56 | 745.56 | 562.54 | 1.464× [1.112,2.083] | 1.686× [1.210,1.895] |
| RGBA32 | encode | 3335.82 | N/A | 3255.10 | N/A | 923.45 | 3.451× [2.642,4.016] | 3.547× [2.905,3.700] |
| RGBA32 | decode | 3278.48 | N/A | 3371.97 | N/A | 1908.03 | 1.835× [1.349,2.023] | 1.876× [1.767,2.039] |
| I420 | encode | 1213.02 | 1238.45 | 1310.85 | 1221.77 | 425.89 | 3.332× [2.112,6.004] | 3.352× [2.949,5.386] |
| I420 | decode | 888.35 | 750.79 | 687.16 | 677.23 | 505.00 | 1.740× [0.898,2.125] | 1.488× [1.056,1.722] |
| YUVA420P | encode | 3081.51 | N/A | 2930.62 | N/A | 714.96 | 4.621× [3.837,5.012] | 4.355× [3.498,4.953] |
| YUVA420P | decode | 2937.57 | N/A | 2597.23 | N/A | 812.24 | 3.396× [3.077,4.559] | 3.080× [2.556,4.364] |

- **码流大小**：四个候选插件在相同布局的码流总字节相同：RGB24 9,745,306 B（9.290 bpp）、RGBA32 2,284,304 B（7.073 bpp）、I420 6,653,804 B（4.694 bpp）、YUVA420P 1,636,476 B（2.732 bpp）。上游：QOI RGB24 6,440,631 B（6.140 bpp）、RGBA32 515,474 B（1.596 bpp）；QOY I420 4,676,288 B（3.299 bpp）、YUVA420P 416,389 B（0.695 bpp）。**四布局候选码流均大于上游**（约 1.51×/4.43×/1.42×/3.93×），为码率限制，非速度结论。
- **组内轮次对比（r06_intalpha/r05_alpha 与 r06_core/r05_geom，按 round 配对中位比 + 2000 次 bootstrap，seed 20261229）**：
  - r06_intalpha/r05_alpha：RGB24 encode 0.980× [0.672,1.453]、decode 1.088× [0.843,1.283]；RGBA32 encode 1.010× [0.723,1.343]、decode 1.052× [0.927,1.511]；I420 encode 1.081× [0.669,1.396]、decode 0.813× [0.582,1.656]；YUVA420P encode 0.903× [0.773,1.072]、decode **0.884× [0.774,0.957]**。
  - r06_core/r05_geom（ISA 差异混入，仅参考）：RGB24 encode 2.055× [1.400,2.354]、decode 0.962× [0.912,1.311]；I420 encode 0.859× [0.780,1.152]、decode 0.989× [0.722,1.035]。
- **对比要点**：两轮主实现在 RGB24/RGBA32 上速度差异基本落在 5-round 噪声内；YUVA420P 解码第 6 轮相对第 5 轮 5/5 轮均偏低（0.774–0.957×，instr/B 持平、cycles/B 1.41→1.50），是本组需提醒 lead 的系统性同 run 差异；I420 decode 的 r06/r05 中位 0.813× 但 CI [0.582,1.656] 很宽且轮间波动大（r05_alpha I420 decode CV 28%），不能判定稳定回退。`r06_core` 的 -mavx2 只显著提速 RGB24 encode（2.055×），其余与 r05_geom 相近或偏低，且不可与纯标量构建直接横比。

### 限制与异常（整组）

- **噪声**：5 rounds × 100 ms、单 run；`r05_alpha` I420 decode CV 28.01% 且相对上游 CI 跨 1；`r05_geom` RGB24 decode CI [0.915,1.813] 跨 1；`r06_intalpha` I420 decode CV 25.31%、YUVA decode CV 24.43%；`upstream_qoy` I420 encode CV 27.36%。小样本/CI 宽，只按同 run 配对解释。
- **口径限制**：所有插件只测 public 整图 API（计时内 malloc/free，不测预分配/流式/GPU）；`r05_alpha`/`r05_geom`/`r06_intalpha` 虽解码 `unpack=SCALAR`，但编码/头内 SSE2（x86-64 基线）会执行，非纯标量；`r06_core` 为 -mavx2 ISA 变体；`r05_geom`/`r06_core` 的 RGBA32/YUVA420P 为 N/A；NV12/NV12A 未测；`decode_frame_auto` 未作为主路径。
- **canonical 头**：本次 integrate-alpha 编译使用当前 HEAD 的 `integrate-core/qn_canonical.hpp`（parse_header O(1)），不包含该轮历史报告所述旧头（每次 parse 重算 expected_full_tags）开销。
- **硬件计数与环境**：perf_event_open 可用（hw_requested=1/available=1，160/160 hw_ok=1），instr/B、cycles/B 非空，含计时循环内 free/计时开销；共享 WSL2 主机有并发构建/计时（靠 flock 串行 + CPU6），loadavg 1.68→1.85，非严格安静独占；无锁频/隔离；仅 i9-9900K/GCC 16.2.1/glibc 2.44 一种环境；未测 AVX2 之外的 ARM/GPU/Clang。
- **数据可用性/文件**：原始 CSV 与报告在 `research/qoi-next/bench-rounds/results/rounds05-06/`；逐轮报告 `reports/round05.md`、`reports/round06.md`；本整组报告 `reports/rounds05-06.md`（同内容见结果目录 `REPORT.md`）。未修改 template/manifests/其他轮文件/已有源码，未 git add/commit；构建产物仅在 ignored `bin/qoi-next-research/build-bench-rounds/groups/g3/`。
