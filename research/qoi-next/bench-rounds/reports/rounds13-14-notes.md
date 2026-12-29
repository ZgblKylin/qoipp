# 第 13–14 轮分组实测备注

## 1. 范围、归属与配置

正式结果目录 `research/qoi-next/bench-rounds/results/rounds13-14/` 为一次同 run 实测：六个插件（第 13 轮主实现 copy799、第 14 轮主实现 c99ref14、第 13 轮可选原型 geom13、第 12 轮基线 c99ref12、固定 upstream_qoi/upstream_qoy）在 driver 同一进程内随机交错计时，按 round 配对。

| label | 轮次/角色 | 实现源文件 | 适配器源文件 | 支持布局（ABI 0..3） | 配置 |
|---|---|---|---|---|---|
| r13_copy799 | 第 13 轮主实现 | `research/qoi-next/copy799/qoi_next.h` | `adapters/round13/r13_copy799.c` | 四布局：RGB24/RGBA32/I420/YUVA420P（mask=0xFF） | colorspace=0；desc.flags：RGB24/RGBA32/I420=0，YUVA420P=QOI_NEXT_ROW_RUN(1)；decode out_format=QOI_NEXT_KEEP + 流头校验；整图 malloc；C99 标量 |
| r14_c99ref14 | 第 14 轮主实现 | `research/qoi-next/c99ref14/qoi_next.h` | `adapters/round14/r14_c99ref14.c` | 头文件 8 格式；ABI 旧四布局（mask=0xFF） | 同上（任一 alpha YUV=ROW_RUN，其余=0）；decode KEEP；整图 malloc；C99 标量 |
| r13_geom13 | 第 13 轮可选原型（非正式） | `research/qoi-next/geom13/proto/qoi_next.h` | `adapters/round13/r13_geom13.c` | 头文件 8 格式；ABI 旧四布局（mask=0xFF） | 同上；新四布局 N/A |
| r12_baseline | 第 12 轮基线对照 | `research/qoi-next/c99ref12/qoi_next.h` | `adapters/round13/r12_baseline_c99ref12.c` | 四布局（mask=0xFF） | 同上 |
| upstream_qoi | 固定上游 | `third_party/qoi.h`（`template/plugins/upstream_qoi.c`） | 模板固定插件 | RGB24/RGBA32（mask=0x33） | public qoi_encode/qoi_decode；channels=3/4；colorspace=QOI_SRGB(0)；每次 malloc |
| upstream_qoy | 固定上游 | `third_party/qoy.h`（`template/plugins/upstream_qoy.c`） | 模板固定插件 | I420/YUVA420P（mask=0xCC） | QOY_FORMAT_YCBCR420A；colorspace=QOY_COLORSPACE_SRGB(0)；planar↔原生 2×2 块布局转换与临时缓冲含在计时调用内 |

支持布局：r13_copy799、r14_c99ref14、r13_geom13、r12_baseline 均支持固定 29 项数据集四布局；c99ref14/geom13 头文件新增的 I422/YUVA422P/I444/YUVA444P 不在 bench ABI 与数据集中，未测（N/A）。

## 2. 环境、工具链与运行

- 实测日期：2026-12-29 02:32:38–02:34:06 +08:00（UTC 2026-12-28 18:32:38–18:34:06；driver env timestamp_utc=2026-12-28T18:33:22Z）。
- 环境：WSL2 kernel 6.18.58.1-microsoft-standard-WSL2 x86_64；hostname Desktop-ZgblKylin；CPU Intel(R) Core(TM) i9-9900K @ 3.60GHz；nproc=16；计时 pin CPU6（taskset + driver sched_setaffinity）；`run_bench.sh` 以 `flock -x bench.lock` 串行。
- 工具链：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10；driver 构建时间 Dec 29 2026 02:27:56（`g++ -O2 -std=c++14 -Wall -Wextra driver.cpp -ldl`）；upstream 插件按模板 `gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra` 预构建。
- 负载：run_before loadavg=2.10 0.99 0.65；run_after=2.29 1.32 0.80（其他 agent 并行构建/分析；计时锁内只有本 run 在 CPU6 计时）。
- 校验：`check_manifest.py` 通过（items=29，raw_bytes=64,503,286，7/7/8/7）。
- 计时参数：ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229；硬件计数可用（perf_event_open instructions+cycles，exclude_kernel=1，exclude_hv=1；hw_ok_samples=200/200）。

编译命令（全部 C99 标量，`-O2 -std=c99`；**无 `-march=native`、无任何 `-mavx2`/`-mssse3` 等 ISA 开关**；实现源码无 SIMD intrinsics）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
CFLAGS="-O2 -std=c99 -fPIC -shared -Wall -Wextra"
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref12 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r12_baseline_c99ref12.so research/qoi-next/bench-rounds/adapters/round13/r12_baseline_c99ref12.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/copy799 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_copy799.so research/qoi-next/bench-rounds/adapters/round13/r13_copy799.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/geom13/proto \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r13_geom13.so research/qoi-next/bench-rounds/adapters/round13/r13_geom13.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I research/qoi-next/c99ref14 \
  -o bin/qoi-next-research/build-bench-rounds/groups/g7/plugins/r14_c99ref14.so research/qoi-next/bench-rounds/adapters/round14/r14_c99ref14.c
```

（构建脚本：ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/build_plugins.sh`；插件产物在 `groups/g7/plugins/`，文件名前缀 r12_/r13_/r14_ 唯一。）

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

## 3. 两轮改动与码流

- 第 13 轮 `copy799` vs c99ref12：源码 diff 集中在 RGB/RGBA 编码器（`qn_run_put` 增加 copy 参数；RGBA 短 run ≤3 且上像素相同时改发 COPY_UP；`qn_rgb_put` 组成本统计重构）；解码器源码与 c99ref12 相同，wire format 不变。
- 第 14 轮 `c99ref14` vs copy799：新增 8 格式 `qn_fmts` 表/几何参数化；包含 copy799 E；**解码位读取改为 minimal `qn_get`**（按 `(n+shift+7)/8` 只读所需字节）；旧四布局 payload 语法不变；新四布局未测（N/A）。
- 可选 `geom13`：c99ref12 的几何扩展原型（8 格式），旧四布局 profile 不变；RGBA32 不含 copy799 E。
- 码流实测（29 项汇总，bpp）：

| 布局 | raw bytes | r12_baseline | r13_copy799 | r14_c99ref14 | r13_geom13 | upstream |
|---|---:|---:|---:|---:|---:|---:|
| RGB24 | 25,176,552 | 5,636,732 (5.3733) | 5,636,732 (5.3733) | 5,636,732 (5.3733) | 5,636,732 (5.3733) | upstream_qoi 6,440,631 (6.1396) |
| RGBA32 | 10,335,248 | 329,255 (1.0194) | **325,177 (1.0068)** | **325,177 (1.0068)** | 329,255 (1.0194) | upstream_qoi 515,474 (1.5960) |
| I420 | 17,011,956 | 3,803,167 (2.6827) | 3,803,167 (2.6827) | 3,803,167 (2.6827) | 3,803,167 (2.6827) | upstream_qoy 4,676,288 (3.2986) |
| YUVA420P | 11,979,530 | 367,118 (0.6129) | 367,118 (0.6129) | 367,118 (0.6129) | 367,118 (0.6129) | upstream_qoy 416,389 (0.6952) |

括号内为 bpp（bits/pixel，按插件×布局汇总）。copy799 相对 r12 的唯一码流变化：RGBA32 7 项全部变小，合计 −4,078 B（−1.24%）；其余三布局逐项完全一致。c99ref14 四布局码流与 copy799 完全一致；geom13 四布局与 r12 完全一致。

## 4. 验证结果

- `verify.csv` **145 行全部通过**（status=ok、encode_ok=1、decode_ok=1、roundtrip_ok=1）；每项执行 encode→decode→与 raw 字节 memcmp 回环。分 label：r13_copy799 29、r14_c99ref14 29、r13_geom13 29、r12_baseline 29、upstream_qoi 14、upstream_qoy 15。
- `stream_sizes.csv` 145 行；`raw_samples.csv` 200 行（40 job × 5 round），全部 cpu=6、seed=20261229、target_ms=100、hw_ok=1。

## 5. 相对上游结果（同 run，按 round 配对 MB/s 比值中位数）

| 布局 | 操作 | upstream median MB/s | r13_copy799 median | r13 / upstream | r14_c99ref14 median | r14 / upstream |
|---|---|---:|---:|---:|---:|---:|
| RGB24 | encode | 374.49 | 82.74 | 0.207× | 80.64 | 0.202× |
| RGB24 | decode | 571.51 | 123.57 | 0.219× | 135.27 | 0.230× |
| RGBA32 | encode | 829.56 | 284.81 | 0.326× | 285.28 | 0.330× |
| RGBA32 | decode | 1778.52 | 480.76 | 0.291× | 446.70 | 0.273× |
| I420 | encode | 363.66 | 49.22 | 0.134× | 44.82 | 0.130× |
| I420 | decode | 420.97 | 60.60 | 0.122× | 86.69 | 0.194× |
| YUVA420P | encode | 712.78 | 236.12 | 0.340× | 239.38 | 0.314× |
| YUVA420P | decode | 777.14 | 533.99 | 0.683× | 741.89 | **0.938×** |

完整 95% CI、更快轮数、instr/B、cycles/B、CV% 见报告主表。仅 r14 的 YUVA420P decode 达到 2/5 轮快于 upstream_qoy（95% CI 0.829–1.006），其余项 0/5 轮更快。

## 6. 组内配对对比（同 run，按 round；r14/r13 分项数字）

| 布局 | 操作 | r13_copy799 / r12 | r14_c99ref14 / r12 | r14_c99ref14 / r13_copy799 |
|---|---|---:|---:|---:|
| RGB24 | encode | 0.960× | 0.894× | 0.978× |
| RGB24 | decode | 1.061× | 1.135× | 1.111× |
| RGBA32 | encode | 0.926× | 0.991× | 1.070× |
| RGBA32 | decode | 1.087× | 1.090× | 1.001× |
| I420 | encode | 0.998× | 0.927× | 0.942× |
| I420 | decode | 0.882× | 1.366× | 1.524× |
| YUVA420P | encode | 1.141× | 1.162× | 0.987× |
| YUVA420P | decode | 1.038× | 1.352× | 1.399× |

- **第 13 轮（copy799 vs r12）**：RGBA32 码流 −1.24%，但 RGBA32 编码吞吐未提升（配对 0.926×，0/5 轮更快；原始中位数 284.81 vs 287.83 MB/s）；其余布局码流逐项一致、吞吐差在噪声量级。需注明：I420 decode 0.882×（复测 0.890×）在两轮 run 中方向一致，而解码源码与 r12 相同，疑为代码布局/对齐效应，不能确认是算法回退。
- **第 14 轮（c99ref14）**：编码吞吐相对 r13 无一致方向（0.942–1.070×），I420 encode 相对 r12 偏低（0.927×，复测 0.880×），但编码路径无算法变化，需谨慎；**解码在 I420/YUVA420P/RGB24 上一致更快**（相对 r13：1.524×/1.399×/1.111×，相对 r12：1.366×/1.352×/1.135×），RGBA32 decode 基本持平（1.001× vs r13，1.090× vs r12），与 minimal `qn_get` 相符。
- **码流/算法改动**：copy799 与 c99ref14 的 RGBA32 码流都比 r12 小 1.24%；c99ref14 不改变旧四布局码流（与 copy799 相同）；性能收益/回退需按上述实测方向解读，不引用历史报告。

## 7. 复测核对（不计入正式汇总，仅用于判断方向性）

- 同配置再跑一次，输出到 ignored `bin/qoi-next-research/build-bench-rounds/groups/g7/repro13-14/`（2026-12-29 02:35:04–02:36:38 +08:00，loadavg 2.65→2.56；verify 145 行全部 ok，200 样本，hw_ok 200/200）。
- 复测配对中位（vs r12）：r13_copy799 RGB24 enc 1.074×/dec 0.965×、RGBA32 enc 0.960×/dec 0.952×、I420 enc 0.963×/dec 0.890×、YUVA420P enc 1.033×/dec 0.893×；r14_c99ref14 RGB24 enc 0.986×/dec 1.044×、RGBA32 enc 0.976×/dec 1.187×、I420 enc 0.880×/dec 1.332×、YUVA420P enc 0.977×/dec 1.431×。
- 复测 r14/r13_copy799：RGB24 enc 1.074×/dec 1.120×、RGBA32 enc 0.972×/dec 1.131×、I420 enc 0.937×/dec 1.497×、YUVA420P enc 0.928×/dec 1.585×。
- 跨 run 同一 plugin×layout×op 的中位吞吐可漂移（例：r14 RGBA32 decode 446.70 vs 519.4 MB/s；r13 YUVA420P decode 533.99 vs 449.4；upstream_qoi RGBA32 decode 1778.52 vs 1562.0）；**单次 run 小于约 20% 的差异不应过度解读**。两轮 run 方向一致：r14 的 I420/YUVA420P（以及较弱 RGB24）解码更快；r13 的 I420 decode 略慢；r13 RGBA32 编码无收益。

## 8. 限制与异常

- 纯标量 C99（gcc -O2 -std=c99），无 SIMD、无 `-march=native`、无 ISA 开关；仅测 public 整图 API（输出由插件在计时调用内 malloc/realloc，调用方 `qnb_free`=free；不测预分配/workspace/流式模式）；decode 统一 `out_format=QOI_NEXT_KEEP` 并校验流头 w/h/format 与输出字节数。
- upstream_qoi/upstream_qoy 为模板固定插件；upstream_qoy 计时内含 planar↔2×2 块布局转换与临时缓冲（模板约定），与直接接收平面 raw 的 C99 插件口径不同，倍率按模板定义解读。
- 硬件计数可用（hw_ok 200/200），instr/B、cycles/B 取 `hw_ok=1` 样本中位，包含计时窗口内 free/时钟/harness 开销，且未按 time_enabled/time_running 缩放，仅作近似参考。
- 噪声：本次 run loadavg 2.1→2.3（其他 agent 并行构建/分析）；40 个 job 的 CV% 范围 3.73–25.14（r13_copy799 4.07–16.19，r14_c99ref14 3.73–15.85，r13_geom13 3.85–25.14，r12_baseline 6.53–18.96，upstream_qoi 6.56–12.14，upstream_qoy 6.42–20.31）。仅 5 轮，95% CI 只反映 run 内按 round 重采样波动，不含跨 run 方差。
- 全部数字来自本次实测（`results/rounds13-14/` 与补充复测 `groups/g7/repro13-14/`），未引用任何历史报告中的性能数字。
- 未测项：`stream13/stream13_codec.hpp`（C++14 流式工程层，需按行 push/feed 与显式 workspace 包装，非整图公共 API；任务说明为可选）；geom13/c99ref14 的新四布局（I422/YUVA422P/I444/YUVA444P）ABI/数据集未覆盖（N/A）；perf14 构建期工程变体未纳入。
- 说明：本组报告的可选 geom13 只覆盖旧四布局（ABI 限制），其数值仅作第 13 轮原型对照，不作为正式 profile 结论。
