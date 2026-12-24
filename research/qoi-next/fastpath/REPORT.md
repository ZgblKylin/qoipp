# QOI Next 专用解码路径可行性微基准（fastpath）报告

本报告对应 `task-6` / 时间线 `tree-645f6b0faccd3fd7`，写入范围为 `research/qoi-next/fastpath/` 与 `bin/qoi-next-research/build-fastpath/`。`prototype/` 与 `bench/` 文件未修改，未执行 git commit/stage。

## 0. 结论摘要

- **研究目标复核**：生成 `photo` 的 I420/NV12 基线码率为 **7.128 bpp**（略高于 6–7 目标上限；E2b 的 3/5/6 bit 档位未纳入本微基准），RGB24 为 **15.157 bpp** 且不是 6–7 bpp 目标场景。
- **photo/nv12 的 2,000–4,000 MP/s**：
  - 原型默认的 **direct + FNV 直接映射字典不能达到**：主构建专用 SIMD 解码 1,035 MP/s（SSE2；SSSE3/AVX2 约 1,008–1,057 MP/s）。每块 FNV 哈希约多 65 条指令，是决定性瓶颈。
  - 换成 **FIFO 字典**（同语法、同 64 槽，只是替换规则不同；生成 photo 的 bpp 不变）后为 **2,852 MP/s（SSE2）、2,934（SSSE3）、3,205（AVX2）**，落入 2,000–4,000。
  - 换成 **dict=NONE**（生成 photo 的 INDEX 数为 0，故 bpp 仍为 7.128）后为 **3,547 MP/s（SSE2）、3,978（SSSE3）、3,920（AVX2）**，接近/达到 4,000 上界。
- **I420 与 RGB24**：I420 趋势与 NV12 相同（none：SSE2 3,660、SSSE3 3,857、AVX2 3,900 MP/s）；RGB24 每 16 像素要还原 3 个通道块并做 48 B 交错写回，none 只有 **643 MP/s（SSE2）、1,089（SSSE3）、1,240（AVX2）**，离目标很远。
- **与通用原型差距**：photo/nv12 解码 proto-default 106.5 MP/s → fast-simd-none 3,547（33.3×）、fast-simd-direct 1,035（9.7×）；I420 100.9 → 3,660（36.3×）；RGB24 47.8 → 642.6（13.4×）。
- **与计划中 1591 MP/s 固定尺寸微基准的关系**：用同机 memcpy 作标尺，计划中 1591/11808 = 13.5%；本机 fast-simd-none 3547/21056 = 16.8%，fast-simd-fifo 13.5%，fast-simd-direct 4.9%。1591 MP/s 不是上限；但它是不含字典哈希的 Xeon 专用微基准，不能证明带默认 FNV 字典的基线可达目标。
- **编码（附）**：专用编码器与 prototype `qn_encode` 逐字节一致。photo/nv12 的 `fast-enc-direct` 为 **944 MP/s、7.128 bpp**（qoypp 404 MP/s、5.901 bpp；LZ4 1,051 MP/s、11.959 bpp）；`fast-enc-none` 3,023 MP/s、同 bpp 7.128。编码不是纯解码目标的一部分，仅作补充。

## 1. 范围、码流与实现

### 1.1 固定布局与基线语法

解码器只接受如下单 Slice、无实验开关的基线头：magic `QNXT`、version 1、alpha=0、flags 为 direct(5)/FIFO(6)/none(4)、slice_rows=0；拒绝 rgb_transform、pred420、long_match、tag_group、swar 等非基线选项。支持：

- **RGB24**：打包 3 字节/像素，行跨度 3W；每个 16 像素块依次处理 R、G、B 三个 16 样本块，LEFT 预测，行首左值为 0。
- **I420**：平面 Y(W×H)、U(cw×ch)、V(cw×ch)，`cw=(W+1)/2`、`ch=(H+1)/2`。
- **NV12**：平面 Y、UV 交错（U 在偶字节、V 在奇字节），色度行跨度 2cw。
- **扫描组**：4:2:0 为 32×2（两个上行 Y 块、两个下行 Y 块，然后 U、V 块；尾行无下行时省略）；RGB 为 16×1 的三个通道块。块内 16 样本，短尾直接写有效样本、无标签、不查字典/不写字典。
- **标签**：RUN=0x00，DIFF2=0x01+4 B，DIFF4=0x02+8 B，RAW=0x03+16 B，INDEX=0x40..0x7F（槽号 0..63）。DIFF4/DIFF2 用模 256 有符号差分并做 LEFT 累加。
- **字典**：64 槽、16 B 条目，所有分量/行共享。direct 写入槽号 = prototype 的 FNV-1a(16 B) 折叠 6 bit；FIFO 按写指针顺序写；none 不写。只有完整 DIFF2/DIFF4/RAW 写字典；RUN、INDEX、短尾不写。

### 1.2 专用解码器

代码：`qn_fast_decode.hpp`。三种 `Unpack` 变体：

- `UNPACK_SCALAR`：查表 4 bit/2 bit 残差、逐样本累加；
- `UNPACK_SWAR`：64 位字内字节可并行前缀和（小端 x86-64）；
- `UNPACK_SIMD`：SSE2 128 位解半字节、符号扩展、4 级 `paddb`/`pslldq` 前缀和；SSSE3/AVX2 构建下用 `pshufb` 广播最后字节并保持左值为向量寄存器（`decode_block_simd`），避免块间 store→load 依赖；NV12 UV 用 `punpcklbw/punpckhbw` 交错写回；RGB24 交错在 SSSE3/AVX2 下用 9 张 `pshufb` 掩码一次生成 3 个 16 B 结果。

共享路径：`decode_block` 对 DIFF4 内联快速路径；RAW/INDEX/DIFF2/RUN 与错误走 `noinline` 的 `decode_other`；剩余不足 9 字节的边界块走 `decode_block_edge`。指针、左值、标签计数均通过值返回，避免热循环出现取地址变量。完整宽度/高度快路径处理全部满块；存在尾块或奇数高度时走通用几何回退（仍逐字节正确，包含尾块/最后单行）。

### 1.3 专用编码器

代码：`qn_fast_encode.hpp`。按固定布局读取/收集 16 样本块，分类顺序严格为 RUN → INDEX → DIFF2 → DIFF4 → RAW；满块字典写入时机、短尾行为和 total_tags 计数与 prototype 一致。SSE2 下用 `psubusb`/`psub` 风格残差加 16 位 lane 的 nibble 打包生成 8 B DIFF4 载荷；DIRECT 与 NONE 两种字典模式；只输出默认头 flags（5 或 4），不带 Slice 目录。编码前一次性检查容量（`32 + raw_size + full_blocks` 上界），不足返回 `DEC_ERR_CAPACITY`。

## 2. 验证

`fastpath_test.cpp`（当前 4,887 checks / 0 failures）覆盖：

- 尺寸矩阵：`1×1, 2×2, 15×1, 16×1, 17×1, 31×3, 32×2, 33×3, 37×19, 47×3, 48×3, 63×5, 64×64, 280×175`；RGB24/I420/NV12；每个尺寸 3 种模式（全零 RUN 路径、低幅差分/复制块/随机混合、随机）。
- 每种组合：`qn_encode` default → prototype `qn_decode` 交叉验证；专用解码器 scalar/SWAR/SIMD × direct/FIFO/none 全部逐字节等于原始帧，输出容量不足返回 `DEC_ERR_CAPACITY`。全零帧覆盖 RUN，混合模式覆盖 INDEX/DIFF2/DIFF4/RAW/尾块。
- 错误路径（小帧）：bad magic、bad version、非法 flags、slice_rows、total_tags 不一致、截断、尾随字节、非法 tag 0x04、未初始化 INDEX；均返回非零。
- **编码器位级一致**：所有上述小帧与 1024² photo 的 direct/none 输出，与 prototype `qn_encode` 对应输出逐字节相同（FIFO 编码未实现）；容量不足返回 `DEC_ERR_CAPACITY`。
- 1024² 生成 photo 的 RGB24/I420/NV12 也通过三变体 × 三字典模式往返；`bench` 每次计时样本后还做一次 memcmp 校验。

## 3. 测量方法

环境（WSL2 x86-64）：Intel Core i9-9900K @ 3.60 GHz（8 物理核 16 线程），Linux 6.18.58.1-microsoft-standard-WSL2，GCC/G++ 16.2.1，liblz4 1.11.1（`LZ4F_max64KB`、linked block、无 content checksum、level 0），`perf_event_paranoid=2`，无 perf CLI 与 cpufreq。详情与 bench 环境一致，见 `../bench/baseline/ENVIRONMENT.md`。

- **绑定**：程序自己 `sched_setaffinity` 并同时用 `taskset -c 1` 固定 CPU1，避开 bench 的 CPU0。测量前等待 bench 的 `--suite mt`（workers 0..7）退出；最终主测量 loadavg 开头 0.77–0.92（见 JSON）。
- **样本**：每场景先 warmup 3 次所有 op，再取 25 次单次调用；每个样本按 `(sample_index + op_index) % n` 轮转顺序（交替/轮转），取 ns 中位数。每个样本前后用 `CLOCK_MONOTONIC_RAW` 和 `__rdtscp` 计时；`perf_event_open` 当前线程 `exclude_kernel=1, exclude_hv=1` 记录 cycles、instructions、branch-instructions、branch-misses（四个硬件事件，未发生 multiplexing；`perf_multiplexed=false`）。
- **校验**：每个计时样本结束后 memcmp 原始输出与 raw（解码方向），或先解码再 memcmp（编码方向）；LZ4/qoipp/qoypp 构造阶段各自自检；专用编码器构造阶段与 prototype 码流逐字节比对。计时区间只包含被测调用，不含校验、分配或 ioctl 启停。
- **分母**：`cycles/B` 与 `instr/B` 按**原始帧字节数**归一（与 `bench` 一致）：RGB24 为 3,145,728，I420/NV12 为 1,572,864（1024²）；3840×2400 真实图为 27,648,000（RGB24）或 13,824,000（420）。同时给出 TSC cycles/B 与 perf 硬件 cycles/B（WSL 虚拟化下两者比值随核心频率约 0.9–1.3 变化，绝对值只作同机相对参考）。TSC 由 200 ms `CLOCK_MONOTONIC_RAW` 标定为 3.59996 GHz。
- **输入生成**：`photo_3ch/ui_3ch/noise_3ch` 来自 `benchmark/bench_image.cpp`；`photo/ui/noise` 的 I420/NV12 来自 `benchmark/qoypp_bench_image.cpp` 的 `generate_planar` + `make_layout_image`；真实图 `win_img28` 的 RGB24/I420/NV12 来自 `bin/qoi-next-research/data/real/`（3840×2400）。
- **码流生成**：prototype `qn_encode` 默认选项（dict=direct, diff2=1）生成 direct 码流；另行用 `opt.dict=QN_DICT_FIFO` 和 `opt.dict=QN_DICT_NONE` 生成 fifo/none 码流。三种码流都先由 prototype `qn_decode` 往返校验。生成 photo/I420/NV12 的 direct/fifo/none bpp 均为 7.128，且 INDEX 数均为 0。
- **变体命名**：`fast-{scalar,swar,simd}-{direct,fifo,none}` 为专用解码器；`fast-enc-{direct,none}` 为专用编码器；`proto-default` 为通用 C99 `qn_decode`；`proto-swar` 为通用原型 `options.swar=1` 解码；对照为同程序 memcpy、LZ4 Frame、qoipp（RGB24）或 qoypp（I420/NV12）。
- **主构建**：`g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra`（`-O2`，SSE2 基线）。ISA 敏感性另建 `-O2 -mssse3` 与 `-O2 -mavx2`，仅编译选项不同。

## 4. 结果

完整表见 [results/SUMMARY.md](results/SUMMARY.md)（由 `make_tables.py` 从 JSON 自动生成）。以下均为 25 样本中位数。

### 4.1 photo/nv12（1024²，主构建 SSE2，bpp 7.128）

| 实现 | 解码 MP/s | TSC cyc/B | HW cyc/B | instr/B | branch miss/B | bpp | p95/med |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| memcpy | 21055.7 | 0.114 | 0.142 | 0.00 | 0.000 | 12.000 | 1.27 |
| LZ4 | 6822.2 | 0.352 | 0.433 | 0.21 | 0.004 | 11.959 | 1.98 |
| qoypp | 599.7 | 4.001 | 4.670 | 11.92 | 0.023 | 5.901 | 1.31 |
| proto-default | 106.5 | 22.526 | 26.443 | 77.45 | 0.026 | 7.128 | 1.12 |
| proto-swar | 111.5 | 21.527 | 25.500 | 79.57 | 0.026 | 7.128 | 1.13 |
| fast-scalar-direct | 426.5 | 5.626 | 6.673 | 17.49 | 0.004 | 7.128 | 1.37 |
| fast-swar-direct | 605.3 | 3.964 | 4.713 | 13.27 | 0.004 | 7.128 | 1.15 |
| fast-simd-direct | 1035.1 | 2.316 | 2.770 | 7.09 | 0.004 | 7.128 | 1.18 |
| fast-scalar-fifo | 588.3 | 4.078 | 4.696 | 14.35 | 0.004 | 7.128 | 1.23 |
| fast-swar-fifo | 928.2 | 2.584 | 3.025 | 8.87 | 0.004 | 7.128 | 1.21 |
| fast-simd-fifo | 2851.7 | 0.841 | 1.004 | 3.03 | 0.004 | 7.128 | 1.47 |
| fast-scalar-none | 696.4 | 3.445 | 3.996 | 13.73 | 0.003 | 7.128 | 1.16 |
| fast-swar-none | 1143.0 | 2.099 | 2.480 | 8.35 | 0.004 | 7.128 | 1.18 |
| fast-simd-none | 3547.3 | 0.676 | 0.815 | 2.49 | 0.004 | 7.128 | 1.39 |

要点：同一份 7.128 bpp 码流（生成 photo 的 INDEX=0，故 direct/fifo/none 的码流字节数相同），只因字典写入策略不同，SIMD 解码从 1,035 → 2,852 → 3,547 MP/s。`fast-simd-none` 达 3.55 G MP/s，`fast-simd-fifo` 落入目标中上段；`fast-simd-direct` 只有约 1.0 G。

### 4.2 photo/i420 与 photo/rgb24（1024²，主构建）

| 场景 | 实现 | 解码 MP/s | instr/B | TSC cyc/B | bpp |
| --- | --- | ---: | ---: | ---: | ---: |
| i420 | memcpy | 21531.3 | 0.00 | 0.111 | 12.000 |
| i420 | LZ4 | 4510.0 | 0.74 | 0.532 | 11.644 |
| i420 | qoypp | 603.4 | 12.58 | 3.977 | 5.901 |
| i420 | proto-default | 100.9 | 78.12 | 23.777 | 7.128 |
| i420 | fast-scalar-direct | 422.4 | 17.24 | 5.680 | 7.128 |
| i420 | fast-swar-direct | 591.4 | 13.20 | 4.058 | 7.128 |
| i420 | fast-simd-direct | 1035.7 | 7.05 | 2.312 | 7.128 |
| i420 | fast-simd-fifo | 2978.1 | 2.98 | 0.805 | 7.128 |
| i420 | fast-simd-none | 3660.0 | 2.44 | 0.656 | 7.128 |
| rgb24 | memcpy | 4805.6 | 0.00 | 0.249 | 24.000 |
| rgb24 | LZ4 | 3711.8 | 0.00 | 0.323 | 24.002 |
| rgb24 | qoipp | 182.6 | 17.93 | 6.571 | 18.010 |
| rgb24 | proto-default | 47.8 | 85.76 | 25.082 | 15.157 |
| rgb24 | fast-scalar-direct | 170.7 | 21.47 | 7.029 | 15.157 |
| rgb24 | fast-swar-direct | 228.1 | 16.92 | 5.259 | 15.157 |
| rgb24 | fast-simd-direct | 312.4 | 11.45 | 3.839 | 15.157 |
| rgb24 | fast-simd-fifo | 600.5 | 7.32 | 1.996 | 15.157 |
| rgb24 | fast-simd-none | 642.6 | 6.83 | 1.866 | 15.157 |

I420 与 NV12 的工作量相同，差异主要来自 NV12 需 UV 交错写回：I420 的 none/fifo 略快。RGB24 的每像素字节数（3 B）、每 16 像素 3 个块和 48 B 交错写回使 instr/B 约为 420 的 2.7 倍，绝对 MP/s 只有 420 的 18–22%（none）。

### 4.3 编码结果（photo，1024²，主构建）

| 场景 | 实现 | 编码 MP/s | bpp | TSC cyc/B | instr/B |
| --- | --- | ---: | ---: | ---: | ---: |
| rgb24 | qoipp | 90.3 | 18.010 | 13.289 | 26.12 |
| rgb24 | LZ4 | 1131.4 | 24.002 | 1.060 | 1.11 |
| rgb24 | proto-default | 40.8 | 15.157 | 29.379 | 95.67 |
| rgb24 | fast-enc-direct | 316.5 | 15.157 | 3.789 | 11.50 |
| rgb24 | fast-enc-none | 580.6 | 15.157 | 2.066 | 6.77 |
| i420 | qoypp | 404.6 | 5.901 | 5.930 | 15.66 |
| i420 | LZ4 | 765.9 | 11.644 | 3.133 | 10.24 |
| i420 | proto-default | 85.4 | 7.128 | 28.085 | 92.80 |
| i420 | fast-enc-direct | 1012.3 | 7.128 | 2.370 | 7.15 |
| i420 | fast-enc-none | 3423.4 | 7.128 | 0.701 | 2.51 |
| nv12 | qoypp | 404.4 | 5.901 | 5.933 | 16.12 |
| nv12 | LZ4 | 1051.0 | 11.959 | 2.283 | 7.55 |
| nv12 | proto-default | 85.5 | 7.128 | 28.079 | 92.14 |
| nv12 | fast-enc-direct | 943.7 | 7.128 | 2.542 | 7.46 |
| nv12 | fast-enc-none | 3022.7 | 7.128 | 0.793 | 2.65 |

编码器 direct 的代价同样主要是 FNV：`fast-enc-none` 2–3.4 G MP/s，而 direct 只有 0.94–1.01 G；但 direct 仍显著快于通用原型（NV12 85.5 → 943.7 MP/s，11.0×）并快于 qoypp（2.3×），略低于 LZ4（0.90×），同时 bpp 7.128 好于 LZ4 的 11.959（qoypp 5.901 更小）。RGB24 的 scalar 收集/交错写回开销更大，fast-enc-direct 316.5 MP/s（qoipp 90.3），fast-enc-none 580.6。编码结果仅作补充；`fast-enc-none` 在 photo 上 bpp 不变，但 UI 等有 INDEX 命中的数据会显著变差（见 4.5）。

### 4.4 ISA 敏感性（photo，25 样本）

| 构建 | rgb24 none | i420 none | nv12 none | nv12 fifo | nv12 direct | nv12 instr/B (none) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| O2（SSE2 基线） | 642.6 | 3660.0 | 3547.3 | 2851.7 | 1035.1 | 2.49 |
| O2 + `-mssse3` | 1089.3 | 3856.5 | 3977.9 | 2933.9 | 1056.9 | 2.32 |
| O2 + `-mavx2` | 1240.5 | 3899.5 | 3919.9 | 3204.7 | 1007.8 | 1.99 |

（单位 MP/s；各构建在不同时间单独运行，loadavg 0.80–0.87，跨构建差异应视为近似。）SSSE3/AVX2 对 420 路径主要是用 `pshufb` 做左值广播/去掉了若干复制指令，instr/B 2.49 → 2.32 → 1.99；对 RGB24，交错写回从标量 48 B 循环变为 9 次 `pshufb`，提升最大（none 643 → 1,089 → 1,240 MP/s）。完整矩阵见 SUMMARY 第 5 节。

### 4.5 辅助场景与标签分布（主构建）

| 场景 | 直接/FIFO/NONE bpp | qoipp/qoypp 解码 MP/s | LZ4 解码 MP/s | fast-simd-direct | fast-simd-fifo | fast-simd-none |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| ui/rgb24 | 2.440 / 1.504 / 3.533 | 3340.5 | 7961.9 | 667.7 | 681.9 | 688.2 |
| ui/nv12 | 0.964 / 0.754 / 2.313 | 8456.3 | 18691.2 | 2367.0 | 2525.5 | 2552.5 |
| noise/rgb24 | 25.500 / 25.500 / 25.500 | 351.6 | 4685.3 | 321.8 | 601.6 | 653.9 |
| noise/nv12 | 12.750 / 12.750 / 12.750 | 665.4 | 9472.2 | 972.8 | 2279.0 | 2106.0 |
| real win_img28/rgb24 | 13.988 / 13.987 / 14.025 | 182.4 | 1033.0 | 263.1 | 429.9 | 457.9 |
| real win_img28/i420 | 5.402 / 5.396 / 5.458 | 514.9 | 1902.4 | 666.8 | 982.0 | 1098.0 |
| real win_img28/nv12 | 5.402 / 5.396 / 5.458 | 491.1 | 2062.3 | 651.2 | 995.7 | 1059.5 |

| 场景 | 满块数 | RUN | INDEX | DIFF2 | DIFF4 | RAW |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| photo/nv12 | 98,304 | 0.00% | 0.00% | 0.27% | 93.30% | 6.43% |
| photo/rgb24 | 196,608 | 0.00% | 0.00% | 0.00% | 86.19% | 13.81% |
| ui/nv12 | 98,304 | 84.65% | 13.38% | 0.00% | 0.40% | 1.58% |
| noise/nv12 | 98,304 | 0.00% | 0.00% | 0.00% | 0.00% | 100.00% |
| real win_img28/nv12 | 864,000 | 16.33% | 1.71% | 28.70% | 43.35% | 9.91% |

（真实 win_img28 与 1024² 生成 photo 的 tag 百分比差异很大，且其 I420/NV12 bpp 只有 5.40。）

关键观察：

- **UI 是字典命中的主要受益者**：ui/nv12 的 INDEX 占 13.38%，direct 0.964 bpp 显著优于 none 2.313；FIFO 的 0.754 bpp 甚至略好于 direct。但本微基准的 fast SIMD 路径把非 DIFF4 标签交给 `noinline` 冷函数，ui/nv12 只有 2.37 G（标量 direct 2.62 G、SWAR direct 2.73 G），低于 qoypp 8.46 G 与 LZ4 18.7 G。**因此 dict=none 不是全局建议，只是回答生成 photo 的速度上界时有效。**
- **真实图**：win_img28 含 28.7% DIFF2、16.3% RUN、9.9% RAW、1.7% INDEX，fast-simd-none 只有 1.06 G（nv12）/1.10 G（i420），instr/B 7.1–7.3，远低于生成 photo 的 2.49。该实现是 DIFF4 快路径基线，不能把生成 photo 的 3.5–4.0 G 直接外推到实拍图。
- **noise**：100% RAW，fast-simd-none 2.1 G（NV12；标量/SWAR none 2.36/2.39 G 反而略快），低于 LZ4 9.47 G；说明 16 B 小块冷路径/调用开销明显，但仍快于 qoypp 665 MP/s。
- **字典的取舍**：photo 上三模式 bpp 相同、INDEX=0；ui 上 direct 2.44/0.96、FIFO 1.50/0.75、none 3.53/2.31 bpp。若要求同一码流兼顾两者，FIFO 是当前数据中最有吸引力的替换规则：photo 解码约 2.9–3.2 G，ui/nv12 bpp 0.754 与解码 2.53 G（本基线）。

## 5. 瓶颈分析

### 5.1 FNV 直接字典是默认基线的首要瓶颈

同一份 1024² photo/nv12 direct 码流下，fast-simd-direct 与 fast-simd-none 的差异只有字典写入策略：

- instr/B：7.09 vs 2.49，差值 4.60 instr/B；NV12 每帧 98,304 个满块，原始 1,572,864 B，即每块差约 73.6 条指令（`(7.09−2.49)×16`）。其中 FNV 的 16 次逐字节 XOR+64 位 IMUL 是串行依赖链，另有槽地址/写入；
- cycles/B：2.77 vs 0.815，MP/s 1,035 vs 3,547，速度差 3.43×；
- 生成 photo 的 INDEX 数为 0，direct 的哈希查找从不命中，字典写入对输出完全不可观测；因此这部分是纯开销。
- FIFO 去掉哈希但保留每块 16 B 字典写入：instr/B 3.03（比 none 多 0.54，即每块约 8.6 条），MP/s 2,852（SSE2），说明“没有 FNV”就能进入 2,000–4,000。

结论：**在原型默认的 direct+FNV 规则下，2,000–4,000 MP/s 不可达**，不是指令集或展开不够，而是每块 16 次串行哈希乘法的成本/延迟。若定稿需要 direct 映射，应更换为对 16 B 更便宜的哈希（并重新计算命中率/bpp），或者采用 FIFO；在 photo 这类无 INDEX 数据上，编码器选择不使用字典/不写字典也能省下解码开销。

### 5.2 标量、SWAR、SIMD 与布局写回

- photo/nv12 none：标量 696、SWAR 1,143、SIMD 3,547 MP/s；instr/B 13.73 → 8.35 → 2.49。SIMD 相对 SWAR 的收益既来自 16 样本前缀和向量化，也来自块间左值保持在向量寄存器（SSSE3/AVX2 的 `pshufb` 广播）与去掉 store-to-load 往返。
- direct 时同样单调（426 → 605 → 1,035）但幅度变小，因为 FNV 固定成本占比高。SWAR 在这个专用标量实现中比纯标量快 1.4–1.7×；这与计划中 E11 的通用原型 SWAR 反而变慢不矛盾——通用实现的循环/拆包/调用开销掩盖了 SWAR 的优势，而专用路径已消除这些开销。
- NV12 与 I420 的差距很小（none 3,547 vs 3,660；fifo 2,852 vs 2,978），说明 SSE2 `punpck` UV 交错写回的代价约 3–4%。
- RGB24：默认 SSE2 构建的标量 48 B 交错循环代价很高，none instr/B 6.83（约 20.5 instr/px）、643 MP/s；SSSE3/AVX2 的 9×`pshufb` 掩码写回把 instr/B 降到 3.35/2.87、MP/s 提到 1,089/1,240，但三通道 3 块/16 px 的块数仍是 420 的 1.5 倍（每像素），且 bpp 15.157 使每像素码流/访存更大；RGB24 不在 2–4 G 目标的现实范围内。
- 分支：photo/nv12 branch miss/B 0.004（约 6,289 次/帧），占硬件 cycles 约 2–4%；不是主因。UI 的 branch miss/B 0.001 但冷路径调用多；真实图 0.02。

### 5.3 为什么 2,000–4,000 并非对所有场景可达

本微基准的 SIMD 快速块路径针对 16 样本 DIFF4 设计；RAW/INDEX/DIFF2/RUN 进入 `noinline` 冷函数，边界块再走独立函数。photo 生成集 93.3% 是 DIFF4，因此命中热路径；真实图只有 43.35% DIFF4、28.70% DIFF2、16.33% RUN，速度掉到约 1.06–1.10 G，instr/B 约 7.2；UI 84.65% RUN，fast SIMD 也慢于标量/SWAR 基线。要把 2–4 G 推广到实拍/屏幕内容，需要把 RAW 整段复制、RUN 填充、INDEX 拷贝做成热路径（或按组共享模式），并降低逐块冷调用/分支开销。

### 5.4 与 1591 MP/s 固定尺寸微基准的关系

计划中的 1591 MP/s 是 Xeon Platinum 8580、GCC 12.2、固定尺寸、标量、无字典、只含 RUN/DIFF2/DIFF4/RAW 的早期微基准，未计完整帧头/动态字典/通用尺寸（`qoi-next-plan.md` 第 224–238 行）。本机结果：

- 以同机 `memcpy` 为标尺：较早微基准 1591/11808 = 13.5%；本机 fast-simd-none 3547/21056 = 16.8%，fast-simd-fifo 2852/21056 = 13.5%，fast-simd-direct 1035/21056 = 4.9%，fast-scalar-none 696/21056 = 3.3%。
- 因此 1591 不是 ISA 上限（本机专用 SIMD 超过它，且是在更常见的 -O2 与虚拟化 WSL 环境下），但它也不含默认直接字典的 FNV 成本。默认 direct 基线相对 memcpy 只有 4.9%，而 FIFO/none 才回到与 1591 相同的比例量级（13–17%）。
- 绝对值不可跨机器直接比较（i9-9900K vs Xeon 8580、GCC 16.2.1 vs 12.2、WSL2 虚拟化、频率不可控）；这里只比较同机 memcpy 归一化比例与实现内部变体差额。

### 5.5 通用原型与专用实现的差距

photo/nv12：proto-default 106.5 MP/s、77.45 instr/B；专用 SIMD none 3,547 MP/s、2.49 instr/B（33.3×），专用 SIMD direct 1,035（9.7×）。photo/i420：100.9 → 3,660（36.3×）。photo/rgb24：47.8 → 642.6（13.4×）。专用化的贡献来自：(1) 按布局与格式去掉了逐样本 `qn_at`/`qn_put` gather/scatter；(2) 16 样本 DIFF4 的 128 位 SIMD 前缀和与向量左值；(3) 固定几何快路径和更小的热循环。原型的通用代码支持全格式/全选项，慢是预期代价；不能把原型的 25–100 MP/s 当作上限。

## 6. 对研究目标与设计的判断

1. **6–7 bpp**：生成 `photo` 的 I420/NV12 基线为 7.128 bpp（略超出 7 上限；需要 E2b 的低位宽档位才能降到 6.5 左右，本实现未包含）。RGB24 photo 15.157 bpp，不是 6–7 bpp 目标的数据形态。真实 win_img28 的 I420/NV12 为 5.402 bpp（低于目标区间），说明码率强依赖内容。
2. **2,000–4,000 MP/s**：在 1024² 生成 photo 的 NV12/I420 上，**仅当字典采用 FIFO 或 none（取消每块 FNV）且使用 SSE2 以上的 16 B SIMD 路径时成立**：FIFO 约 2.85–3.20 G，none 约 3.5–4.0 G（SSSE3 的 3,978 刚好擦到 4,000 下沿）。**原型默认 direct+FNV 基线只有约 1.0 G，不可达。RGB24 也不可达**（none 最高 1,240 MP/s）。
3. **下一步建议**：(a) 把字典替换规则改为 FIFO（或重新定义对 16 B 更便宜且可证明的哈希），同时重测命中率/码率；(b) 对 photo 这类无 INDEX 数据，编码器可选择不写字典（格式显式标志），解码跳过写入；(c) 把 RAW/RUN/INDEX/DIFF2 的热路径内联/分组化，否则真实图与 UI 达不到 2–4 G；(d) RGB24 不是主目标，若必须支持，应增加 SSSE3/AVX2 交错写回并重新评估目标。

## 7. 局限

- 单机 WSL2 虚拟化（i9-9900K）绝对吞吐/周期只作同机相对比较；WSL 下无 cpufreq、`perf cycles` 与 TSC 比值在运行间有变化；最终主测量 loadavg 0.77–0.92，p95/med 最高约 1.8（i420 none、repeat 等），重复测量显示 instr/B 完全稳定而 MP/s 有约 1–16% 波动（例如 NV12 fifo 2,852→2,471）。早期 bench 的 `--suite mt` 仍占用 CPU0–7 时的数据噪声过大，未用于报告。
- 只实现固定布局、alpha=0、单 Slice、LEFT 预测、DIFF2/DIFF4/RAW/RUN/INDEX 的基线；不包含 3/5/6 bit 档位、RGB 跨通道变换、2D 预测、长匹配、分组 Tag、SWAR 之外的其他原型实验；也不是定稿规范实现。
- 解码器对畸形流的验证覆盖有限：校验 magic/version/flags/尺寸/slice_rows/保留位/边界/尾随/标签计数；未对齐原型的全部错误码语义与所有畸形组合。
- 编码器仅支持 direct/none 两种字典模式（不支持 FIFO 编码），要求一次性提供上界容量，不支持流式/分片。
- SWAR/SSSE3/AVX2 路径依赖小端与 x86 特性；`-mssse3`/`-mavx2` 仅作为 ISA 敏感性，不是跨平台基线。AArch64 未测。
- 生成 photo 的标签分布不代表真实图（尤其 DIFF2/RUN/RAW 比例）；本报告的 2–4 G 结论只针对生成 photo 的 DIFF4 主导路径。

## 8. 复现

在 WSL 仓库根目录（`/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）运行：

```bash
bash research/qoi-next/fastpath/build.sh
bin/qoi-next-research/build-fastpath/fastpath_test
taskset -c 1 bin/qoi-next-research/build-fastpath/fastpath_bench \
  --cpu 1 --samples 25 --warmup 3 \
  --out research/qoi-next/fastpath/results/bench_o2_sse2.json
python3 research/qoi-next/fastpath/make_tables.py
```

一键重建/测试/主测量/重复测量/ISA 敏感性/汇总：`bash research/qoi-next/fastpath/run_all.sh`（会重建 `bin/qoi-next-research/build-fastpath/{,ssse3,avx2}`，全部写入范围合法）。`--scenarios` 可用逗号前缀过滤；`--cpu` 默认 1；`--help` 未实现（参数列表见 `fastpath_bench.cpp` main）。

## 9. 文件清单

- 解码器：`qn_fast_decode.hpp`；编码器：`qn_fast_encode.hpp`；
- 基准：`fastpath_bench.cpp`；验证：`fastpath_test.cpp`；
- 构建/运行/汇总：`build.sh`、`run_all.sh`、`summarize.py`、`make_tables.py`；
- 原始 JSON/日志：`results/bench_o2_sse2.json`、`results/bench_o2_sse2_photo_repeat.json`、`results/bench_o2_ssse3_photo.json`、`results/bench_o2_avx2_photo.json` 及对应 `.log`；自动表：`results/SUMMARY.md`；测试日志：`results/fastpath_test.log`（若运行 run_all.sh 生成）。
- 编译产物（不入库）：`bin/qoi-next-research/build-fastpath/{fastpath_test,fastpath_bench,qoi_next_proto.o}` 与 `ssse3/`、`avx2/` 子目录。