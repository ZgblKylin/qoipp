（第 9–10 轮整组 notes；全部数字来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；单线程 driver 固定 CPU6（`taskset -c 6` + `sched_setaffinity`）；`flock -x` 串行计时；gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：一次 run 内含全部 6 个插件 + 2 个固定 upstream 插件；`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 校验通过；`hw_available=1`，150/150 样本 `hw_ok=1`；loadavg 2.06→2.69。
- **标签→轮次/角色**：
  - `r09_c99ref` — 第 9 轮**主实现**，`research/qoi-next/c99ref/qoi_next.h`，四布局，mask `0xFF`。
  - `r09_yuv9` — 第 9 轮可选 C++ 分布局对照，`research/qoi-next/yuv9/src/yuv9_codec.hpp`，仅 I420，mask `0x44`。
  - `r09_alpha9` — 第 9 轮可选 C++ 分布局对照，`research/qoi-next/alpha9/alpha9_buffers.hpp`（+`qn_rgba9.hpp`/`qn_yuva9.hpp`），仅 RGBA32/YUVA420P，mask `0xAA`。
  - `r10_c99ref10` — 第 10 轮**主实现**，`research/qoi-next/c99ref10/qoi_next.h`，四布局，mask `0xFF`。
  - `upstream_qoi` — 上游 `third_party/qoi.h`，RGB24/RGBA32，mask `0x33`（模板预构建）。
  - `upstream_qoy` — 上游 `third_party/qoy.h`，I420/YUVA420P，mask `0xCC`（模板预构建，布局端到端）。

### B. 配置、编译与适配摘要
- **第 9 轮 `r09_c99ref`**：legacy 容器（QNRG v1/QNA9 v1/QNY9 v2）；`desc.colorspace=0`；I420 `flags=QOI_NEXT_YUV9_DEFAULT(7)`，RGB/RGBA/YUVA420P `flags=0`；encode `qoi_next_encode(raw,&d,&n)` 返回 malloc 指针；decode `qoi_next_decode(stream,size,&d,QOI_NEXT_KEEP)`；`qnb_free=free`。编译：`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref -o bin/.../groups/g5/plugins/r09_c99ref.so research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c`。纯标量，无 SIMD/ISA 开关。
- **第 10 轮 `r10_c99ref10`**：QNC2 容器；`desc.colorspace=0`；RGB/RGBA/I420 `flags=0`，YUVA420P `flags=QOI_NEXT_ROW_RUN(1)` → layoutflags `0x0D`（正式 ROWRUN 配置，依据 `c99ref10/qoi_next.h` 头注释与 `c99ref10/REPORT.md` §2.5/§3；`qnref.c` 只对 `yuvar` 设置该 flags）；encode `qoi_next_encode(raw,&d,&out,&size)` 返回 int 并 malloc 输出；decode `qoi_next_decode(stream,size,&d,QOI_NEXT_KEEP,&out)`；`qnb_free=free`。编译：`gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref10 -o bin/.../groups/g5/plugins/r10_c99ref10.so research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c`。纯标量，无 SIMD/ISA 开关。
- **可选 `r09_yuv9`**：`encodeI420(w,h,flags=7,RowSource&,ByteSink&)` / `decodeI420(stream,size,ByteSink&)`（QNY9 v2，仅 I420）；C++17（头文件使用 `inline constexpr` 变量；原 `run_all.sh` 用 C++20，C++17 可编译；非 SIMD）；编译：`g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv9/src -o bin/.../groups/g5/plugins/r09_yuv9.so research/qoi-next/bench-rounds/adapters/round09/r09_yuv9.cpp`。
- **可选 `r09_alpha9`**：`encode_rgba9_buffer`/`decode_rgba9_alloc`、`encode_yuva9_buffer`/`decode_yuva9_alloc`（QNA9 v1 legacy，固定 ALPHA flags）；仅 RGBA32/YUVA420P；C++14 `-DNDEBUG`（与 `alpha9/build.sh` 一致）；编译：`g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha9 -o bin/.../groups/g5/plugins/r09_alpha9.so research/qoi-next/bench-rounds/adapters/round09/r09_alpha9.cpp`。
- **统一 ABI/计时口径**：均为 public 整图 API；输出由插件 malloc、调用方在计时内 `qnb_free` 释放；不使用调用方预分配缓冲。C99 两实现直接返回 malloc 缓冲；yuv9/alpha9 在计时内用 vector 包装并拷贝到 malloc 输出（适配层开销计入）。无 policy/dict/unpack 选项；flags 选择如上。
- **上游口径**：`upstream_qoi` RGB24/RGBA32 colorspace=0；`upstream_qoy` I420/YUVA420P colorspace=0，布局端到端（计时内 planar↔QOY 原生 2×2 块布局转换 + 临时 malloc/free）。

### C. 验证与运行完整性
- `verify.csv` **109** 行全部 `status=ok`（encode_ok=decode_ok=roundtrip_ok=1）：r09_c99ref 29/29（RGB 7、RGBA 7、I420 8、YUVA 7）；r09_yuv9 8/8（I420）；r09_alpha9 14/14（RGBA 7、YUVA 7）；r10_c99ref10 29/29（四布局）；upstream_qoi 14/14；upstream_qoy 15/15。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log`、`summary.json/csv`、`REPORT.md` 均在 `results/rounds09-10/`。`analyze.py` 三次调用均输出 `verify OK: rows=109; labels=6/6; summary rows=30`。

### D. 整组同 run 结果（median MB/s；括号内为相对 upstream 的配对中位倍率）
| 布局 | 实现 | encode MB/s (×upstream) | decode MB/s (×upstream) | stream bytes | bpp |
|---|---|---:|---:|---:|---:|
| RGB24 | upstream_qoi | 336.75 (1.000) | 528.02 (1.000) | 6,440,631 | 6.1396 |
| RGB24 | r09_c99ref | 82.31 (0.250) | 97.44 (0.194) | 5,636,865 | 5.3734 |
| RGB24 | r10_c99ref10 | 71.76 (0.200) | 101.33 (0.186) | 5,636,732 | 5.3733 |
| RGBA32 | upstream_qoi | 805.50 (1.000) | 1434.65 (1.000) | 515,474 | 1.5960 |
| RGBA32 | r09_c99ref | 205.93 (0.253) | 405.17 (0.287) | 413,307 | 1.2797 |
| RGBA32 | r10_c99ref10 | 241.69 (0.318) | 349.62 (0.246) | 402,285 | 1.2456 |
| RGBA32 | r09_alpha9 | 280.03 (0.356) | 674.68 (0.446) | 413,307 | 1.2797 |
| I420 | upstream_qoy | 288.94 (1.000) | 421.09 (1.000) | 4,676,288 | 3.2986 |
| I420 | r09_c99ref | 49.25 (0.156) | 49.57 (0.120) | 3,803,319 | 2.6828 |
| I420 | r10_c99ref10 | 41.72 (0.134) | 52.91 (0.122) | 3,803,167 | 2.6827 |
| I420 | r09_yuv9 | 48.64 (0.137) | 77.84 (0.185) | 3,803,319 | 2.6828 |
| YUVA420P | upstream_qoy | 530.42 (1.000) | 667.62 (1.000) | 416,389 | 0.6952 |
| YUVA420P | r09_c99ref | 173.74 (0.324) | 312.31 (0.513) | 483,053 | 0.8065 |
| YUVA420P | r10_c99ref10 | 223.98 (0.422) | 367.93 (0.540) | 385,226 | 0.6431 |
| YUVA420P | r09_alpha9 | 179.60 (0.308) | 556.82 (0.801) | 483,053 | 0.8065 |

- 所有 qoi-next 插件的全部布局/操作均慢于上游（倍率中位 0.120–0.801，`faster_rounds=0/5`）；无任何布局/操作超过上游。上游 QOY 的 YUV 口径包含布局转换，且 qoi-next 为研究性标量实现，比较应强调同 run 内逐轮差异而非跨轮绝对数字。
- 码流方面：qoi-next 各实现 RGB/RGBA/I420 码流均小于上游；YUVA420P 上第 9 轮（r09_c99ref/r09_alpha9，483,053 B）大于上游 QOY（416,389 B），第 10 轮 ROWRUN（385,226 B）小于上游。

### E. 组内轮次/实现对比要点（同 run，点估计与逐轮配对胜出数）
- **r10_c99ref10 vs r09_c99ref（按布局/操作，逐轮 5 轮中 r10 更快轮数）**：
  - RGB24 encode 71.76 vs 82.31（中位比 0.799，r10 1/5 更快）→ 第 10 轮更慢；decode 101.33 vs 97.44（0.978，2/5）→ 混合。
  - RGBA32 encode 241.69 vs 205.93（1.150，5/5）→ 第 10 轮显著更快；decode 349.62 vs 405.17（0.810，1/5）→ 第 10 轮显著更慢。
  - I420 encode 41.72 vs 49.25（0.858，1/5）→ 第 10 轮更慢；decode 52.91 vs 49.57（1.062，3/5）→ 混合偏正。
  - YUVA420P encode 223.98 vs 173.74（1.302，5/5）→ 第 10 轮显著更快（对应 ROW_RUN 码流 −20.25%）；decode 367.93 vs 312.31（1.284，3/5）→ 正向但逐轮混合。
- **码流差异（r10 vs r9）**：RGB24 −133 B；RGBA32 −11,022 B（−2.67%）；I420 −152 B；YUVA420P −97,827 B（−20.25%）。
- **可选 C++ 对照 vs 第 9 轮 C99 主实现**：`r09_yuv9` I420 vs `r09_c99ref`：encode 48.64 vs 49.25（中位比 0.917，1/5，混合），decode 77.84 vs 49.57（1.551，5/5 更快），码流字节完全相同（3,803,319 B）。`r09_alpha9` vs `r09_c99ref`：RGBA32 encode 280.03 vs 205.93（1.309，5/5）、decode 674.68 vs 405.17（1.554，5/5）；YUVA420P encode 179.60 vs 173.74（0.997，2/5，混合）、decode 556.82 vs 312.31（1.692，5/5）；码流字节分别完全相同（RGBA 413,307 B、YUVA 483,053 B）。
- 结论：第 10 轮相对第 9 轮是**布局/操作相关**的混合变化（RGBA encode、YUVA encode 明确改善；RGB encode、RGBA decode、I420 encode 明确回退；其余混合）；不能概括为整体加速或整体回退。

### F. 限制与异常（整组）
- **非 SIMD**：四个插件全部纯标量（无 `-march=native`、无 ISA 开关）；C99 两实现用 `-std=c99`；`r09_yuv9` 因头文件 `inline constexpr` 变量用 C++17（原实现脚本用 C++20），`r09_alpha9` 用 C++14 `-DNDEBUG`。
- **配置覆盖有限**：第 9 轮 I420 仅测正式 flags=7（0..6 未测），YUVA flags 被实现忽略；第 10 轮 YUVA 仅测正式 ROWRUN 0x0D（baseline 0x05 未测），其余 flags=0；无 policy/dict/unpack/profile 变体。
- **适配层差异**：C99 主实现无额外拷贝；yuv9/alpha9 在计时内经过 vector 包装/拷贝，其速度包含适配层成本；所有插件输出均经 `qnb_free=free` 释放。
- **统计与噪声**：5 rounds、100 ms/sample，全部 label/布局/操作 CV 4.8%–19.5%；跨轮与可选对照为点估计 + 逐轮胜出数（非 bootstrap CI）；loadavg 2.06→2.69，虽计时 flock 串行在 CPU6，同机其它构建/任务仍可能带来波动；约 10% 以内差异不宜过度解读。
- **硬件计数**：可用（150/150 `hw_ok=1`），排除 kernel/hv 且包含 free/时钟等 harness 开销、未缩放，仅近似参考；无不可用异常。
- **数据集**：固定 29 项 manifest 尺寸，未覆盖奇数宽高/边界尺寸；报告复用同一 run，标题区分轮次/组仅为展示。
