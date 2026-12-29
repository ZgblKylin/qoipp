（第 9 轮 notes；以下数字均来自本次 `results/rounds09-10` 同一次 run，未引用历史报告性能数字。）

### A. 标签归属与实测环境
- **实测时间/环境**：2026-12-29 02:33–02:35（CST，UTC 2026-12-28 18:33:09Z–18:35:25Z）；WSL2 Linux 6.18.58.1-microsoft-standard-WSL2 x86_64；Intel Core i9-9900K CPU @ 3.60GHz，16 逻辑 CPU；driver 单线程、`sched_setaffinity` + `taskset -c 6` 固定 CPU6；`flock -x bin/qoi-next-research/build-bench-rounds/bench.lock` 串行计时。
- **工具链**：gcc/g++ (GCC) 16.2.1 20260810；Python 3.14.10（analyze.py）；driver 构建时间 2026-12-29 02:27:56。
- **标准配置**：`ROUNDS=5 TARGET_MS=100 WARMUP_MS=100 SEED=20261229`，经 `template/run_bench.sh` 运行；固定 29 项数据集（RGB24 7 / RGBA32 7 / I420 8 / YUVA420P 7，raw 64,503,286 B），manifest 路径/字节数/SHA-256 校验通过。
- **硬件计数**：`perf_event_open` 可用（`hw_available=1`，instructions+cycles，exclude_kernel=1、exclude_hv=1）；`raw_samples.csv` 150 行 = 30 jobs × 5 rounds，全部 `hw_ok=1`。
- **负载快照**：run_before loadavg 2.06 1.09 0.69 → run_after 2.69 1.68 0.97（其他 agent 的构建/任务与本次共享机器；计时本身由 flock 串行，仅 CPU6 上计时）。

| label | 归属轮次 | 角色 | 源文件 | 支持布局（mask） |
|---|---|---|---|---|
| `r09_c99ref` | 第 9 轮 | **主实现** | `research/qoi-next/c99ref/qoi_next.h` | RGB24/RGBA32/I420/YUVA420P（`0xFF`） |
| `r09_yuv9` | 第 9 轮 | 可选 C++ 分布局对照 | `research/qoi-next/yuv9/src/yuv9_codec.hpp` | I420（`0x44`） |
| `r09_alpha9` | 第 9 轮 | 可选 C++ 分布局对照 | `research/qoi-next/alpha9/alpha9_buffers.hpp`（含 `qn_rgba9.hpp`/`qn_yuva9.hpp`/`qn_qna9_common.hpp`） | RGBA32/YUVA420P（`0xAA`） |
| `r10_c99ref10` | 第 10 轮 | 对端轮次主实现（本报告同 run 对照保留） | `research/qoi-next/c99ref10/qoi_next.h` | 四布局（`0xFF`） |
| `upstream_qoi` | 上游基线 | 对照 | `third_party/qoi.h`（模板预构建插件） | RGB24/RGBA32（`0x33`） |
| `upstream_qoy` | 上游基线 | 对照 | `third_party/qoy.h`（模板预构建插件，布局端到端） | I420/YUVA420P（`0xCC`） |

### B. 第 9 轮实现、配置与编译
- **主实现 `r09_c99ref`**：`research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c` 仅包含 `c99ref/qoi_next.h`（`#define QOI_NEXT_IMPLEMENTATION`），实现 C ABI `qnb_mask=0xFF`（四布局 encode+decode）。整图 public API：`qoi_next_encode(raw, &d, &n)` 返回 malloc 指针；`qoi_next_decode(stream, n, &d, QOI_NEXT_KEEP)` 返回 malloc 指针；`qnb_free=free`；不使用调用方预分配缓冲。配置：`d.width/height/format`，`d.colorspace=0`；`d.flags`：I420 用 `QOI_NEXT_YUV9_DEFAULT=7`，RGB/RGBA/YUVA420P 用 0（该实现忽略这三种格式的 flags）；decode `out_format=QOI_NEXT_KEEP`。旧容器 QNRG v1 / QNA9 v1 / QNY9 v2（非 QNC2）。无 policy/dict/unpack 选项。
  - 编译（-O2，C99，纯标量，无 SIMD/ISA 开关）：
    ```
    gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/c99ref \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_c99ref.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_c99ref.c
    ```
- **可选 `r09_yuv9`**：`adapters/round09/r09_yuv9.cpp` 包装 `yuv9_codec.hpp`（QNY9 v2，仅 I420）；`encodeI420(w,h,flags=7,RowSource&,ByteSink&)`（flags bit0 短尾 GH + bit1 tag14 + bit2 row COPY）与 `decodeI420(stream,size,ByteSink&)`；编码/解码内部 vector 缓冲与最终拷贝到 malloc 的缓冲都计入计时；`qnb_free=free`。纯标量，无 SIMD/ISA 开关。使用 `-std=c++17`（头文件使用 `inline constexpr` 变量；原 `yuv9/src/run_all.sh` 用 `-std=c++20`，C++17 已可编译；未用 C++14 的原因即此）。仅 I420，其余布局 N/A。
    ```
    g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -Wpedantic -Wshadow -Werror \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/yuv9/src \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_yuv9.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_yuv9.cpp
    ```
- **可选 `r09_alpha9`**：`adapters/round09/r09_alpha9.cpp` 包装 `alpha9_buffers.hpp` 的整图 buffer API `encode_rgba9_buffer`/`decode_rgba9_alloc` 与 `encode_yuva9_buffer`/`decode_yuva9_alloc`（QNA9 v1 legacy 容器，固定 ALPHA flags）；输出 vector 拷贝到 malloc，`qnb_free=free`；仅 RGBA32/YUVA420P，其余布局 N/A。纯标量，无 SIMD/ISA 开关。使用 `-std=c++14 -DNDEBUG`（与该目录 `build.sh` 一致）。
    ```
    g++ -O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
      -Iresearch/qoi-next/bench-rounds/template -Iresearch/qoi-next/alpha9 \
      -o bin/qoi-next-research/build-bench-rounds/groups/g5/plugins/r09_alpha9.so \
      research/qoi-next/bench-rounds/adapters/round09/r09_alpha9.cpp
    ```
- **对端 `r10_c99ref10`（同 run 对照）**：第 10 轮 C99 QNC2 实现，四布局；RGB/RGBA/I420 `flags=0`，YUVA420P `flags=QOI_NEXT_ROW_RUN(1)`（layoutflags 0x0D，正式 ROWRUN 配置，见 `c99ref10/REPORT.md` §2.5/§3 与头注释；`qnref.c` 只对 `yuvar` 传该 flags）；`colorspace=0`；decode `QOI_NEXT_KEEP`。编译命令见第 10 轮 notes。
- **上游基线**：`upstream_qoi` 为 `third_party/qoi.h` 的 RGB24/RGBA32（colorspace=0）；`upstream_qoy` 为 `third_party/qoy.h` I420/YUVA420P，采用布局端到端口径（计时内包含 planar↔原生 2×2 块布局转换及临时缓冲 malloc/free），`colorspace=0`。二者均为模板预构建插件，非本组源码。

### C. 验证与运行完整性
- `verify.csv` 共 **109** 行，全部 `encode_ok=1, decode_ok=1, roundtrip_ok=1, status=ok`（0 失败）。其中 `r09_c99ref` 29/29（RGB24 7、RGBA32 7、I420 8、YUVA420P 7）；`r09_yuv9` 8/8（I420）；`r09_alpha9` 14/14（RGBA32 7、YUVA420P 7）；对端 `r10_c99ref10` 29/29；上游 `upstream_qoi` 14/14、`upstream_qoy` 15/15。合计 6 个 label。
- `stream_sizes.csv` 109 行；`raw_samples.csv` 150 行（30 jobs × 5 rounds）；`env.txt`、`run_before.txt`、`run_after.txt`、`driver.log` 均存在；`analyze.py` 校验通过（`verify OK: rows=109; labels=6/6; summary rows=30`）。
- 回环：每个 plugin×layout×item 执行 encode→decode→与 raw 逐字节 memcmp；I420/YUVA420P 包含全部 chroma/alpha 平面。raw/stream 字节数合理（见下方码流汇总）。

### D. 第 9 轮结果（median MB/s，相对 upstream 为同 run 按 round 配对的比值中位数及 95% bootstrap CI）
| 实现 | 布局 | op | median MB/s | 相对 upstream | 95% CI | upstream MB/s | vs upstream 更快轮数 |
|---|---|---|---:|---:|---|---:|---:|
| r09_c99ref | RGB24 | encode | 82.31 | 0.250 | [0.207, 0.299] | 336.75 | 0/5 |
| r09_c99ref | RGB24 | decode | 97.44 | 0.194 | [0.177, 0.211] | 528.02 | 0/5 |
| r09_c99ref | RGBA32 | encode | 205.93 | 0.253 | [0.184, 0.300] | 805.50 | 0/5 |
| r09_c99ref | RGBA32 | decode | 405.17 | 0.287 | [0.245, 0.356] | 1434.65 | 0/5 |
| r09_c99ref | I420 | encode | 49.25 | 0.156 | [0.146, 0.174] | 288.94 | 0/5 |
| r09_c99ref | I420 | decode | 49.57 | 0.120 | [0.098, 0.127] | 421.09 | 0/5 |
| r09_c99ref | YUVA420P | encode | 173.74 | 0.324 | [0.261, 0.458] | 530.42 | 0/5 |
| r09_c99ref | YUVA420P | decode | 312.31 | 0.513 | [0.400, 0.555] | 667.62 | 0/5 |
| r09_yuv9(可选) | I420 | encode | 48.64 | 0.137 | [0.114, 0.172] | 288.94 | 0/5 |
| r09_yuv9(可选) | I420 | decode | 77.84 | 0.185 | [0.152, 0.213] | 421.09 | 0/5 |
| r09_alpha9(可选) | RGBA32 | encode | 280.03 | 0.356 | [0.309, 0.465] | 805.50 | 0/5 |
| r09_alpha9(可选) | RGBA32 | decode | 674.68 | 0.446 | [0.343, 0.570] | 1434.65 | 0/5 |
| r09_alpha9(可选) | YUVA420P | encode | 179.60 | 0.308 | [0.272, 0.457] | 530.42 | 0/5 |
| r09_alpha9(可选) | YUVA420P | decode | 556.82 | 0.801 | [0.679, 0.939] | 667.62 | 0/5 |

- **码流**（`stream_sizes.csv` 汇总）：r09_c99ref RGB24 5,636,865 B（bpp 5.3734）/ RGBA32 413,307 B（1.2797）/ I420 3,803,319 B（2.6828）/ YUVA420P 483,053 B（0.8065）；r09_yuv9 I420 3,803,319 B（与 r09_c99ref 完全相同）；r09_alpha9 RGBA32 413,307 B、YUVA420P 483,053 B（均与 r09_c99ref 相同）。上游：RGB24 6,440,631 B（6.1396）、RGBA32 515,474 B（1.5960）、I420 4,676,288 B（3.2986）、YUVA420P 416,389 B（0.6952）。第 9 轮 YUVA 码流（483,053 B）大于上游 QOY（416,389 B）；其余布局小于上游。
- **观测**：第 9 轮所有插件在全部布局/操作上均慢于上游 QOI/QOY（比值 0.120–0.801，`faster_rounds=0/5`），无一项超过 1.0。这是“qoi-next 研究实现 vs 已优化上游编解码器”的绝对值差距，不代表同轮回归；同一 run 内跨轮对比见下节。

### E. 与第 10 轮（`r10_c99ref10`）的同 run 差异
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

- **稳定的差异**：第 10 轮 RGBA32 encode（5/5 更快，逐轮比值中位 +15.0%）与 YUVA420P encode（5/5 更快，+30.2%，ROW_RUN 码流减小）明显改善；第 10 轮 RGB24 encode（1/5 更快，中位 −20.1%）与 RGBA32 decode（1/5，中位 −19.0%）与 I420 encode（1/5，中位 −14.2%）更慢。I420 decode、RGB24 decode、YUVA420P decode 的逐轮结果混合（3/5、2/5、3/5），≤约 10% 量级的点差异在 5 轮、CV 最高 19.5% 的条件下不足以下强结论。
- **码流大小差异**（r10 vs r9，均为 29 项总和）：RGB24 5,636,732 vs 5,636,865（−133 B）；RGBA32 402,285 vs 413,307（−11,022 B，−2.67%）；I420 3,803,167 vs 3,803,319（−152 B）；YUVA420P 385,226 vs 483,053（−97,827 B，−20.25%）。第 10 轮 YUVA420P 的 bpp 0.6431 低于上游 QOY 的 0.6952，而第 9 轮为 0.8065。
- **可选 C++ 对照 vs 第 9 轮主实现（同 run，同码流字节）**：`r09_yuv9` I420 相对 `r09_c99ref` encode 中位比 0.917（1/5 更快，混合）、decode 1.551（5/5 更快）；`r09_alpha9` RGBA32 encode 1.309（5/5）、decode 1.554（5/5）；`r09_alpha9` YUVA420P encode 0.997（2/5，混合）、decode 1.692（5/5）。三者码流字节分别与 `r09_c99ref` 对应布局完全一致（yuv9 I420 3,803,319；alpha9 RGBA 413,307、YUVA 483,053），说明差异在运行实现/适配层而非码流格式。

### F. 限制与异常
- **非 SIMD 口径**：四个插件全部纯标量 C99/C++（无 `-march=native`、无 `-mavx2/-msse3` 等 ISA 开关）；`r09_yuv9` 用 C++17、`r09_alpha9` 用 C++14；编译命令已逐条列出。
- **None policy/dict/unpack**：第 9 轮 API 无 policy/dict/unpack/profile 选项；I420 flags 仅取正式推荐 7，未测 flags 0..6；YUVA 的 flags 被实现忽略。第 10 轮 YUVA 仅测正式 ROWRUN（0x0D），未测 baseline 0x05；其余 flags 固定 0。
- **适配层开销**：C99 两个主实现直接调用返回 malloc 的 public API；可选 yuv9/alpha9 用 C++ vector 包装并额外拷贝到 malloc 输出，该开销在计时区间内，比较时需注意。所有插件输出均由 `qnb_free=free` 释放，不使用预分配缓冲。
- **上游 QOY 口径**：`upstream_qoy` 含 planar↔QOY 原生 2×2 块布局转换与临时 malloc/free（布局端到端），而 qoi-next C99 直接接受/返回 planar，不做布局转换；因此 YUV 布局的上游倍率不能简单外推到“纯 codec core”对比。
- **数值噪声**：5 rounds、每 sample 100 ms；CV 范围 4.8%–19.5%（本组全部 label/布局/操作）；跨轮/可选对照的点估计与逐轮胜出数未做 bootstrap CI，且对端轮次与可选插件同 run 但并非按轮配对的 bootstrap 检验；CV 与负载（loadavg 2.06→2.69）限制了微小差异的判定。
- **硬件计数局限**：全部样本 `hw_ok=1`，但 instructions/cycles 排除 kernel/hv 且包含 free、时钟读取等 harness 开销，未按 time_enabled/time_running 缩放，instr/B、cycles/B 仅作近似参考；无不可用异常。
- **数据集局限**：固定 29 项均为 manifest 给定尺寸（该数据集 I420/YUVA 项目均为常规/偶宽高场景），未覆盖奇数宽高/边界尺寸；验证覆盖 4 布局但仅在 manifest 项目上。
- **报告一致性**：`reports/round09.md`、`reports/round10.md`、`reports/rounds09-10.md` 均由同一 `results/rounds09-10` 生成（完整 6 插件 + 上游同 run 表）；轮次标题只标注重心，不代表不同 run。
