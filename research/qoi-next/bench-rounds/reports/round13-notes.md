# 第 13 轮（copy799）实测备注

## 1. 插件归属与配置

正式结果目录 `research/qoi-next/bench-rounds/results/rounds13-14/` 是第 13 轮、第 14 轮与第 12 轮基线的**同一次 run**（同一 driver 进程、随机交错、按 round 配对）。`r13_*` 属于第 13 轮，`r14_*` 属于第 14 轮，`r12_baseline` 是第 12 轮基线对照，`upstream_*` 是模板固定上游基线。

| label | 轮次/角色 | 实现源文件 | 适配器源文件 | 支持布局 | 配置（encode/decode） |
|---|---|---|---|---|---|
| r13_copy799 | 第 13 轮主实现 | `research/qoi-next/copy799/qoi_next.h` | `adapters/round13/r13_copy799.c` | 四布局全支持：RGB24/RGBA32/I420/YUVA420P（mask=0xFF） | colorspace=0；desc.flags：RGB24=0、RGBA32=0、I420=0、YUVA420P=QOI_NEXT_ROW_RUN(1)；decode out_format=QOI_NEXT_KEEP，并校验流头 w/h/format；整图 malloc 输出，`qnb_free`=free |
| r13_geom13 | 第 13 轮可选原型（本次已测，非正式） | `research/qoi-next/geom13/proto/qoi_next.h` | `adapters/round13/r13_geom13.c` | 头文件 8 格式；ABI 仅暴露旧四布局（mask=0xFF） | 同上；新四布局 N/A |
| r12_baseline | 第 12 轮基线对照 | `research/qoi-next/c99ref12/qoi_next.h` | `adapters/round13/r12_baseline_c99ref12.c` | 四布局（mask=0xFF） | 同上 |
| r14_c99ref14 | 第 14 轮（对端轮次，同 run 对照） | `research/qoi-next/c99ref14/qoi_next.h` | `adapters/round14/r14_c99ref14.c` | 头文件 8 格式；ABI 仅旧四布局（mask=0xFF） | 同上 |
| upstream_qoi | 固定上游 | `third_party/qoi.h`（`template/plugins/upstream_qoi.c`） | 模板固定插件 | RGB24/RGBA32（mask=0x33） | public `qoi_encode`/`qoi_decode`，channels=3/4，colorspace=QOI_SRGB(0)，每次调用 malloc |
| upstream_qoy | 固定上游 | `third_party/qoy.h`（`template/plugins/upstream_qoy.c`） | 模板固定插件 | I420/YUVA420P（mask=0xCC） | QOY_FORMAT_YCBCR420A，colorspace=QOY_COLORSPACE_SRGB(0)；planar↔原生 2×2 块布局转换与临时缓冲在计时调用内（布局端到端口径） |

支持布局说明：`r13_copy799` 对固定 29 项数据集的四种布局全部支持，无 N/A。`r13_geom13`/`r14_c99ref14` 头文件中新增的 I422/YUVA422P/I444/YUVA444P 不在 bench ABI（只有 0..3）与固定 29 项数据集中，未测（N/A）。

## 2. 环境、工具链与运行

- 实测日期：2026-12-29 02:32:38–02:34:06 +08:00（UTC 2026-12-28 18:32:38–18:34:06；driver env timestamp_utc=2026-12-28T18:33:22Z）。
- 环境：WSL2，kernel 6.18.58.1-microsoft-standard-WSL2 x86_64，hostname Desktop-ZgblKylin，CPU Intel(R) Core(TM) i9-9900K @ 3.60GHz，nproc=16；计时 pin CPU6（`taskset -c 6` + driver `sched_setaffinity`），`run_bench.sh` 用 `flock -x bench.lock` 串行。
- 工具链：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10；driver 构建时间 Dec 29 2026 02:27:56（`g++ -O2 -std=c++14 -Wall -Wextra driver.cpp -ldl`）；upstream 插件为模板 `build_upstream.sh` 产物（`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra`）。
- 负载快照：运行前 loadavg=2.10 0.99 0.65，运行后=2.29 1.32 0.80（其他 agent 在并行构建/分析；计时锁内只有本 run 在 CPU6 计时，但主机/内存带宽噪声仍在）。
- 校验与参数：`check_manifest.py` 通过（items=29，raw_bytes=64,503,286，7/7/8/7）；ROUNDS=5，TARGET_MS=100，WARMUP_MS=100，SEED=20261229；硬件计数可用（`perf_event_open` PERF_TYPE_HARDWARE instructions+cycles，exclude_kernel=1，exclude_hv=1；hw_ok_samples=200/200）。

编译命令（全部 C99 标量，`-O2 -std=c99`；**未加 `-march=native`，未加 `-mavx2`/`-mssse3` 等任何 ISA 开关**；实现源码无 SIMD intrinsics）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
CFLAGS="-O2 -std=c99 -fPIC -shared -Wall -Wextra"
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref12 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r12_baseline_c99ref12.so \
  research/qoi-next/bench-rounds/adapters/round13/r12_baseline_c99ref12.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/copy799 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_copy799.so \
  research/qoi-next/bench-rounds/adapters/round13/r13_copy799.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/geom13/proto \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_geom13.so \
  research/qoi-next/bench-rounds/adapters/round13/r13_geom13.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref14 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r14_c99ref14.so \
  research/qoi-next/bench-rounds/adapters/round14/r14_c99ref14.c
```

（构建脚本：ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/build_plugins.sh`。）

运行命令：

```bash
ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh \
  research/qoi-next/bench-rounds/results/rounds13-14 \
  upstream_qoi=$PWD/bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoi.so \
  upstream_qoy=$PWD/bin/qoi-next-research/build-bench-rounds/plugins/upstream_qoy.so \
  r12_baseline=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r12_baseline_c99ref12.so \
  r13_copy799=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_copy799.so \
  r13_geom13=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_geom13.so \
  r14_c99ref14=$PWD/bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r14_c99ref14.so
```

## 3. 第 13 轮改动与码流

- `copy799/qoi_next.h` 相对 `c99ref12/qoi_next.h` 的源码 diff 集中在 RGB/RGBA 编码器：`qn_run_put` 增加 copy 参数（RGBA 短 run ≤3 时改发 3×run 位的 COPY_UP 模式 0x1FF），`qn_rgb_put` 的 8 像素组成本统计与 `up` 判断重构（RGBA 且上像素相同才启用短 run copy）；容器辅助函数（layoutflags 表、format 检查）行为不变。**解码器源码（qn_get/qn_rgb_get/qn_yuv_get）与 c99ref12 相同**，wire format 不变。
- 码流实测（29 项汇总）：RGB24 5,636,732 B（bpp 5.3733）、I420 3,803,167 B（2.6827）、YUVA420P 367,118 B（0.6129）与 `r12_baseline` 逐项完全一致；**RGBA32 由 329,255 B 降到 325,177 B（−4,078 B，−1.24%；bpp 1.0194→1.0068），7 项全部变小**。
- `r13_geom13` 四布局码流与 r12 完全一致（RGBA 329,255 B，不含 copy799 E）；`r14_c99ref14` 四布局码流与 r13_copy799 完全一致（含 RGBA 325,177 B）。
- 上游码流对照：upstream_qoi RGB24 6,440,631 B（bpp 6.1396）、RGBA32 515,474 B（1.5960）；upstream_qoy I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。

## 4. 验证结果

- `verify.csv` 共 **145 行，全部通过**（status=ok、encode_ok=1、decode_ok=1、roundtrip_ok=1）；每项执行 encode → decode → 与 raw 字节 memcmp 回环。
- 分行数：r13_copy799 29、r13_geom13 29、r12_baseline 29、r14_c99ref14 29、upstream_qoi 14、upstream_qoy 15。
- `raw_samples.csv` 200 行（40 job × 5 round），全部 cpu=6、seed=20261229、target_ms=100、hw_ok=1；`stream_sizes.csv` 145 行。

## 5. 第 13 轮 vs 上游（同 run，按 round 配对 MB/s 比值中位数）

| 布局 | 操作 | upstream median MB/s | r13_copy799 median MB/s | 相对 upstream | 95% bootstrap CI | 更快轮数 |
|---|---|---:|---:|---:|---|---:|
| RGB24 | encode | 374.49 | 82.74 | 0.207× | 0.196–0.233 | 0/5 |
| RGB24 | decode | 571.51 | 123.57 | 0.219× | 0.182–0.240 | 0/5 |
| RGBA32 | encode | 829.56 | 284.81 | 0.326× | 0.262–0.370 | 0/5 |
| RGBA32 | decode | 1778.52 | 480.76 | 0.291× | 0.233–0.306 | 0/5 |
| I420 | encode | 363.66 | 49.22 | 0.134× | 0.121–0.147 | 0/5 |
| I420 | decode | 420.97 | 60.60 | 0.122× | 0.098–0.149 | 0/5 |
| YUVA420P | encode | 712.78 | 236.12 | 0.340× | 0.266–0.543 | 0/5 |
| YUVA420P | decode | 777.14 | 533.99 | 0.683× | 0.592–0.770 | 0/5 |

可选 `r13_geom13` 的相对 upstream 倍率（enc/dec）：RGB24 0.215/0.196，RGBA32 0.338/0.262，I420 0.137/0.140，YUVA420P 0.312/0.741；与 r12/copy799 同量级。

## 6. 组内对比（同 run，按 round 配对）

| 布局 | 操作 | r12_baseline median | r13_copy799 median | r13_copy799 / r12 配对中位 | r14_c99ref14 median | r14 / r13_copy799 配对中位 |
|---|---|---:|---:|---:|---:|---:|
| RGB24 | encode | 89.03 | 82.74 | 0.960× | 80.64 | 0.978× |
| RGB24 | decode | 114.40 | 123.57 | 1.061× | 135.27 | 1.111× |
| RGBA32 | encode | 287.83 | 284.81 | 0.926× | 285.28 | 1.070× |
| RGBA32 | decode | 464.91 | 480.76 | 1.087× | 446.70 | 1.001× |
| I420 | encode | 54.70 | 49.22 | 0.998× | 44.82 | 0.942× |
| I420 | decode | 68.34 | 60.60 | 0.882× | 86.69 | 1.524× |
| YUVA420P | encode | 211.30 | 236.12 | 1.141× | 239.38 | 0.987× |
| YUVA420P | decode | 510.85 | 533.99 | 1.038× | 741.89 | 1.399× |

- **第 13 轮 vs 第 12 轮（copy799 的编码策略改动）**：唯一确定的码流收益是 RGBA32 −4,078 B（−1.24%）；**编码吞吐未观察到收益**：RGBA32 encode 配对中位 0.926×（5 轮中 0 轮更快，单轮 0.917–1.108；原始中位数 284.81 vs 287.83 MB/s，−1.0%），其余三布局码流逐字节一致、吞吐差在噪声量级（RGB24 enc 0.960×/dec 1.061×；I420 enc 0.998×/dec 0.882×；YUVA420P enc 1.141×/dec 1.038×）。
- **需注明的异常**：copy799 与 c99ref12 的 I420 解码源码相同，但 r13_copy799/r12_baseline 的 I420 decode 配对中位 0.882×（5 轮均 <1，0.705–0.962），复测亦为 0.890×，方向一致而源码无差异；推断为编译后代码布局/对齐或测量系统差异，不能确认是算法回退，也不能忽略。YUVA420P encode 1.141× 未在复测中出现（复测 1.033×），不作为增益结论。
- **与第 14 轮（对端轮次）差异**：`r14_c99ref14` 在同 run 中编码吞吐与 r13 接近，解码明显更快（r14/r13_copy799：I420 decode 1.524×、YUVA420P decode 1.399×、RGB24 decode 1.111×、RGBA32 decode 1.001×）；相对 r12 的配对中位：RGB24 dec 1.135×、RGBA32 dec 1.090×、I420 dec 1.366×、YUVA420P dec 1.352×。该差异与 c99ref14 的 minimal `qn_get`（按需读字节）及 YUV 几何参数化一致，但本报告只陈述同 run 实测差异，不据此做因果归因之外的性能承诺。

## 7. 复测核对（不计入正式汇总，仅用于判断方向性）

- 同配置再跑一次，输出到 ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/repro13-14/`（2026-12-29 02:35:04–02:36:38 +08:00，loadavg 2.65→2.56；verify 145 行全部 ok，200 样本，hw_ok 200/200）。
- 复测的 r13_copy799/r12 配对中位：RGB24 enc 1.074×/dec 0.965×；RGBA32 enc 0.960×/dec 0.952×；I420 enc 0.963×/dec 0.890×；YUVA420P enc 1.033×/dec 0.893×。
- 复测的 r14/r12 配对中位：RGB24 enc 0.986×/dec 1.044×；RGBA32 enc 0.976×/dec 1.187×；I420 enc 0.880×/dec 1.332×；YUVA420P enc 0.977×/dec 1.431×。
- 跨 run 同一 plugin×layout×op 的中位吞吐可漂移（例如 r14 RGBA32 decode 446.70 vs 519.4 MB/s、r13 YUVA420P decode 533.99 vs 449.4、upstream_qoi RGBA32 decode 1778.52 vs 1562.0），**单次 run 小于约 20% 的差异不应过度解读**。两轮复测方向一致的点：r14 的 I420/YUVA420P（以及较弱地 RGB24）解码更快；r13 的 I420 decode 略慢；r13 RGBA32 编码没有更快。

## 8. 限制与异常

- 单线程、纯标量 C99（gcc -O2 -std=c99）；无 SIMD、无 `-march=native`。upstream_qoi/upstream_qoy 为模板固定插件；upstream_qoy 计时内含 planar↔2×2 块布局转换与临时缓冲（模板约定的布局端到端口径），与直接接收平面 raw 的 C99 插件口径不同，倍率按模板定义解读。
- 仅测 public 整图 API：encode/decode 输出在计时调用内由插件 malloc/realloc 分配，调用方 `qnb_free`（free）释放；不测预分配/workspace/流式模式。decode 统一 `out_format=QOI_NEXT_KEEP` 并校验流头 w/h/format 与输出字节数。
- 硬件计数可用（hw_ok 200/200），但 instr/B、cycles/B 取 `hw_ok=1` 样本中位，包含计时窗口内 free/时钟/harness 开销，且未按 time_enabled/time_running 缩放，仅作近似参考。
- 噪声：本次 run loadavg 2.1→2.3（其他 agent 并行构建/分析）；40 个 job 的 CV% 范围 3.85–25.14（r13_copy799 4.07–16.19，r13_geom13 3.85–25.14，r12_baseline 6.53–18.96，r14_c99ref14 3.73–15.85，upstream_qoi 6.56–12.14，upstream_qoy 6.42–20.31）。仅 5 轮，95% bootstrap CI 只反映本次 run 内按 round 重采样波动，不含跨 run 方差。
- 全部数字来自本次实测（`results/rounds13-14/` 与补充复测 `groups/g7/repro13-14/`），未引用任何历史报告中的性能数字。
- 未测项：`stream13/stream13_codec.hpp`（C++14 流式工程层，需按行 push/feed 与显式 workspace 包装，不是整图公共 API；任务说明为可选）；geom13 与 c99ref14 的新四布局（I422/YUVA422P/I444/YUVA444P）ABI/数据集未覆盖（N/A）；perf14 构建期工程变体未纳入。
