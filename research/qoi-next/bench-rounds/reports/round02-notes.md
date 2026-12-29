### 第 2 轮适配与配置（labels `r02_tiers` / `r02_tiers_2_4`）

- label 映射：`r02_tiers` = 第 2 轮主实现 tiers-fast 主配置（TIERS_FULL）；`r02_tiers_2_4` = 同一实现的正式消融策略 TIERS_2_4 可选变体（同一源码，仅编译宏 `-DR02_POLICY_2_4=1`）；`r01_proto` = 第 1 轮 prototype（同 run 的组内对照，不属于第 2 轮实现）；`upstream_qoi`（RGB24/RGBA32）与 `upstream_qoy`（I420/YUVA420P，布局端到端）为固定上游基线。
- 实现源文件：`research/qoi-next/tiers-fast/qn_tier_encode.hpp` + `qn_tier_decode.hpp`（命名空间 `qntier`，encode 头包含 decode 头）；适配器：`research/qoi-next/bench-rounds/adapters/round02/r02_tiers.cpp`；构建脚本：`adapters/round02/build.sh`；产物：`bin/qoi-next-research/build-bench-rounds/groups/g1/plugins/r02_tiers.so`、`r02_tiers_2_4.so`。单个实现为独立 TU，不与第 1 轮头混编。
- 配置（编码，两个 label 共用除 policy 外）：`dict=DICT_DIRECT(1)`、`policy=TIERS_FULL`（主）/`TIERS_2_4`（变体）、`unpack` 仅解码用；码流 header flags=0x400|dict|DIFF2（direct 时 1029），含实验档位 tag（DIFF3=0x06/DIFF5=0x07/DIFF6=0x08）；该实验码流与 prototype 不兼容。解码：`UNPACK_SCALAR`（按要求选 SCALAR，非 SWAR/SIMD）、`dict=DICT_DIRECT(1)`（必须与流头 dict 一致）。
- 支持布局：RGB24、I420；mask=`0x55`；RGBA32、YUVA420P 为 N/A（该轮 codec alpha=0、无 alpha 布局，未硬造）。码流写入的是该轮实验格式，不调用 prototype/上游。
- 编译命令（仓库根，两个 label）：`g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/tiers-fast -o bin/qoi-next-research/build-bench-rounds/groups/g1/plugins/r02_tiers.so research/qoi-next/bench-rounds/adapters/round02/r02_tiers.cpp`；变体追加 `-DR02_POLICY_2_4=1` 输出 `r02_tiers_2_4.so`。C++14，无 `-march=native`、无 `-mavx2/-msse3` 等显式 ISA 开关（与该轮 `tiers-fast/build.sh` 默认 `-O2 -std=c++14 -DNDEBUG` 一致）。
- SIMD 说明：`qn_tier_decode.hpp` 在 `#if defined(__SSE2__)` 下含 SSE2 路径并默认 `QNT_SIMD_DISPATCH=1`；x86-64 基线自带 __SSE2__，故 TU 会编译这些分支，但本插件解码固定传 `UNPACK_SCALAR`，实际走标量解包/解码路径，不调用 SIMD 解包内核；无额外 ISA 编译标志。主表口径为 scalar unpack + direct dict + TIERS_FULL，不是 SIMD/SWAR 口径。
- 验证：本组 verify.csv 88 行全部 status=ok；其中 `r02_tiers` 15 行（RGB24 7 + I420 8）、`r02_tiers_2_4` 15 行全部通过；stream_sizes.csv 88 行。
- 第 2 轮纳入范围：仅 tiers-fast 编解码主实现；`hotpath/qn_hot_decode.hpp` 仅有解码 API、无编码，不满足统一整图 encode/decode 插件口径；`cuda/qn_cuda_bench.cu` 为固定 4:2:0 GPU 原型，非通用整图实现，两者均不纳入主表（仅此说明）。

### 第 2 轮结果摘要（同一 run，median MB/s；相对 upstream 为按 round 配对倍率中位数）

| 布局 | 操作 | r02_tiers median | 相对 upstream | r02_tiers_2_4 median | 相对 upstream（2_4） | r02 码流 bpp | upstream median |
|---|---|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 665.93 | 1.926× [1.686, 2.573] | 780.77 | 2.253× [1.509, 3.762] | 8.2876 | 387.35 |
| RGB24 | decode | 614.00 | 1.027× [0.947, 1.119] | 661.15 | 1.171× [1.045, 1.288] | 8.2876 | 548.75 |
| I420 | encode | 598.38 | 1.862× [1.234, 3.055] | 981.32 | 2.721× [2.447, 4.222] | 4.2011 | 327.09 |
| I420 | decode | 455.72 | 1.122× [0.660, 1.351] | 612.93 | 1.189× [0.926, 1.649] | 4.2011 | 490.25 |

第 2 轮与第 1 轮（同一 run 的 `r01_proto`）及两个 policy 对照：
- 主配置 `r02_tiers` 相对 `r01_proto`：RGB24 编码 6.352×、解码 3.827×；I420 编码 6.441×、解码 2.794×。
- 码流大小：`r02_tiers`（TIERS_FULL）RGB24 8,693,892 B、I420 5,955,694 B；`r02_tiers_2_4` 为 10,152,806 B / 6,848,206 B（与 `r01_proto` 相同）。TIERS_FULL 相对 TIERS_2_4 码流减少 14.37%（RGB24）、13.03%（I420），但该 run 速度较慢：编码 0.853×/0.610×、解码 0.929×/0.744×（FULL/2_4），体现“更小码流 vs 更多档位判定”的取舍。
- 相对 upstream：主配置 RGB24 编码 1.926×、解码 1.027×（解码 3/5 轮更快，CI 跨 1）；I420 编码 1.862×、解码 1.122×（解码 3/5 轮更快）；2_4 变体各布局编码更快（2.253×/2.721×）但码流更大。

### 第 2 轮限制与异常

- 仅 RGB24/I420；RGBA32/YUVA420P 为 N/A（无 alpha 支持）。解码固定 SCALAR 解包，SWAR/SIMD 未测；主表不是 tiers-fast 最快配置。
- 该轮为实验码流（header flags 0x400，档位 tag 6/7/8），与 prototype/上游码流不可互解，码流大小与速度仅在本口径及同 run 对照内有意义。
- 5 轮样本 CV 约 15%–25%（另有 i420 decode r02_tiers 22.2%），CI 较宽；loadavg 2.12→3.21，存在其他 agent 排队/构建但计时在 flock + CPU6 串行；hw counters 可用（120/120 hw_ok=1）。
- `r02_tiers` 的 I420 decode 95% CI [0.660, 1.351] 跨 1，不能据此断言稳定快于 upstream_qoy；编码两个布局的 5/5 轮更快。
- 实测日期：2026-12-29 02:33:35–02:35:46 +08:00（UTC 2026-12-28T18:33:35Z–18:35:46Z），结果目录 `research/qoi-next/bench-rounds/results/rounds01-02/`。
- 环境：WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，Intel Core i9-9900K @3.60GHz，nproc=16，计时 pin CPU6；`env.txt` 记录 hw counters requested=1/available=1、24 jobs×5 rounds=120 samples、hw_ok_samples=120（instr/B、cycles/B 可用）。
- 工具链：gcc/g++ 16.2.1 20260810（driver 构建编译器相同，driver 构建时间 2026-12-29 02:27:56），Python 3.14.10，glibc 2.44；driver 与 upstream 插件为模板预构建共享产物。
- 运行方式：`bash research/qoi-next/bench-rounds/template/run_bench.sh <out> label=so ...`，环境变量显式 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；模板 check_manifest 通过 29 项/64,503,286 raw bytes（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；driver 单线程、`flock -x` 串行、CPU6。run_before/run_after loadavg=2.12→3.21（同期其他 agent 排队/构建，计时段由锁与 CPU6 隔离）。
- 数据集：同一 run 中 5 个插件（upstream_qoi、upstream_qoy、r01_proto、r02_tiers、r02_tiers_2_4）；verify.csv 88 行全部 status=ok，stream_sizes.csv 88 行；本报告主表保留全部 5 个 label 以便同 run 对照。
