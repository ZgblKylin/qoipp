（第 10 轮 notes；以下数字均来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；driver 单线程、`sched_setaffinity` + `taskset -c 6` 固定 CPU6；`flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行计时。
- **工具链**：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10（analyze.py）；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，经 `template/run_bench.sh` 运行；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 路径/字节数/SHA-256 校验通过。
- **硬件计数**：`perf_event_open` 可用（`hw_available=1`，instructions+cycles，exclude_kernel=1、exclude_hv=1）；`raw_samples.csv` 150 行 = 30 jobs × 5 rounds，全部 `hw_ok=1`。
- **负载快照**：run_before loadavg 2.06 1.09 0.69 → run_after 2.69 1.68 0.97（其他 agent 的构建/任务与本次共享机器；计时本身由 flock 串行，仅 CPU6 上计时）。

| label | 归属轮次 | 角色 | 源文件 | 支持布局（mask） |
|---|---|---|---|---|
| `r10_c99ref10` | 第 10 轮 | **主实现** | `research/qoi-next/c99ref10/qoi_next.h` | RGB24/RGBA32/I420/YUVA420P（`0xFF`） |
| `r09_c99ref` | 第 9 轮 | 对端轮次主实现（本报告同 run 对照保留） | `research/qoi-next/c99ref/qoi_next.h` | 四布局（`0xFF`） |
| `r09_yuv9` | 第 9 轮 | 可选 C++ 分布局对照（同 run 对照保留） | `research/qoi-next/yuv9/src/yuv9_codec.hpp` | I420（`0x44`） |
| `r09_alpha9` | 第 9 轮 | 可选 C++ 分布局对照（同 run 对照保留） | `research/qoi-next/alpha9/alpha9_buffers.hpp`（含 `qn_rgba9.hpp`/`qn_yuva9.hpp`/`qn_qna9_common.hpp`） | RGBA32/YUVA420P（`0xAA`） |
| `upstream_qoi` | 上游基线 | 对照 | `third_party/qoi.h`（模板预构建插件） | RGB24/RGBA32（`0x33`） |
| `upstream_qoy` | 上游基线 | 对照 | `third_party/qoy.h`（模板预构建插件，布局端到端） | I420/YUVA420P（`0xCC`） |

### B. 第 10 轮实现、配置与编译
- **主实现 `r10_c99ref10`**：`research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c` 仅包含 `c99ref10/qoi_next.h`（`#define QOI_NEXT_IMPLEMENTATION`），实现 C ABI `qnb_mask=0xFF`（四布局 encode+decode）。整图 public API：`int r = qoi_next_encode(raw, &d, &out, &out_size)` 返回 malloc 输出；`int r = qoi_next_decode(stream, size, &d, QOI_NEXT_KEEP, &out)` 返回 malloc 原始像素；`qnb_free=free`；不使用调用方预分配缓冲。
  - **容器/配置**：QNC2（magic `QNC2` + 1B layoutflags + ULEB128 width/height + LSB-first payload + 4B CRC-32），`d.colorspace=0`。layoutflags：RGB24 `0x00`、RGBA32 `0x04`（RGBA10 64 表 + 17-bit 单次 hint 引用）、I420 `0x01`（flags7 平面块编解码）、YUVA420P `0x0D`（四平面 + ROW_RUN 行包络：0=CODED_ROW、10=REPEAT_RUN+gamma(n)、11=CONST_RUN+值+gamma(n)）。
  - **YUVA420P flags 选择依据**：`c99ref10/qoi_next.h` 头注释明确 `desc.flags=QOI_NEXT_ROW_RUN(1)` 选择 SYNTAX=1 ROWRUN（layoutflags `0x0D`），`c99ref10/REPORT.md` §2.5/§3 将其列为本轮纳入正式核心的候选/正式配置；`qnref.c` 的 CLI 仅对 `yuvar` 传 `QOI_NEXT_ROW_RUN`（`yuva` 为 0x05 baseline）。本适配器按 lead 指定的正式主配置对 YUVA420P 传 `QOI_NEXT_ROW_RUN`，并在 decode 后断言 `d.flags == QOI_NEXT_ROW_RUN`（其余布局 flags=0）；RGB/RGBA/I420 编码 `d.flags=0`（头文件说明非 YUVA 非 0 将返回 `ERR_FLAGS`）。
  - 编译（-O2，C99，纯标量，无 SIMD/ISA 开关）：
    ```
    gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref10 \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r10_c99ref10.so \
      research/qoi-next/bench-rounds/adapters/round10/r10_c99ref10.c
    ```
- **无 policy/dict/unpack/profile 选项**：`c99ref10` 只有 `width/height/format/colorspace/flags`；没有调用方缓冲/容量接口；无流式入口。W/H 限定 1..65536，超出返回 `ERR_LIMIT`；本 run 的 29 项均在范围内。
- **对端 `r09_c99ref`（同 run 对照）**：第 9 轮 C99 legacy 容器实现，四布局；I420 `flags=QOI_NEXT_YUV9_DEFAULT(7)`，RGB/RGBA/YUVA420P `flags=0`，`colorspace=0`，decode `QOI_NEXT_KEEP`。编译命令见第 9 轮 notes。
- **可选 `r09_yuv9`/`r09_alpha9`（同 run 对照）**：第 9 轮 C++ 分布局实现，`r09_yuv9` 仅 I420（flags=7，C++17），`r09_alpha9` 仅 RGBA32/YUVA420P（QNA9 v1，C++14 -DNDEBUG）；均为纯标量，具体见第 9 轮 notes。
- **上游基线**：`upstream_qoi` 为 `third_party/qoi.h` 的 RGB24/RGBA32（colorspace=0）；`upstream_qoy` 为 `third_party/qoy.h` I420/YUVA420P 布局端到端（计时内包含 planar↔原生 2×2 块布局转换及临时 malloc/free），`colorspace=0`。

### C. 验证与运行完整性
- `verify.csv` 共 **109** 行，全部 `encode_ok=1, decode_ok=1, roundtrip_ok=1, status=ok`（0 失败）。其中 `r10_c99ref10` **29/29**（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；对端第 9 轮 `r09_c99ref` 29/29、`r09_yuv9` 8/8、`r09_alpha9` 14/14；上游 `upstream_qoi` 14/14、`upstream_qoy` 15/15。合计 6 个 label。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log` 均存在；`analyze.py` 校验通过（`verify OK: rows=109; labels=6/6; summary rows=30`）。
- 回环：每个 plugin×layout×item 执行 encode→decode→与 raw 逐字节 memcmp；I420/YUVA420P 包含全部 chroma/alpha 平面。raw/stream 字节数合理（见下方码流汇总）。

### D. 第 10 轮结果（median MB/s，相对 upstream 为同 run 按 round 配对的比值中位数及 95% bootstrap CI）
| 实现 | 布局 | op | median MB/s | 相对 upstream | 95% CI | upstream MB/s | vs upstream 更快轮数 |
|---|---|---|---:|---:|---|---:|---:|
| r10_c99ref10 | RGB24 | encode | 71.76 | 0.200 | [0.186, 0.277] | 336.75 | 0/5 |
| r10_c99ref10 | RGB24 | decode | 101.33 | 0.186 | [0.154, 0.301] | 528.02 | 0/5 |
| r10_c99ref10 | RGBA32 | encode | 241.69 | 0.318 | [0.258, 0.358] | 805.50 | 0/5 |
| r10_c99ref10 | RGBA32 | decode | 349.62 | 0.246 | [0.204, 0.279] | 1434.65 | 0/5 |
| r10_c99ref10 | I420 | encode | 41.72 | 0.134 | [0.118, 0.174] | 288.94 | 0/5 |
| r10_c99ref10 | I420 | decode | 52.91 | 0.122 | [0.095, 0.139] | 421.09 | 0/5 |
| r10_c99ref10 | YUVA420P | encode | 223.98 | 0.422 | [0.297, 0.530] | 530.42 | 0/5 |
| r10_c99ref10 | YUVA420P | decode | 367.93 | 0.540 | [0.512, 0.695] | 667.62 | 0/5 |

- **码流**（`stream_sizes.csv` 汇总）：r10_c99ref10 RGB24 5,636,732 B（bpp 5.3733）/ RGBA32 402,285 B（1.2456）/ I420 3,803,167 B（2.6827）/ YUVA420P 385,226 B（0.6431）。上游：RGB24 6,440,631 B（6.1396）、RGBA32 515,474 B（1.5960）、I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。四个布局码流均小于上游；YUVA420P ROW_RUN 码流显著小于第 9 轮 483,053 B。
- **观测**：第 10 轮所有布局/操作均慢于上游 QOI/QOY（比值 0.122–0.540，`faster_rounds=0/5`）；无一项达到上游速度。该差距是研究实现与已优化上游编解码器的绝对值差，不应解读为第 10 轮自身的回归；同 run 的第 9 轮对照见下节。

### E. 与第 9 轮（`r09_c99ref`）的同 run 差异
- 下表为同 run 中位 MB/s 比值（r10/r09）及逐 round 配对胜出数（5 轮中 r10 更快的轮数；由 `raw_samples.csv` 计算，非模板 CI）：
| 布局 | op | r09_c99ref MB/s | r10_c99ref10 MB/s | 中位比 r10/r09 | 点估计变化 | r10 更快轮数 | 逐轮比值 |
|---|---|---:|---:|---:|---:|---:|---|
| RGB24 | encode | 82.31 | 71.76 | 0.799 | −12.8% | 1/5 | 1.083, 0.927, 0.749, 0.749, 0.799 |
| RGB24 | decode | 97.44 | 101.33 | 0.978 | +4.0% | 2/5 | 1.188, 1.445, 0.806, 0.797, 0.978 |
| RGBA32 | encode | 205.93 | 241.69 | 1.150 | +17.4% | 5/5 | 1.881, 1.024, 1.055, 1.150, 1.192 |
| RGBA32 | decode | 405.17 | 349.62 | 0.810 | −13.7% | 1/5 | 0.805, 0.782, 0.810, 1.026, 0.830 |
| I420 | encode | 49.25 | 41.72 | 0.858 | −15.3% | 1/5 | 0.757, 0.952, 0.858, 0.856, 1.003 |
| I420 | decode | 49.57 | 52.91 | 1.062 | +6.7% | 3/5 | 1.062, 0.779, 1.127, 1.222, 0.966 |
| YUVA420P | encode | 173.74 | 223.98 | 1.302 | +28.9% | 5/5 | 1.139, 1.054, 1.464, 1.384, 1.302 |
| YUVA420P | decode | 312.31 | 367.93 | 1.284 | +17.8% | 3/5 | 1.284, 0.998, 0.942, 1.349, 1.400 |

- **稳定的差异**：第 10 轮相对第 9 轮在 RGBA32 encode（5/5 更快，逐轮比值中位 +15.0%）与 YUVA420P encode（5/5 更快，+30.2%，对应 ROW_RUN 码流减小 20.25%）明显改善；RGB24 encode（1/5 更快，中位 −20.1%）、RGBA32 decode（1/5，−19.0%）、I420 encode（1/5，−14.2%）更慢。I420 decode、RGB24 decode、YUVA420P decode 逐轮结果混合（3/5、2/5、3/5），在 5 轮、CV 最高 19.5% 下不足以给出强结论。
- **码流大小差异**（r10 vs r9，29 项总和）：RGB24 5,636,732 vs 5,636,865（−133 B）；RGBA32 402,285 vs 413,307（−11,022 B，−2.67%）；I420 3,803,167 vs 3,803,319（−152 B）；YUVA420P 385,226 vs 483,053（−97,827 B，−20.25%）。第 9 轮 YUVA 码流大于上游 QOY（483,053 vs 416,389 B），第 10 轮 ROW_RUN 低于上游（385,226 B）。
- **第 9 轮可选 C++ 对照（同 run）**：`r09_yuv9` I420 中位 MB/s encode 48.64/decode 77.84；`r09_alpha9` RGBA32 280.03/674.68、YUVA420P 179.60/556.82；其码流字节与 `r09_c99ref` 对应布局完全相同（yuv9 I420 3,803,319；alpha9 RGBA 413,307、YUVA 483,053），相对第 9 轮主实现的差异属实现/适配层速度差异。完整表见 `reports/round09.md` 或 `reports/rounds09-10.md`。

### F. 限制与异常
- **非 SIMD 口径**：`r10_c99ref10` 为纯标量 C99（-O2，无 `-march=native`、无 `-mavx2/-msse3` 等 ISA 开关）；第 9 轮 C++ 对照 `r09_yuv9` 用 C++17、`r09_alpha9` 用 C++14，也均为标量，编译命令已在第 9 轮 notes 列出。
- **配置选择限制**：第 10 轮仅测 YUVA420P 正式 ROWRUN（0x0D，`desc.flags=1`），未测 baseline 0x05；RGB/RGBA/I420 flags=0（该实现禁止非 YUVA 非 0 flags）；`colorspace=0`；无 policy/dict/unpack 选项，无其他 profile 变体。
- **适配层开销**：`r10_c99ref10` 直接调用返回 malloc 的整图 public API，无额外拷贝；`qnb_free=free`。第 9 轮可选 yuv9/alpha9 在计时区间内使用 vector 并拷贝到 malloc 输出，会抬高其计时成本。
- **上游 QOY 口径**：`upstream_qoy` 计时内包含 planar↔QOY 原生块布局转换及临时缓冲 malloc/free（布局端到端），而 qoi-next C99 直接接受/返回 planar，不做布局转换；YUV 上游倍率不是纯 core 对比。
- **数值噪声**：5 rounds、每 sample 100 ms；本组全部 label/布局/操作 CV 范围 4.8%–19.5%；跨轮/可选对照为点估计 + 逐轮胜出数，未做配对 bootstrap CI；loadavg 2.06→2.69 表示同机其他构建/任务存在，虽然计时由 flock 串行在 CPU6，仍可能引入波动。
- **硬件计数局限**：全部样本 `hw_ok=1`，但 instructions/cycles 排除 kernel/hv 且包含 free、时钟读取等 harness 开销，未按 time_enabled/time_running 缩放，instr/B、cycles/B 仅近似参考；无不可用异常。
- **数据集局限**：固定 29 项均为 manifest 给定尺寸，未覆盖奇数宽高/边界尺寸；`c99ref10` 的 W/H 上限 65536 未在边界上测试（仅 manifest 项目验证通过）。
- **报告一致性**：`reports/round10.md`、`reports/round09.md`、`reports/rounds09-10.md` 均由同一 `results/rounds09-10` 生成（完整 6 插件 + 上游同 run 表）；标题仅标注重心，并非不同 run。
