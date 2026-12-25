# QOI Next 严格单遍字典路径与首 INDEX 位置代价报告

本报告对应共享任务 `task-14` / 时间线 `tree-ef590f593fe7e17f`，写入范围为 `research/qoi-next/single-pass/` 与 `bin/qoi-next-research/build-single-pass/`。未修改其他目录，未执行 `git add`、`git commit` 或 `git stage`。

## 0. 结论摘要

- **严格单遍实现**：从 `hotpath/qn_hot_decode.hpp` 复制得到 [qn_sp_decode.hpp](qn_sp_decode.hpp)（namespace `qnsp`），删除 `DICT_SPEC` 与 `DEC_ELIDE_INDEX`，删除「先省略字典写、遇 INDEX 从头重跑」的分支。4:2:0 全几何 SIMD 路径对 DIRECT/FIFO/NONE 都只调用一次 `decode_420_fast_simd<NV12, D>`；每个满块 DIFF2/DIFF4/RAW 正常写字典，没有 INDEX 的流也照常写。
- **正确性与单遍证据**：`single_pass_test` 输出 **104,141 checks / 0 failures**。`QNSP_TRACE` 测试构建（仅正确性二进制）逐次记录标签游标、交付输出区间与字典写：所有 trace 的标签游标事件数等于满块数且严格递增，输出交付区间重叠字节数为 0、总字节数等于输出大小。1024² `photo/nv12` 的无 INDEX 合成流上 DIRECT/FIFO 字典写 **98,304/98,304**（等于 DIFF2+DIFF4+RAW 可写块数），NONE 为 0；5 个首 INDEX 位置变体的 DIRECT/FIFO 字典写均为 **98,303/98,303**；`win_img28/nv12` 为 **708,168/708,168**（DIRECT）与 **706,463/706,463**（FIFO）。
- **无 INDEX 流的代价**：生成 `photo/nv12` 的 strict 路径为 **879.5 MP/s（DIRECT）/ 2760.1（FIFO）/ 3113.4（NONE）**；同流上旧 hotpath 的 DIRECT 为 **3255.4**、FIFO 为 **3132.0**、hot NONE 为 **3374.9**；fastpath 原版为 **883.8 / 2447.1 / 3039.4**。旧 hotpath 在 DIRECT 上比 strict 快约 **3.3×**（同轮配对中位比），来源是跳过全部 FNV/字典写，不能用于严格单遍或不可回退输入。第二轮的 `photo`、`noise` 等 INDEX-free 流上「direct/fifo 3–4 G」只属于整帧可回退接口的乐观结果。
- **首 INDEX 位置代价**：合成 `photo/nv12` 中，strict 的 DIRECT/FIFO 在 0%–99% 各位置保持单遍成本（DIRECT 约 **830–966 MP/s**，FIFO 约 **2250–2947 MP/s**）；旧 hotpath 的整帧耗时随首 INDEX 后移而增长，同轮配对 `hot/strict` 中位比在 DIRECT 上为 **0.98（0%）、0.91（25%）、0.89（50%）、0.80（90%）、0.78（99%）**，在 FIFO 上为 **1.00、0.83、0.87、0.59、0.53**（小于 1 表示旧 hotpath 更慢）。99% 位置时旧 hotpath DIRECT 的 instr/B 为 **9.58**（strict 7.18）、FIFO 为 **5.43**（strict 3.02）；branch miss/B 为 **0.00690**（strict 约 0.00345）；FIFO 已接近两遍成本。
- **生成图**：strict 在 `photo/nv12` 为 879.5 / 2760.1 / 3113.4 MP/s，`photo/i420` 为 871.3 / 2683.2 / 3316.2，`ui/nv12`（首 INDEX 在 block 2）为 8269.5 / 6695.9 / 7543.7，`noise/nv12`（无 INDEX，100% RAW）为 1256.1 / 2962.9 / 3653.6（顺序均为 DIRECT/FIFO/NONE）。`photo` 的 strict FIFO 仍高于 2 G，但 strict DIRECT 低于 1 G；旧 hotpath 的 DIRECT 3.47–3.33 G 与 FIFO 3.60–3.13 G 均依赖乐观省略或（`ui`）极短前缀。
- **真实含 INDEX 流**：`win_img28/nv12` 的 strict 为 **888.2 DIRECT / 1737.9 FIFO / 2030.1 NONE MP/s**；旧 hotpath 为 822.4 / 1706.9 / 2008.2；fastpath 原版为 573.7 / 853.1 / 943.2。`win_img28/i420` 的 strict 为 846.2 / 1828.8 / 2086.8；`win_img0/nv12` 为 986.3 / 1847.7 / 2161.2；`win_img0/i420` 为 931.4 / 1852.7 / 2114.2。四组真实流首 INDEX 分别位于 **123/864000 = 0.014%**（win_img28，payload 偏移 815 B）与 **44/864000 = 0.005%**（win_img0，payload 偏移 232 B），旧 hotpath 的投机前缀可忽略，strict ≈ hot（配对 hot/strict 约 0.98–1.11）；strict 相对 fastpath 原版为 DIRECT **1.46–2.16×**、FIFO **2.04–3.03×**、NONE **2.09–3.20×**。真实流只有 NONE 达到 2 G 以上（2.03–2.16 G，win_img28/nv12 为 2.03 G 的边缘值）；FIFO 为 1.74–1.85 G，DIRECT 为 0.85–0.99 G。
- **适用范围**：`strict-simd-*` 的 DIRECT/FIFO/NONE 以及 fastpath 原版（正常写字典）满足严格单遍、不可回退输入的访问模式；本次没有实现分块输入流式 API，trace 证明的是解码器不回读输入、不重写已交付输出、不重跑，性能仍是整帧调用接口的耗时。旧 hotpath 的 DIRECT/FIFO 结果只可用于「整帧输出、输入可回退、中间输出不可观测」的接口诊断；无 INDEX 流上它不触发回退，是纯乐观省略；有 INDEX 流上它在首 INDEX 处真实回退，99% 位置是接近两遍的实测诊断。`hot-simd-none` 无省略逻辑，与 strict NONE 同为正常路径。

## 1. 实现、单遍语义与验证

### 1.1 严格解码器

`qn_sp_decode.hpp` 保留 `hotpath` 的内联 RAW/RUN/INDEX/DIFF2、SSE2 DIFF2 解包、SSE2 DIFF4 与字典向量写实现。区别只在字典语义：`dict_write`（[第 368 行](qn_sp_decode.hpp#L368)）与 `dict_write_vec`（[第 390 行](qn_sp_decode.hpp#L390)）对 `DICT_NONE` 直接返回，对 DIRECT 执行 FNV-1a 槽哈希并写 `dict[slot]`/`valid[slot]`，对 FIFO 轮转写 `dict[wptr]`/`valid[wptr]`；只有完整 DIFF2、DIFF4、RAW 调用它们，RUN 与 INDEX 不写，与 prototype 编码器一致。`decode_420_impl` 的 SIMD 全几何分支（[第 779 行起](qn_sp_decode.hpp#L779)）固定为一次 `decode_420_fast_simd<NV12, D>(ds, p, end, tags, W, H, yp, up, vp)`，没有 `DICT_SPEC` 调用、没有重置 `p`/`tags`/`ds`、没有第二次调用，也没有错误哨兵。generic geometry 与 RGB24 路径在 hotpath 中本来就没有省略分支，复制后保持正常字典写。

### 1.2 单遍性的可观测证据

`QNSP_TRACE` 是编译期宏，只在 `single_pass_test.cpp` 中定义；基准二进制不定义该宏，头文件中的 hook 宏展开为空。测试构建记录三类事件：`decode_block_simd` 入口的标签指针 `p`（在读取 tag 前）、每个满块或 NV12 交织的交付输出区间、以及每次实际字典写后的 `(DICT_DIRECT/DICT_FIFO)` 计数。hook 只统计完全落在本次 `dst` 范围内的写区间；NV12 先把 U/V 解码到栈上的 `ub`/`vb` 临时缓冲，再通过 `interleave_uv16` 写入交付缓冲，因此 1024² 合成流每次 decode 有 81,920 个交付区间（65,536 个 16 B Y 块与 16,384 个 32 B UV 交织），另有 32,768 次栈临时写被正确忽略；I420 的 864,000 个区间全部直接落在 `dst`，忽略数为 0。

| 测试流（`single_pass_test` trace） | 字典 | 标签事件/满块 | 字典写/应写块数 | 交付输出字节 | 输出区间数 | 重叠字节 |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `idx/noindex`（1024² photo/nv12） | DIRECT | 98,304/98,304 | 98,304/98,304 | 1,572,864/1,572,864 | 81,920 | 0 |
| `idx/noindex` | FIFO | 98,304/98,304 | 98,304/98,304 | 1,572,864/1,572,864 | 81,920 | 0 |
| `idx/noindex` | NONE | 98,304/98,304 | 0/0 | 1,572,864/1,572,864 | 81,920 | 0 |
| `idx/000pct`、`idx/025pct`、`idx/050pct`、`idx/090pct`、`idx/099pct`（每个） | DIRECT | 98,304/98,304 | 98,303/98,303 | 1,572,864/1,572,864 | 81,920 | 0 |
| 同上 5 个变体（每个） | FIFO | 98,304/98,304 | 98,303/98,303 | 1,572,864/1,572,864 | 81,920 | 0 |
| 同上 5 个变体（每个） | NONE | 98,304/98,304 | 0/0 | 1,572,864/1,572,864 | 81,920 | 0 |
| `real-win_img28/nv12` | DIRECT | 864,000/864,000 | 708,168/708,168 | 13,824,000/13,824,000 | 720,000 | 0 |
| `real-win_img28/nv12` | FIFO | 864,000/864,000 | 706,463/706,463 | 13,824,000/13,824,000 | 720,000 | 0 |
| `real-win_img28/i420` | DIRECT | 864,000/864,000 | 708,168/708,168 | 13,824,000/13,824,000 | 864,000 | 0 |
| `real-win_img28/i420` | FIFO | 864,000/864,000 | 706,463/706,463 | 13,824,000/13,824,000 | 864,000 | 0 |
| `real-win_img0/nv12` | DIRECT | 864,000/864,000 | 644,519/644,519 | 13,824,000/13,824,000 | 720,000 | 0 |
| `real-win_img0/nv12` | FIFO | 864,000/864,000 | 644,007/644,007 | 13,824,000/13,824,000 | 720,000 | 0 |
| `real-win_img0/i420` | DIRECT | 864,000/864,000 | 644,519/644,519 | 13,824,000/13,824,000 | 864,000 | 0 |
| `real-win_img0/i420` | FIFO | 864,000/864,000 | 644,007/644,007 | 13,824,000/13,824,000 | 864,000 | 0 |

所有上述 trace 的 NONE 字典写均为 `0/0`，且标签指针从 payload 首字节开始严格递增；完整记录见 `results/single_pass_test.log`。应写块数取流扫描的 DIFF2+DIFF4+RAW 满块数；无 INDEX 流的 98,304 个块全部为可写块，说明 strict 在没有 INDEX 时仍执行正常字典写。输出区间重叠为 0 且总字节等于输出大小，结合所有写区间都落在 `dst` 内，可推出每个交付字节只写一次。

### 1.3 正确性验证

`bash research/qoi-next/single-pass/run_all.sh` 先运行完整 `single_pass_test`，结果 **104,141 checks, 0 failures**。覆盖：14 个尺寸（1×1 至 280×175）× RGB24/I420/NV12 × 3 种 pattern × 3 种字典 × 3 种 unpack；每种组合同时检查 fastpath、hotpath、strict 三者返回码与输出逐字节一致，并检查容量减 1 返回 `DEC_ERR_CAPACITY`；生成的 1024² photo（RGB24/I420/NV12）、ui/nv12、noise/nv12；真实 win_img28 nv12/i420、win_img0 nv12/i420、win_img50 nv12；6 个合成本文首 INDEX 变体；错误路径（magic、version、flags、slice_rows、total_tags、截断、尾随、非法 tag、未初始化 INDEX）三者返回码一致；fuzz 对 64×64/nv12 与 48×3/rgb24 的 direct/fifo/none 全部前缀截断以及 direct 流逐字节采样 3 个 bit 的单位变异，比较 fast/hot/strict 的状态与成功输出。测试日志见 `results/single_pass_test.log`。

## 2. 首个 INDEX 位置样本

### 2.1 构造方法

基图是 `benchmark/qoypp_bench_image.cpp` 生成的 `photo/nv12` 1024×1024（原始输入 1,572,864 B，98,304 个满块；基线标签为 91,715 DIFF4、264 DIFF2、6,325 RAW、0 RUN、0 INDEX）。prototype `qn_encode` 分别以 DIRECT/FIFO/NONE 编码后，三份基线流都不含 INDEX。

对目标块号 k，令解码顺序上的第 k 个 16 B 块等于第 k−1 个块（0-based；4:2:0 扫描顺序为每组 32×2 的 Y0a、Y0b、Y1a、Y1b、U、V，NV12 的 U/V 在交织 UV 平面按偶/奇字节拆写），再对整帧用 prototype `qn_encode` 重新编码 DIRECT/FIFO/NONE。第 k−1 块是刚写进字典的完整块（不是 RUN，也不是 INDEX），第 k 块与之完全相同且不是 RUN，因此编码器必在 block k 输出 INDEX；脚本逐字典断言 direct 与 fifo 的 first INDEX 恰为 k，且其余位置无更早 INDEX。0% 目标取 k=1，因为 block 0 时字典为空，合法 INDEX 最小只能出现在 block 1。`qnsp_index.hpp` 的 `make_photo_index_variants` 实现并断言这一构造；`qn_encode` 重新编码的三份流均通过 prototype 自检，测试再以 fast/hot/strict 三路解码与原 raw 逐字节验证。

### 2.2 实际位置

位置的主定义是 0-based 满块序号除以满块总数（`first_block/full_blocks`）；字节占比 `payload_fraction`（相对 32 B 头之后的 payload 字节偏移）同时写入 [INDEX_POSITIONS.csv](results/INDEX_POSITIONS.csv)。

| 变体 | 目标 | 实际首 INDEX 块 k | 块占比 | payload 偏移（B） | direct/fifo INDEX 数 | direct/fifo 流字节 | none 流字节 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `idx/noindex` | 无 INDEX | — | — | — | 0 / 0 | 934,312 / 934,312 | 934,312 |
| `idx/000pct` | 0% 附近 | 1 | 0.001% | 17 | 1 / 1 | 934,304 / 934,304 | 934,320 |
| `idx/025pct` | 25% | 24,576 | 25.000% | 233,616 | 1 / 1 | 934,296 / 934,296 | 934,312 |
| `idx/050pct` | 50% | 49,152 | 50.000% | 466,880 | 1 / 1 | 934,304 / 934,304 | 934,320 |
| `idx/090pct` | 90% | 88,474 | 90.000% | 841,198 | 1 / 1 | 934,304 / 934,304 | 934,320 |
| `idx/099pct` | 99% | 97,321 | 99.000% | 925,057 | 1 / 1 | 934,304 / 934,304 | 934,312 |

每个注入变体把原来的一个可写块替换为 INDEX，所以 DIRECT/FIFO 可写块为 98,303（trace 与之逐次一致）；三份流 bpp 均约 7.128（含 32 B 头）。生成 `ui/nv12` 的首 INDEX 在 block 2/98,304（direct 13,150 个 INDEX、fifo 15,055 个），`win_img28` 两份流首 INDEX 均为 block 123/864,000（payload 偏移 815 B，direct 14,732 个 INDEX、fifo 16,437 个），`win_img0` 均为 block 44/864,000（payload 偏移 232 B，direct 21,042 个 INDEX、fifo 21,554 个）；`none` 编码不产生 INDEX。全部明细见 [INDEX_POSITIONS.csv](results/INDEX_POSITIONS.csv) 与 [SUMMARY.md](results/SUMMARY.md)。

## 3. 基准方法与结果

### 3.1 测量约定

WSL2，Intel Core i9-9900K（16 逻辑 CPU），GCC 16.2.1，`-O2 -std=c++14 -DNDEBUG`（SSE2 基线），链接 prototype 与 benchmark generator；`taskset -c 3` 并在程序内 `sched_setaffinity` 绑核 CPU3。每轮对每个场景的 9 个操作（fast/hot/strict × DIRECT/FIFO/NONE，全部 `UNPACK_SIMD`）先 warmup 3 次，再 25 个样本；样本内操作顺序按 `(sample+k)%n` 轮转；每个样本结束都以 `memcmp(dst, raw)` 验证逐字节往返，失败即退出。总计 3 轮：`main`、`repeat1`、`repeat2`，原始 JSON 各含 25 个样本的 ns、TSC、硬件 cycles/instructions/branches/misses 数组。

时间用 `CLOCK_MONOTONIC_RAW`，TSC 用 `__rdtscp`；cycles/instructions/branch-instructions/branch-misses 由 `perf_event_open` 每线程计数（`exclude_kernel=1`、`exclude_hv=1`，三轮均开启成功）。下表速度取三轮各轮 25 样本中位数的中位数；P95 为各轮 P95 的中位数（P95 定义与 hotpath 一致，线性插值分位）。`instr/B`、`cycles/B`、`miss/B` 一律按**原始输入字节**计（1,572,864 B 或 13,824,000 B），按码流字节计的值在 CSV。`TSC/B` 是 `median_tsc/input_bytes`；`HW cyc/B` 是硬件 perf cycles/input_bytes；两者因 WSL 虚拟化不可混用。

三轮负载（`/proc/loadavg` 1 分钟值，完整字符串在 JSON 与 [ENV.txt](results/ENV.txt)）：main 2.92→3.16、repeat1 3.16→3.27、repeat2 3.27→3.06；同期同机存在其他工作流。CPU3 上的性能绝对值仅作同机同轮相对比较，跨轮波动在合成中小场景可见 ±10–25%；`RATIOS.csv` 同时给出同轮配对中位比以降低负载漂移影响。没有需要额外构造的「强制回退」变体：旧 hotpath 在注入首 INDEX 的流上会在记录位置真实进入回退分支，99% 位置即接近最坏情况（投机前缀约 99% 帧）；无 INDEX 流上旧 hotpath 从不回退，其数字是纯乐观省略的诊断，而非 strict 路径的候选实现。

### 3.2 合成首 INDEX 位置样本

下表每行对应一个首 INDEX 位置与一种字典；`hot/strict` 为三轮同轮配对中位比（小于 1 表示旧 hotpath 比 strict 慢），其余均为三轮聚合中位。完整逐轮 MP/s、P95 ns、TSC/HW cycles/B、fast 对照与 none 对照见 [AGGREGATE.csv](results/AGGREGATE.csv)、[SUMMARY.csv](results/SUMMARY.csv) 与 [SUMMARY.md](results/SUMMARY.md)。

| 首 INDEX 位置 | 字典 | strict MP/s | fast MP/s | hot MP/s | hot/strict（配对） | strict instr/B | hot instr/B | strict TSC/B | hot TSC/B | strict miss/B | hot miss/B |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 无（noindex） | DIRECT | 933.73 | 893.77 | 2967.95 | 3.295 | 7.1790 | 2.4303 | 2.5694 | 0.8079 | 0.00346 | 0.00348 |
| 无（noindex） | FIFO | 2683.84 | 2427.82 | 3027.94 | 1.215 | 3.0224 | 2.4394 | 0.8934 | 0.7924 | 0.00344 | 0.00347 |
| 0.001%（block 1） | DIRECT | 924.51 | 938.74 | 922.31 | 0.983 | 7.1790 | 7.1791 | 2.5947 | 2.6009 | 0.00346 | 0.00345 |
| 0.001%（block 1） | FIFO | 2792.48 | 2349.49 | 2706.70 | 1.003 | 3.0224 | 3.0131 | 0.8586 | 0.8861 | 0.00344 | 0.00347 |
| 25.000% | DIRECT | 830.95 | 752.69 | 841.22 | 0.910 | 7.1790 | 7.7865 | 2.8853 | 2.8464 | 0.00348 | 0.00438 |
| 25.000% | FIFO | 2308.62 | 2167.37 | 2064.94 | 0.825 | 3.0224 | 3.6227 | 1.0375 | 1.1619 | 0.00345 | 0.00437 |
| 50.000% | DIRECT | 926.39 | 916.99 | 821.70 | 0.887 | 7.1790 | 8.3940 | 2.5872 | 2.9193 | 0.00347 | 0.00519 |
| 50.000% | FIFO | 2250.16 | 2341.62 | 1965.83 | 0.874 | 3.0224 | 4.2325 | 1.0662 | 1.2204 | 0.00345 | 0.00518 |
| 90.000% | DIRECT | 906.92 | 946.20 | 746.53 | 0.802 | 7.1790 | 9.3656 | 2.6451 | 3.2129 | 0.00346 | 0.00663 |
| 90.000% | FIFO | 2699.73 | 2405.54 | 1590.92 | 0.586 | 3.0224 | 5.2078 | 0.8875 | 1.5069 | 0.00345 | 0.00662 |
| 99.000% | DIRECT | 965.98 | 916.75 | 734.35 | 0.780 | 7.1790 | 9.5844 | 2.4824 | 3.2677 | 0.00346 | 0.00690 |
| 99.000% | FIFO | 2947.09 | 2484.78 | 1566.21 | 0.531 | 3.0224 | 5.4274 | 0.8140 | 1.5302 | 0.00343 | 0.00689 |

NONE 对照在同轮内保持稳定：strict NONE 在 noindex 为 2953.74、0.001% 为 3248.38、25% 为 2804.43、50% 为 3048.19、90% 为 3240.35、99% 为 3398.95 MP/s；hot NONE 对应为 3064.22、3243.35、2792.48、3140.39、3327.76、3411.11，二者为同一正常路径，差异属于负载噪声。可见旧 hotpath DIRECT/FIFO 的耗时增长完全来自「先以 SPEC 跑首 INDEX 前缀，再回退完整正常写一遍」的额外工作；strict 的 instr/B 在全部位置恒定（DIRECT 7.1790、FIFO 3.0224），hot 的 instr/B 则随前缀线性增长；branch miss/B 在 25% 起由约 0.00345 升到 0.00690（99%），约为 strict 的 2 倍。

P95 方面（三轮 P95 的中位数）：strict FIFO 在 90%/99% 位置为 **644,220 ns / 544,260 ns**，旧 hot FIFO 为 **1,123,140 ns / 1,045,360 ns**；strict DIRECT 为 **1,674,420 ns / 1,588,400 ns**，旧 hot DIRECT 为 **2,168,440 ns / 2,135,640 ns**。全部 14 场景 × 9 操作 × 3 轮的逐轮 P95 与 MP/s 在 [SUMMARY.csv](results/SUMMARY.csv)，聚合 P95 在 [AGGREGATE.csv](results/AGGREGATE.csv)。25%/50% 位置的 `hot/strict` 比值在 ±10–20% 轮间噪声内不如 90%/99% 单调，但 instr/B、branch miss/B 以及 99% 位置的方向一致。

### 3.3 生成图

| 场景（流标签） | 字典 | strict MP/s | fast MP/s | hot MP/s | strict instr/B | strict TSC/B | strict miss/B |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `gen/photo/nv12`（无 INDEX） | DIRECT | 879.46 | 883.76 | 3255.44 | 7.1790 | 2.7275 | 0.00345 |
| `gen/photo/nv12` | FIFO | 2760.14 | 2447.09 | 3131.95 | 3.0224 | 0.8679 | 0.00344 |
| `gen/photo/nv12` | NONE | 3113.35 | 3039.35 | 3374.88 | 2.4293 | 0.7706 | 0.00343 |
| `gen/photo/i420`（无 INDEX） | DIRECT | 871.34 | 908.96 | 3324.59 | 7.1172 | 2.7531 | 0.00345 |
| `gen/photo/i420` | FIFO | 2683.15 | 2352.12 | 3334.10 | 2.9406 | 0.8936 | 0.00345 |
| `gen/photo/i420` | NONE | 3316.18 | 3042.88 | 3232.36 | 2.3577 | 0.7233 | 0.00347 |
| `gen/ui/nv12`（首 INDEX block 2） | DIRECT | 8269.53 | 2076.80 | 6628.17 | 1.1959 | 0.2900 | 0.00052 |
| `gen/ui/nv12` | FIFO | 6695.89 | 2346.33 | 6409.39 | 1.1239 | 0.3580 | 0.00046 |
| `gen/ui/nv12` | NONE | 7543.71 | 2347.38 | 6985.85 | 1.1349 | 0.3178 | 0.00043 |
| `gen/noise/nv12`（无 INDEX，100% RAW） | DIRECT | 1256.08 | 850.91 | 3468.66 | 5.5191 | 1.9099 | 0.00036 |
| `gen/noise/nv12` | FIFO | 2962.92 | 1793.97 | 3602.12 | 2.4045 | 0.8089 | 0.00035 |
| `gen/noise/nv12` | NONE | 3653.57 | 1759.65 | 3452.67 | 1.8413 | 0.6558 | 0.00035 |

`photo/nv12` 与 `photo/i420` 没有 INDEX：旧 hot 的 DIRECT/FIFO 走纯省略，与 NONE 同速，而 strict 必须承担每块 DIFF4 的 FNV 哈希或字典存储；`hot/strict` 同轮配对中位比在 photo/nv12 DIRECT 为 **3.725**、FIFO 为 **1.152**，在 photo/i420 DIRECT 为 **3.790**、FIFO 为 **1.275**，在 noise/nv12 DIRECT 为 **2.761**、FIFO 为 **1.216**。`gen/ui/nv12` 的 13.4% INDEX 在 block 2 就触发旧 hot 回退；strict DIRECT/FIFO/NONE 约 6.7–8.3 G，fastpath 原版只有约 2.1–2.35 G，strict 相对 fast 为 2.85–3.98×（配对中位同量级），说明在 RUN/INDEX 占主导、字典写占比很低（RAW 1.58% + DIFF4 0.40%）的流上，strict 路径的高吞吐不依赖省略。`gen/noise/nv12` 100% RAW，strict DIRECT 降至 1256.1 MP/s（instr/B 5.5191），FIFO 2962.9 MP/s，NONE 3653.6 MP/s；旧 hot 的 DIRECT 3468.7 是严格 2.76×（配对），仅整帧可回退诊断。

### 3.4 真实含 INDEX 流

| 场景 | 字典 | strict MP/s | fast MP/s | hot MP/s | strict/fast | strict instr/B | strict TSC/B | strict miss/B |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `real/win_img28/nv12`（首 INDEX 123/864000） | DIRECT | 888.19 | 573.72 | 822.39 | 1.548 | 6.3267 | 2.7016 | 0.02050 |
| `real/win_img28/nv12` | FIFO | 1737.92 | 853.14 | 1706.89 | 2.037 | 2.9802 | 1.3803 | 0.02078 |
| `real/win_img28/nv12` | NONE | 2030.09 | 943.19 | 2008.19 | 2.152 | 2.5126 | 1.1818 | 0.01925 |
| `real/win_img28/i420`（首 INDEX 123/864000） | DIRECT | 846.23 | 578.72 | 868.31 | 1.462 | 6.2656 | 2.8357 | 0.02060 |
| `real/win_img28/i420` | FIFO | 1828.79 | 876.84 | 1687.20 | 2.086 | 2.9022 | 1.3120 | 0.02087 |
| `real/win_img28/i420` | NONE | 2086.81 | 999.80 | 2070.13 | 2.087 | 2.4400 | 1.1496 | 0.01941 |
| `real/win_img0/nv12`（首 INDEX 44/864000） | DIRECT | 986.29 | 455.77 | 952.81 | 2.164 | 6.2816 | 2.4329 | 0.01498 |
| `real/win_img0/nv12` | FIFO | 1847.71 | 615.32 | 1801.97 | 3.003 | 3.2265 | 1.2984 | 0.01532 |
| `real/win_img0/nv12` | NONE | 2161.20 | 681.03 | 2135.66 | 3.173 | 2.7988 | 1.1098 | 0.01267 |
| `real/win_img0/i420`（首 INDEX 44/864000） | DIRECT | 931.44 | 441.41 | 930.60 | 2.110 | 6.2213 | 2.5763 | 0.01484 |
| `real/win_img0/i420` | FIFO | 1852.69 | 612.51 | 1895.75 | 3.025 | 3.1475 | 1.2949 | 0.01497 |
| `real/win_img0/i420` | NONE | 2114.20 | 660.68 | 2324.46 | 3.200 | 2.7262 | 1.1347 | 0.01293 |

真实流首 INDEX 都在前 0.02% 内，旧 hotpath 的投机前缀只有 123 或 44 个块，因此 `hot/strict` 同轮配对中位比在实流上约为 0.98–1.11，strict 与旧 hot 基本同速；`hot/fast` 与 `strict/fast` 的差别也主要是字典写路径的内联/DIFF2 优化，而不是省略。strict DIRECT 的 instr/B 为 6.22–6.33，FIFO 为 2.90–3.23，NONE 为 2.44–2.80；旧 hot 的 instr/B 分别为 6.24–6.34、2.90–3.23、2.44–2.80，二者在指令计数上一致。branch miss/B 约 0.0127–0.0209，反映真实图的混合标签分支不可预测，与 hotpath 报告一致。

### 3.5 结果适用范围

| 路径/结果 | 严格单遍、不可回退输入与流式语义 | 整帧可回退接口诊断 |
| --- | --- | --- |
| `strict-simd-direct/fifo/none`（本报告 trace 证据） | **可用**：单次标签游标、一次写入每个交付字节、每次可写块正常写字典；DIRECT/FIFO 无需知道流是否有 INDEX | 同时是整帧调用耗时（仍是完整输出缓冲接口） |
| `fast-simd-direct/fifo/none`（原 fastpath） | **语义可用**：无省略分支，正常写字典；本报告未加 trace，性能较低 | 是 |
| `hot-simd-direct/fifo`，流含 INDEX | 不可用：先投机省略后从头重跑，重写已交付输出、回读输入 | **仅整帧诊断**：输入可回退且中间输出不可观测；首 INDEX 90%–99% 时接近两遍成本 |
| `hot-simd-direct/fifo`，流无 INDEX | 不可用：只有事后知道没有 INDEX 才成立；不可回退输入无法承担遇到 INDEX 的失败/重启 | **仅整帧诊断**：纯乐观省略的上界，不是严格路径可达速度 |
| `hot-simd-none` | 可用（无字典写，无省略分支）；与 strict NONE 同路径 | 是 |

本次只测量完整整帧解码函数，不包含分块输入 API、增量输出或取消语义。trace 支持的是「读取顺序单调、不回读、不重写、不重跑」这一严格单遍语义，不等于已经交付了流式解码库接口；若要把该实现接入流式容器，还需另行设计块边界输入缓存与输出交付协议。

## 4. 局限

- 所有性能数据来自单机 WSL2 虚拟化的 i9-9900K；运行期间同机存在其他工作流，loadavg 1 分钟值约 2.9–3.3，CPU3 虽已双层绑定，仍不能排除频率/缓存干扰。只作同机同轮相对比较，绝对吞吐不等同于其他 Xeon、AArch64 或物理机结果。
- 基准仅覆盖全几何 4:2:0 SIMD（W%32==0、H 偶数、单 Slice、LEFT、alpha=0、DIFF2/DIFF4/RAW/RUN/INDEX、direct/fifo/none）；3/5/6-bit 档、RGB/RGBA、奇数尺寸、短尾、2D 预测、跨通道变换、分片、多线程均未测性能。RGB24 与 generic geometry 仅在正确性测试中通过。
- trace 只覆盖全几何 4:2:0 SIMD 与合成/真实满块流（也是 hotpath 省略逻辑唯一存在的路径）；scalar/SWAR、RGB24、generic geometry 没有 trace，只靠结构相同（正常写字典）与三路正确性交叉验证。`QNSP_TRACE` 只在测试二进制开启，基准无 hook 调用。
- 合成变体以一张生成 `photo/nv12` 为基图，只注入一个 INDEX；注入改变该块与相邻后续块的残差，标签占比与基准略有局部差异，不等于多 INDEX 分布或真实流的混合标签比例。位置定义按块序号，字节占比列在 CSV 中；0% 实际为 block 1（0.001%），90%/99% 为四舍五入到最近块（88,474 / 97,321）。
- 未额外构造「强制回退」变体：旧 hotpath 在注入流上的真实回退已经测到 90%/99% 前缀；无 INDEX 流不触发回退，只有 pure elision。`hot-simd-none` 没被省略，和 strict NONE 相同。
- 正确性 fuzz 是采样而非形式化证明：截断覆盖 64×64/nv12 与 48×3/rgb24 的若干流全部前缀，单位 bit 变异仅对 direct 流按每 3 bit 采样；未枚举全部畸形输入。`perf_event_open` 的 cycles/branch-misses 受虚拟化与频率影响，不能把 branch miss 直接换算成精确周期归因。
- 没有测编码性能与 LZ4/memcpy/qoypp 对照；未做多档位/共享标签/ARM/CUDA 的交叉；真实图只有 win_img28、win_img0，未把 win_img50（280×175，非全几何）纳入性能表，只在正确性中验证。

## 5. 复现与文件

在 WSL 仓库根 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next` 执行：

```bash
bash research/qoi-next/single-pass/run_all.sh 3
```

该脚本重建 `bin/qoi-next-research/build-single-pass/{single_pass_test,single_pass_bench}`，运行完整正确性测试，按 CPU3 跑三轮 25 样本（`taskset -c 3 ... --cpu 3 --samples 25 --warmup 3`），并调用 `python3 research/qoi-next/single-pass/make_tables.py` 生成 CSV 与 SUMMARY。单测可单独执行 `bin/qoi-next-research/build-single-pass/single_pass_test`。

主要文件（均位于 `research/qoi-next/single-pass/`）：

- [qn_sp_decode.hpp](qn_sp_decode.hpp)：严格单遍解码器，sha256 `bdd80b8fc39413dbe51704a7d79f4729c7379848c054a981b685f9f77f17b512`。
- [qnsp_index.hpp](qnsp_index.hpp)：全几何 4:2:0 扫描、块读写、合成首 INDEX 变体构造与编码 helper。
- [single_pass_test.cpp](single_pass_test.cpp)：正确性、三路交叉、错误/容量/fuzz 与 trace 验证（`QNSP_TRACE`）；[single_pass_bench.cpp](single_pass_bench.cpp)：整帧基准与 JSON 输出。
- [build.sh](build.sh)、[run_all.sh](run_all.sh)、[make_tables.py](make_tables.py)：构建、一键复现与汇总。
- `results/single_pass_bench_o2_sse2.json`、`..._repeat1.json`、`..._repeat2.json`：三轮原始 JSON（含每个样本的 ns/TSC/硬件计数）；对应 `.log`。
- `results/SUMMARY.md`、`results/SUMMARY.csv`、`results/AGGREGATE.csv`、`results/INDEX_POSITIONS.csv`、`results/RATIOS.csv`：汇总表、逐轮指标、聚合指标、INDEX 位置与速度比。
- `results/single_pass_test.log`、`results/run_all.log`、`results/ENV.txt`：完整测试输出、复现运行日志与环境记录。

写入范围仅为 `research/qoi-next/single-pass/` 与 `bin/qoi-next-research/build-single-pass/`；未修改其他目录，未执行 git add/commit/stage。
