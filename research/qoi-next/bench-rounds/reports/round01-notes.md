### 第 1 轮适配与配置（label `r01_proto`）

- label 映射：`r01_proto` = 第 1 轮主实现 prototype；`r02_tiers` / `r02_tiers_2_4` = 第 2 轮 tiers-fast 插件（同 run 的组内对照，不属于第 1 轮实现）；`upstream_qoi`（RGB24/RGBA32）与 `upstream_qoy`（I420/YUVA420P，布局端到端）为固定上游基线。
- 实现源文件：`research/qoi-next/prototype/qoi_next_proto.h` + `qoi_next_proto.c`；适配器：`research/qoi-next/bench-rounds/adapters/round01/r01_proto.c`；构建脚本：`adapters/round01/build.sh`；产物：`bin/qoi-next-research/build-bench-rounds/groups/g1/plugins/r01_proto.so`。
- 配置（编码）：`qn_options_default()` → `dict=QN_DICT_DIRECT(1)`、`diff2=1`，`rgb_transform=0`、`pred420=0`、`raw_skip=0`、`long_match=0`、`tag_group=0`、`swar=0`、`slice_rows=0`、reserved 全 0；无 colorspace 字段。解码同样先 `qn_options_default()` 填 `qn_desc.options`（`qn_decode` 只读取 `options.swar`，默认 0）。
- API 口径：public 整图 `qn_encode`/`qn_decode`；prototype 本身要求调用方预分配输出，本适配器在计时调用内自行分配并返回输出（编码按 `qn_encode_bound()` 上界 malloc，解码按 raw 字节数 malloc），`qnb_free=free`；不使用调用方预分配缓冲，也不改 codec 源码。
- 支持布局：RGB24（`QN_FMT_RGB24=0x03`）、RGBA32（`QN_FMT_RGBA32=0x04`）、I420（`QN_FMT_I420=0xD0`）、YUVA420P（`QN_FMT_YUVA420=0xD4`），mask=`0xFF`；I420/YUVA420P 要求宽高均为偶数（固定 29 项 manifest 全部满足）；无 N/A 布局。
- 编译命令（仓库根）：`gcc -O2 -std=c99 -DNDEBUG -fPIC -shared -Wall -Wextra -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/prototype -o bin/qoi-next-research/build-bench-rounds/groups/g1/plugins/r01_proto.so research/qoi-next/bench-rounds/adapters/round01/r01_proto.c research/qoi-next/prototype/qoi_next_proto.c`。C99，无 `-march=native`、无显式 ISA/SIMD 开关；prototype 为纯标量实现。
- 验证：本组 verify.csv 88 行全部 status=ok（encode_ok=decode_ok=roundtrip_ok=1）；其中 `r01_proto` 29 行（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）全部通过；stream_sizes.csv 88 行。

### 第 1 轮结果摘要（同一 run，median MB/s；相对 upstream 为按 round 配对倍率中位数）

| 布局 | 操作 | r01_proto median | 相对 upstream | r01 码流 bpp | upstream median |
|---|---|---:|---:|---:|---:|
| RGB24 | encode | 104.84 | 0.298× [0.193, 0.432] | 9.6783 | 387.35 |
| RGB24 | decode | 160.43 | 0.254× [0.220, 0.292] | 9.6783 | 548.75 |
| RGBA32 | encode | 110.74 | 0.112× [0.082, 0.220] | 5.8053 | 893.11 |
| RGBA32 | decode | 166.14 | 0.108× [0.078, 0.121] | 5.8053 | 1587.48 |
| I420 | encode | 92.91 | 0.282× [0.160, 0.466] | 4.8306 | 327.09 |
| I420 | decode | 163.09 | 0.316× [0.249, 0.415] | 4.8306 | 490.25 |
| YUVA420P | encode | 131.22 | 0.280× [0.188, 0.488] | 2.4575 | 535.45 |
| YUVA420P | decode | 171.69 | 0.259× [0.215, 0.431] | 2.4575 | 641.83 |

第 1 轮与第 2 轮（同一 run 的 `r02_tiers`，dict=DIRECT/UNPACK_SCALAR/TIERS_FULL）对比：
- RGB24：r02/r01 编码 6.352×、解码 3.827×（r01_proto 明显更慢）；码流 r01 10,152,806 B vs r02 8,693,892 B（r02 小 14.37%）。
- I420：r02/r01 编码 6.441×、解码 2.794×；码流 r01 6,848,206 B vs r02 5,955,694 B（r02 小 13.03%）。
- 注：r01 的 RGB24/I420 码流总字节与 `r02_tiers_2_4`（TIERS_2_4 消融策略）恰好相同（10,152,806 / 6,848,206 B），与 tiers-fast 注释所述“2_4 策略载荷等同 prototype 基线”一致；这是码流大小对照，不是速度对照。

### 第 1 轮限制与异常

- 第 1 轮 prototype 为完整四布局但纯标量实现，四布局编码/解码均慢于 upstream（0.108–0.316×），也远慢于第 2 轮 tiers-fast；这是实现本身的相对性能观察，不代表回退结论。
- I420/YUVA420P 仅支持偶数宽高；本固定 manifest 均为偶宽高，无需 N/A 处理。
- 本次 5 轮样本 CV 约 12%–30%（如 r01 RGB24 encode 24.1%、I420 encode 30.2%），bootstrap CI 较宽；loadavg 2.12→3.21，存在其他 agent 排队/构建，但计时始终在 flock 与 CPU6 下串行完成。硬件计数可用（120/120 hw_ok=1），instr/B、cycles/B 已由 analyze.py 计算入主表。
- 实测日期：2026-12-29 02:33:35–02:35:46 +08:00（UTC 2026-12-28T18:33:35Z–18:35:46Z），结果目录 `research/qoi-next/bench-rounds/results/rounds01-02/`。
- 环境：WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`，Intel Core i9-9900K @3.60GHz，nproc=16，计时 pin CPU6；`env.txt` 记录 hw counters requested=1/available=1、24 jobs×5 rounds=120 samples、hw_ok_samples=120（instr/B、cycles/B 可用）。
- 工具链：gcc/g++ 16.2.1 20260810（driver 构建编译器相同，driver 构建时间 2026-12-29 02:27:56），Python 3.14.10，glibc 2.44；driver 与 upstream 插件为模板预构建共享产物。
- 运行方式：`bash research/qoi-next/bench-rounds/template/run_bench.sh <out> label=so ...`，环境变量显式 `ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；模板 check_manifest 通过 29 项/64,503,286 raw bytes（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；driver 单线程、`flock -x` 串行、CPU6。run_before/run_after loadavg=2.12→3.21（同期其他 agent 排队/构建，计时段由锁与 CPU6 隔离）。
- 数据集：同一 run 中 5 个插件（upstream_qoi、upstream_qoy、r01_proto、r02_tiers、r02_tiers_2_4）；verify.csv 88 行全部 status=ok，stream_sizes.csv 88 行；本报告主表保留全部 5 个 label 以便同 run 对照。
