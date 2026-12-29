# master-all 备注：口径、标签对照与限制

## 1. 本次 run 口径

- **同一次 run**：18 个 label（16 个主实现/变体 + 2 个 upstream）在单次 `run_bench.sh` 调用、单个 `qnb_driver` 进程中完成；模板输出 `driver.log` 记录 `measurement done: rows=728 jobs=104 rounds=7 target_ms=120 warmup_ms=150 seed=20261229 cpu=6 hw_ok_samples=728`。
- **标准配置**：`ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229`；`run_bench.sh` 在仓库根对 `bin/qoi-next-research/build-bench-rounds/bench.lock` 持有 `flock -x` 排他锁，并用 `taskset -c 6` 固定 CPU6；driver 内部再次 `sched_setaffinity` 固定 CPU6。
- **时间与环境**：`run_before.txt` 2026-12-28T18:42:33Z（本地 2026-12-29 02:42:33 +08:00），`run_after.txt` 2026-12-28T18:45:09Z；run 前 loadavg `0.22 0.98 0.97`，run 后 `0.95 1.00 0.99`；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`（16 threads），内核 `6.18.58.1-microsoft-standard-WSL2 x86_64`；driver 由 g++ 16.2.1 构建。
- **固定数据集**：4 个 manifest 共 29 项、raw 合计 64,503,286 B（7/7/8/7）；由 `run_bench.sh` 在计时锁外调用 `check_manifest.py` 做路径/字节数/SHA-256 校验。
- **硬件计数**：`hw_requested=1`、`hw_available=1`；每个 sample 都记录 `hw_ok=1`；`PERF_TYPE_HARDWARE` 的 instructions/cycles，`exclude_kernel=1`、`exclude_hv=1`。
- **编译口径**：gcc/g++ `-O2`，每轮分别使用其实现要求的 C99/C++14/C++17/C++20；主实现插件均未使用 `-march=native`，未添加额外 ISA 编译开关。C++14 轮次以 x86-64 基线 SSE2 编译（`__SSE2__` 默认存在），但这不等于启用了各轮可选的 SIMD 解码 unpack 路径；见标签表中的 SIMD 说明。
- **API 与计时边界**：插件 public 整图 ABI；encode/decode 的整图输出分配、以及调用方在计时窗口内 `qnb_free` 的释放都计入 elapsed；计时窗口内无 I/O、无校验、无日志。`upstream_qoy` 按模板要求采用布局端到端口径，在计时调用内包含 planar↔QOY 原生 2×2 块布局转换及临时缓冲的 malloc/free。
- **布局按 mask 实测**：driver 对每个插件只验证/计时其 `qnb_mask()` 真实支持的布局；`upstream_qoi` 只测 RGB24/RGBA32，`upstream_qoy` 只测 I420/YUVA420P。
- **统计口径**：`median_mbps` 为 7 个 round 样本的中位数；相对 upstream 的 `ratio_median` 是同一 run 内逐 round 配对的 `plugin mbps / upstream mbps` 中位数；95% CI 为对配对比值做 2000 次有放回重采样（seed 20261229）的 percentile 区间；`faster_rounds` 为比值 >1.0 的 round 数。`bpp = stream_bytes * 8 / 该布局总像素数`；`instr/B`、`cycles/B` 只取 `hw_ok=1` 的样本逐 sample 归一化后取中位数。

## 2. 每个 label 的轮次、源文件、配置与支持布局

| label | 轮次/角色 | 源实现 | 关键配置 | SIMD/编译说明 | ABI 布局（mask）与限制 |
|---|---|---|---|---|---|
| r01_proto | R1 主实现 | `research/qoi-next/prototype/qoi_next_proto.h` + `qoi_next_proto.c` | `qn_options_default()`：dict=direct(1), diff2=1，其余选项 0；whole-image `qn_encode`/`qn_decode`；colorspace 未单独配置（默认） | C99 `-O2`，标量 `-std=c99`，无 SIMD 开关 | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65535；I420/YUVA420P 要求宽高均为偶数（固定数据集均满足） |
| r02_tiers_full | R2 主实现 | `tiers-fast/qn_tier_encode.hpp` + `qn_tier_decode.hpp` | dict=DIRECT(1), unpack=SCALAR, policy=TIERS_FULL（主）；stream flags 含 0x400|dict|DIFF2 | C++14 `-O2`，x86-64 SSE2 基线；decode 主 label 走 `UNPACK_SCALAR`（头文件中的 SIMD/SWAR unpack 未在主 label 启用） | RGB24/I420（0x55）；无 RGBA32/YUVA420P（alpha=0）；任意 W/H（尾块/通用路径）；NV12 不是 ABI 布局 |
| r03_lean_tiers | R3 主实现 | `lean-tiers/qn_lean_encode.hpp` + `qn_lean_decode.hpp` | policy=POLICY_2_4_5（tier mask 0x0D）；decode unpack=SCALAR；header flags 0x400 族 + mask<<12 | C++14 `-O2`，x86-64 SSE2 基线；主 label decode 为 SCALAR（`r03_lean_simd` 补充变体不在本次 master run） | RGB24/I420（0x55）；无 alpha；任意 W/H；NV12 不是 ABI 布局 |
| r04_lean_hot | R4 主实现 | `lean-hot/qn_lean_encode.hpp` + `qn_lean_decode.hpp` | policy=POLICY_2_4_5（mask 0x0D）；decode unpack=SCALAR | C++14 `-O2`，x86-64 SSE2 基线；主 label decode 为 SCALAR；第 4 轮 hot-loop 改动针对可选 SIMD 解码路径，`r04_leanhot_simd` 补充变体不在本次 master run，故主 label 的 R4/R3 对比不代表 SIMD 热循环收益 | RGB24/I420（0x55）；无 alpha；任意 W/H |
| r05_alpha | R5 主实现 | `alpha/qn_alpha_encode.hpp` + `qn_alpha_decode.hpp` | policy=POLICY_2_4_5(2, mask 0x0D)；unpack=SCALAR；whole-image | C++14 `-O2`，x86-64 SSE2 基线，无额外 ISA 开关；decode 主 label SCALAR | RGB24/RGBA32/I420/YUVA420P（0xFF）；任意 W/H；NV12/NV12A 未暴露 |
| r06_integrate_alpha | R6 主实现 | `integrate-alpha/qn_int_encode.hpp` + `qn_int_decode.hpp`（canonical header 来自 `integrate-core/qn_canonical.hpp`） | tier_mask=0x0D；canonical flags 0x8000000D；unpack=SCALAR；whole-image | C++14 `-O2`，x86-64 SSE2 基线，无额外 ISA 开关；decode 主 label SCALAR | RGB24/RGBA32/I420/YUVA420P（0xFF）；任意 W/H；源码六布局，ABI 只取四布局（NV12/NV12A 不计） |
| r07_w8 | R7 主实现（W8 变体） | `rate8/qn_rate8.hpp` | block8 profile `FLAG_BLOCK8=1`；RGB24 `green_transform=false`（W8）；I420 `green_transform=false`；32B header + payload/header CRC32；adapter 一次 malloc 最坏界并原样保留 | C++14 scalar，无 SIMD 开关；官方/构建均 `-O2 -std=c++14 -DNDEBUG` | RGB24/I420（0x55）；无 alpha；W/H<=1<<24 |
| r07_gw8 | R7 变体（GW8） | 同 `rate8/qn_rate8.hpp` | 同 W8，但 RGB24 `green_transform=true`（GW8）；I420 `green_transform=false`（对 I420 与 W8 等价）；其余同上 | C++14 scalar，无 SIMD 开关 | RGB24/I420（0x55）；无 alpha；W/H<=1<<24；GW8 仅影响 RGB24 |
| r08_rgb8 | R8 主实现（RGB 专用） | `rgb8/qn_rgb8.hpp` | GROUP8 profile flags=0x01；20B header + 12B tail + CRC32；encoder 为 begin/push_row/finish 流式接口，adapter 在整图计时调用内逐行 push；growable malloc/realloc sink | C++17 scalar，无 SIMD 开关 | RGB24（0x11）；W/H<=1<<24；无 RGBA/I420/YUVA |
| r08_yuv8 | R8 主实现（I420 专用） | `yuv8/src/yuv8_codec.hpp` | encodeI420/decodeI420；默认 `CodecLimits`（max_dimension=65536，max_raw_bytes=256MiB）；flags=0；20B header + 12B tail + CRC32；growable sink；CodecError 转非零返回 | C++20 scalar，无 SIMD 开关 | I420（0x44）；无 RGB/RGBA/YUVA；W/H<=65536 且 raw<=256MiB |
| r09_c99ref | R9 主实现 | `c99ref/qoi_next.h`（`QOI_NEXT_IMPLEMENTATION`） | legacy QNRG/QNA9/QNY9；C99；colorspace=0；flags：RGB/RGBA=0，I420=`YUV9_DEFAULT(7)`，YUVA420P=0；decode `out_format=KEEP`；whole-image malloc API | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；RGB/RGBA<=1<<24；I420/YUVA<=65536 且 raw<=256MiB；legacy 容器，不是 QNC2 |
| r10_c99ref10 | R10 主实现 | `c99ref10/qoi_next.h` | QNC2；int-return whole-image malloc API；flags：RGB/RGBA/I420=0，YUVA420P=`ROW_RUN(1)`、layoutflags 0x0D；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r11_c99ref11 | R11 主实现 | `c99ref11/qoi_next.h` | QNC2；flags：RGB24=0x00、RGBA32=0x24、I420=0x01、YUVA420P=0x15；desc.flags：YUVA420P=ROW_RUN(1)，其余 0；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r12_c99ref12 | R12 主实现 | `c99ref12/qoi_next.h` | QNC2；flags 同 R11（0x00/0x24/0x01/0x15）；desc.flags：仅 YUVA420P=ROW_RUN(1)；colorspace=0；decode KEEP；whole-image malloc | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536；源码注释为 798 counted/800 预算 |
| r13_copy799 | R13 主实现 | `copy799/qoi_next.h` | QNC2；flags 同 R12；仅 RGBA32 增加短 RUN→COPY_UP 编码策略（解码器不变）；其余布局编码输出与 c99ref12 相同；colorspace=0；decode KEEP | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536 |
| r14_c99ref14 | R14 主实现 | `c99ref14/qoi_next.h` | QNC2；四布局 flags 同 R12/R13；包含 copy799 E；源码支持八格式（+I422/YUVA422P/I444/YUVA444P），但 ABI/固定数据集只测四布局 | C99 scalar，无 SIMD 开关；gcc `-O2 -std=c99` | RGB24/RGBA32/I420/YUVA420P（0xFF）；W/H 1..65536；新四布局不在本 master 对照内 |
| upstream_qoi | upstream 基线 | `third_party/qoi.h` | public `qoi_encode`/`qoi_decode`；channels 3/4；sRGB（colorspace=0）；每次调用 malloc | C 参考实现 | RGB24/RGBA32（0x33） |
| upstream_qoy | upstream 基线 | `third_party/qoy.h` | public `qoy_encode`/`qoy_decode`；`QOY_FORMAT_YCBCR420A`；I420=3 通道、YUVA420P=4 通道；sRGB；planar↔原生 2×2 块转换及临时 malloc/free 在计时调用内（布局端到端） | C 参考实现 | I420/YUVA420P（0xCC）；不测 prepare/core 模式 |

说明：上表中的 mask 为本次 `env.txt` 记录的 `qnb_mask()`（bit0..3 编码、bit4..7 解码，四布局均对称）。除表中说明外，R1–R8 的 `qnb_info` 与对应 adapter 的配置一致；R9–R14 的 `qnb_info` 与 C99 header 的 flags 约定一致。

## 3. 格式语义差异：只能做同布局实现成本对照

- **各轮码流不是同一种格式**。R1 是 prototype 自有格式；R2–R4 是 tiers/lean 族实验格式（R2 flags 0x400|dict|DIFF2；R3/R4 0x400 族 + mask<<12）；R5 alpha 与 R6 integrate-alpha 使用各自的 policy/tier mask（R6 是 canonical QNXC 头 0x80000000|mask）；R7 rate8 是 block8 + 32B 头/CRC；R8 rgb8 与 yuv8 是两套独立流（20B 头 + 12B 尾 + CRC）；R9 是 legacy QNRG/QNA9/QNY9；R10+ 是 QNC2，其中 R10 的 RGBA layoutflags 为 0x04、I420 为 0x01、YUVA（ROW_RUN）为 0x0D，而 R11 起 RGBA=0x24、I420=0x01、YUVA（ROW_RUN）=0x15。这些码流不能互相解码，也不能当作同一格式的不同实现版本。
- **跨轮变化混合了格式/语法变化与实现成本变化**。例如 R9→R10 同时发生 legacy→QNC2 容器切换与 flags 语义变化（R9 I420 flags=7、YUVA flags=0；R10+ I420 flags=0x01、YUVA ROW_RUN/0x15）；R10→R11 的 RGBA flags 从 0x04 变为 0x24、YUVA 从 0x0D 变为 0x15。`master-all-deltas.md` 中的比值只回答“同布局同操作下，本次实现 A 相对实现 B 的吞吐成本”，不是压缩率等价条件下的纯算法收益。
- **早期轮次受约束不同，不能与后期格式的压缩率混为一谈**。R1–R8 的语法/容器/档位策略（R2 TIERS_FULL，R3–R6 policy 2_4_5 / tier mask 0x0D，R7 W8/GW8，R8 的 RGB8/YUV8 分离）与 R9–R14 的 C99/QNC2 规则不同；各轮的 `bpp` 只描述该轮自己码流的字节/像素，不能直接当成同等语法能力下的压缩效率排序。
- **轨迹跨实现谱系**。R1–R6 主要是 C++ 旧轮实现；R7 是 rate8；R8 是 rgb8/yuv8 两套布局专用实现；R9 才引入四布局 C99 c99ref（legacy 容器），之后 R10–R14 是 QNC2 的正式 C99 谱系。R08→R09、R09→R10 的相邻跨度不是同一实现的局部微优化，回退分析时必须结合容器/语法/实现谱系一起看。
- **R2–R4 与 R5–R7 的布局覆盖本身有缺口**：R2–R4 只有 RGB24/I420，无 RGBA32/YUVA420P；R7 也只有 RGB24/I420；R8 拆成 rgb8（RGB24）与 yuv8（I420）；因此主轨迹只在“两插件都支持”的布局单元格上配对（见 `pairwise_rounds.csv` 的布局交集），不能把缺失布局视为性能 0 或插值。
- **SIMD 变体未混入主 label**：R3/R4 主 label 的 decode 为 SCALAR，`*_simd` 补充变体未纳入 master run；R4 的 hot-loop 改动在可选的 SIMD 解码路径，主 label 不适合单独度量那部分收益。R5/R6 主 label decode 同样为 SCALAR。C99 主实现为标量 C99，R7/R8 为标量 C++。
- **布局/操作不可横向混比**：MB/s 的分母是各布局 raw 字节（RGB24=3B/px、RGBA32=4B/px、I420≈1.5B/px、YUVA420P≈2.5B/px），且各布局数据集项数/分辨率不同；只能比较同布局同 op 的比值。`bpp` 是全布局 item 汇总，受多个 item 尺寸构成影响；上表的限制/布局支持必须先读。
- **统计解释**：7 个 round 的配对 bootstrap CI 只反映本次 run 内的 round 抽样波动（且固定 seed、2000 次重采样、percentile），不能覆盖跨 run 频率/负载/温度变化，也不代表对代码改动的因果推断；`cycles/B` 未按 `time_enabled`/`time_running` 缩放，只作近似参考。
- **观察到的吞吐下降不等于必然由该轮预期改动引起**：某些轮次预期只改变某一布局的编码（例如 R13 copy799 仅改 RGBA32 的短 RUN→COPY_UP 编码策略、解码器不变），但共享 C99 实现/编译布局仍可能在 I420/YUVA 解码上出现系统性差异；本报告把 `pairwise_rounds.csv` / `master-all-deltas.md` 的比值记为该 run 内的实现吞吐观测，不把未改动路径上的差异直接归因于算法改动。

## 4. 实测覆盖与核对

- 本次 run：`verify.csv` 380 行全部 `status=ok` 且 `encode_ok=decode_ok=roundtrip_ok=1`；`stream_sizes.csv` 380 行；`raw_samples.csv` 728 行（104 jobs × 7 rounds）；`env.txt` 记录 `plugin_count=18`、`dataset.items=29`、`dataset.raw_bytes=64503286`、`rounds=7`、`target_ms=120`、`warmup_ms=150`、`seed=20261229`、`hw_available=1`。
- 布局项数：RGB24=7、RGBA32=7、I420=8、YUVA420P=7，合计 29；52 个 plugin×layout 组合（9 个四布局 label = 36；5 个 RGB/I420 label = 10；r08_rgb8/r08_yuv8 = 2；upstream 4；合计 52），每个组合每轮 2 个 op（encode/decode）共 104 jobs。
- 每个 sample 的 `seed=20261229`、`target_ms=120`、`cpu=6`、`hw_ok=1`；每个 `(plugin, layout, op)` 覆盖 round 0..6 共 7 个样本。
- 单 run 证据：`results/master-all/driver.log` 只有一条最终 `measurement done` 汇总行；`run_before.txt`/`run_after.txt` 记录同一 out_dir；全部 `verify.csv`/`stream_sizes.csv`/`raw_samples.csv` 由同一次 driver 输出。
- 自查脚本 `adapters/master/check_master.py` 输出 `results/master-all/selfcheck.txt`：核对 verify 380 行全 ok、18 labels、380 行 stream_sizes、728 行 raw_samples、104 jobs、29 items/64,503,286 B、728/728 `hw_ok=1`/`cpu=6`/`seed=20261229`/`target_ms=120`，`errors=0`。
- 本 master 汇总未修改 template、manifests、任何已有源码或其他组结果；未执行 git add/commit。

## 5. 文件

- 结果：`research/qoi-next/bench-rounds/results/master-all/{verify.csv,stream_sizes.csv,raw_samples.csv,env.txt,driver.log,run_before.txt,run_after.txt,summary.json,summary.csv,pairwise_rounds.csv,round_primary_table.csv,selfcheck.txt}`
- 报告：`reports/master-all.md`（analyze.py 生成，含相对 upstream 与完整统计）、`reports/master-all-deltas.md`（同 run 配对跨轮对照）、`reports/master-all-notes.md`（本备注）
- 脚本：`research/qoi-next/bench-rounds/adapters/master/pairwise_rounds.py`、`adapters/master/round_primary_table.py`、`adapters/master/check_master.py`（运行证据与启动脚本在 ignored `bin/qoi-next-research/build-bench-rounds/groups/master/`）
