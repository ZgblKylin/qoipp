### 本组（g1）label 与轮次映射

- 第 1 轮主实现：`r01_proto` ← `research/qoi-next/prototype/qoi_next_proto.h` + `qoi_next_proto.c`（适配器 `research/qoi-next/bench-rounds/adapters/round01/r01_proto.c`）。
- 第 2 轮主实现：`r02_tiers` ← `research/qoi-next/tiers-fast/qn_tier_encode.hpp` + `qn_tier_decode.hpp`（适配器 `research/qoi-next/bench-rounds/adapters/round02/r02_tiers.cpp`）；可选 policy 变体 `r02_tiers_2_4`（同源，`-DR02_POLICY_2_4=1`）。
- 上游固定基线：`upstream_qoi`（RGB24/RGBA32）、`upstream_qoy`（I420/YUVA420P，布局端到端，模板预构建共享插件）。
- 映射/范围：第 1 轮四布局 RGB24/RGBA32/I420/YUVA420P；第 2 轮仅 RGB24/I420（RGBA32/YUVA420P N/A）；第 2 轮 hotpath 仅解码、cuda 非通用整图，均不纳入主表。

### 主配置、编译与验证

- 第 1 轮 `r01_proto`：`qn_options_default()`（dict=direct=1、diff2=1、其余 0；解码 swar=0）；整图 `qn_encode`/`qn_decode`，适配器 malloc 输出、`qnb_free=free`；支持 RGB24/RGBA32/I420/YUVA420P，mask=0xFF；I420/YUVA420P 需偶宽高（manifest 满足）。编译：`gcc -O2 -std=c99 -DNDEBUG -fPIC -shared -Wall -Wextra -I...template -I...prototype -o .../r01_proto.so adapters/round01/r01_proto.c prototype/qoi_next_proto.c`；纯标量 C99，无 SIMD/ISA 开关。
- 第 2 轮 `r02_tiers`（主）/`r02_tiers_2_4`（变体）：encode `dict=DICT_DIRECT`、`policy=TIERS_FULL`/`TIERS_2_4`，decode `unpack=UNPACK_SCALAR`、`dict=DICT_DIRECT`；实验码流 flags=0x400|dict|DIFF2；仅 RGB24/I420，mask=0x55；RGBA32/YUVA420P N/A。编译：`g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -I...template -I...tiers-fast -o .../r02_tiers.so adapters/round02/r02_tiers.cpp`（变体加 `-DR02_POLICY_2_4=1`）；无 `-march=native`、无 `-mavx2/-msse3`；x86-64 SSE2 基线编译了头内 SSE2 分支，但 SCALAR 路径不调用 SIMD 解包内核（默认 QNT_SIMD_DISPATCH=1 仅影响 SIMD 变体）。
- 验证：最终 run 的 verify.csv 88 行全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1）：r01_proto 29、r02_tiers 15、r02_tiers_2_4 15、upstream_qoi 14、upstream_qoy 15；stream_sizes.csv 88 行。driver 在计时前完成 29 项 raw 的存在性/字节数/SHA-256 校验。

### 关键实测（median MB/s、配对倍率与码流大小）

| 布局 | 操作 | r01_proto | r02_tiers | r02_tiers_2_4 | 上游 baseline | r02/r01 | r02 相对上游 | r02_2_4 相对上游 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| RGB24 | encode | 104.84 | 665.93 | 780.77 | 387.35 (upstream_qoi) | 6.352× | 1.926× | 2.253× |
| RGB24 | decode | 160.43 | 614.00 | 661.15 | 548.75 (upstream_qoi) | 3.827× | 1.027× | 1.171× |
| I420 | encode | 92.91 | 598.38 | 981.32 | 327.09 (upstream_qoy) | 6.441× | 1.862× | 2.721× |
| I420 | decode | 163.09 | 455.72 | 612.93 | 490.25 (upstream_qoy) | 2.794× | 1.122× | 1.189× |
| RGBA32 | encode | 110.74 | N/A | N/A | 893.11 (upstream_qoi) | — | — | — |
| RGBA32 | decode | 166.14 | N/A | N/A | 1587.48 (upstream_qoi) | — | — | — |
| YUVA420P | encode | 131.22 | N/A | N/A | 535.45 (upstream_qoy) | — | — | — |
| YUVA420P | decode | 171.69 | N/A | N/A | 641.83 (upstream_qoy) | — | — | — |

- 码流总字节（4 布局 × 插件）：`r01_proto` RGB24 10,152,806 / RGBA32 1,874,964 / I420 6,848,206 / YUVA420P 1,471,998；`r02_tiers` RGB24 8,693,892 / I420 5,955,694；`r02_tiers_2_4` RGB24 10,152,806 / I420 6,848,206（与 r01 prototype 相同，符合 2_4 载荷等同 prototype 的源码注释）。r02 FULL 相对 2_4 码流：RGB24 -14.37%、I420 -13.03%，但速度更低（编码 0.853×/0.610×、解码 0.929×/0.744×）。
- bpp 汇总（stream*8/pixels）：r01 RGB24 9.6783、RGBA32 5.8053、I420 4.8306、YUVA420P 2.4575；r02_tiers RGB24 8.2876、I420 4.2011；upstream_qoi RGB24 6.1396、RGBA32 1.5960；upstream_qoy I420 3.2986、YUVA420P 0.6952。

### 结论要点、限制与异常

- 本组两轮对照：第 2 轮主实现 `r02_tiers` 在 RGB24/I420 的编码上相对第 1 轮 prototype 约 6.35×/6.44×，解码约 3.83×/2.79×，且码流更小（14.37%/13.03%）；第 1 轮 prototype 四布局均明显慢于 upstream（约 0.11–0.32×），第 2 轮主配置对上游编码 1.86–1.93×、解码 1.03–1.12×（解码 CI 跨 1，解码优势不稳健）。第 1 轮 prototype 相对上游全布局偏慢，属实现相对性能，不据此定性历史回退。
- 限制：第 1 轮 4:2:0 仅偶宽高；第 2 轮仅 RGB24/I420（RGBA32/YUVA420P N/A），仅 SCALAR unpack/固定 dict=DIRECT，实验码流不兼容 prototype/上游；第 2 轮 hotpath（仅解码）与 cuda（固定 4:2:0 GPU 原型）不纳入主表。仅测 public 整图 API 与调用内 malloc/free，非预分配/流式/GPU 模式。
- 异常/噪声：5 rounds × 100ms，样本 CV 约 12%–30%，loadavg 2.12→3.21（其他 agent 排队/构建；计时用模板 flock 与 CPU6 串行）；hw counters 可用（hw_ok 120/120），所以 instr/B、cycles/B 非空；bootstrap CI（seed 20261229，2000 次）较宽，结论只按同 run 配对与 CI 解读。
- 实测日期：2026-12-29 02:33:35–02:35:46 +08:00（UTC 2026-12-28T18:33:35Z–18:35:46Z），结果目录 `research/qoi-next/bench-rounds/results/rounds01-02/`。
- 环境：WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，Intel Core i9-9900K @3.60GHz，nproc=16，计时 pin CPU6；`env.txt` 记录 hw counters requested=1/available=1、24 jobs×5 rounds=120 samples、hw_ok_samples=120（instr/B、cycles/B 可用）。
- 工具链：gcc/g++ 16.2.1 20260810（driver 构建编译器相同，driver 构建时间 2026-12-29 02:27:56），Python 3.14.10，glibc 2.44；driver 与 upstream 插件为模板预构建共享产物。
- 运行方式：`bash research/qoi-next/bench-rounds/template/run_bench.sh <out> label=so ...`，环境变量显式 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；模板 check_manifest 通过 29 项/64,503,286 raw bytes（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；driver 单线程、`flock -x` 串行、CPU6。run_before/run_after loadavg=2.12→3.21（同期其他 agent 排队/构建，计时段由锁与 CPU6 隔离）。
- 数据集：同一 run 中 5 个插件（upstream_qoi、upstream_qoy、r01_proto、r02_tiers、r02_tiers_2_4）；verify.csv 88 行全部 status=ok，stream_sizes.csv 88 行；本报告主表保留全部 5 个 label 以便同 run 对照。
