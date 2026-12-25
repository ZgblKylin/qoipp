# QOI Next 第五轮 isa-opt：x86 ISA/架构优化与 AArch64 功能交叉验证报告

对应共享任务 **task-26**（第五轮，工作流 isa-opt）。工作目录 Windows: E:\Git\qoipp\.agents\worktrees\feat-qoi-next；WSL: /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next。写入仅 research/qoi-next/isa-opt/ 与 bin/qoi-next-research/build-isa-opt/；未修改 lean-hot/ 等其它目录，未执行 git add/commit/stage。本报告只对 {2,4,5} 单 Slice、无字典、无 alpha、无 INDEX 的 lean-hot 解码子集做 ISA/架构实验；编码器未改（与 lean-hot/lean-tiers 逐字节同源，sha256 12c4b58b…）。

## 0. 结论摘要

- **x86 专用实现收益明确，但主要来自“去 guard / 去逐块 tag 计数 + pshufb + AVX2 VEX 编码”的组合，而不是单开编译开关**。在 lean-hot {2,4,5} SIMD 解码上，真实 win_img28/nv12 的 instr/B 从 **2.742 → 1.929（0.703×，−29.7%）**；photo/nv12 2.585 → **1.840（0.712×）**；win_img0/nv12 3.023 → **2.083（0.689×）**；UI/gradient/noise 也降 22–31%。仅加编译开关（未改源码）时：-O2 -mssse3 基本不变（2.742），-O2 -mavx2 降到 2.406（−12.3%）。我们的 constexpr 查找表（去掉 __cxa_guard 检查）与按组计 tag 再贡献约 −13%（opt_sse2 → 2.384）；pshufb bcast_last 再贡献约 −7%（opt_ssse3 → 2.227）；AVX2 VEX 3-operand 再贡献约 −13%（opt_avx2 → 1.929）。
- **branch-miss/B 在所有变体上几乎不变**：win_img28/nv12 约 **0.0204–0.0206/B**（约 282k misses/帧），win_img0/nv12 约 **0.0140–0.0143/B**，photo 约 0.0036/B。把 tag 分支顺序改为 DIFF4,DIFF2,RUN,RAW,DIFF5（d1）或改成 switch 跳转表（d2）都没有降低 branch miss；因此“真实 4K 的 branch miss 瓶颈”不是靠 ISA 或派发重排能消除的，仍是主要剩余瓶颈（占 win28 硬件 cycles 约 20–30%）。
- **真实 4K 同轮配对加速约 1.2–1.35×**（每二进制内独立 -O2 SSE2 基线 TU，同轮 25 样本中位配对）：正式高负载轮（loadavg 4.51–5.72，存在其它工作流并发）win_img28/nv12 的 opt_avx2 speedup 1.24/1.29/1.14（中位 1.24×）、硬件 cycles 加速 1.16–1.26×；win_img28/i420 1.19/1.11/1.19（中位 1.19×）；win_img0/nv12 1.33/1.21/1.28（中位 1.28×）。
- **Non-temporal store（NT）只对 ≥8 MiB、16B 对齐的完整 4K 帧启用**，形式上是可选加分项：正式轮里 opt_avx2_nt 在 win_img0/nv12 三轮 **2191/2390/2016 MP/s，3/3 ≥2G**（同轮配对 1.36–1.39×），而 opt_avx2 为 0/3（1663–1864 MP/s）；win_img28/nv12 为 1904/2079/2011（2/3），i420 1/3。NT 未改变 instr/B 或 branch miss/B，改变的是内存流量（绕过 RFO/减少 L3 污染）；其收益依赖并发与工作集，见 §5.4。
- **能否把真实 4K 稳定推至 ≥2 G**：可以，但余量薄且依赖安静条件：在任务指定的安静复测窗口（loadavg 2.15→1.62，6 变体×25×3 轮）中，opt_avx2 在 win_img28/nv12、win_img28/i420、win_img0/nv12 三个真实 4K 场景均为 **3/3 轮 ≥2G**（最低 2187/2073/2081 MP/s，余量约 +9.4%/+3.7%/+4.1%）；同轮配对加速 1.12–1.29×。但正式高负载轮（loadavg 4.51–5.72）opt_avx2 三个场景均为 0/3（1688–1887/1776–1887/1852–1864），说明距离“在任意并发条件下都稳定 ≥2G”仍有差距；仅 -mavx2 flags（1/3、1/3、1/3）或 SSSE3 专版（1/3、2/3、2/3）不足。NT（8 MiB）在正式高负载轮使 win0/nv12 3/3，但安静轮 2/3、无一致优势。
- **AArch64 功能交叉编译通过，只证明正确性**：aarch64-linux-gnu-g++ 16.2.0，-O2 -DNDEBUG -std=c++14 -mcpu=cortex-a76 -static，生成静态 AArch64 ELF；QEMU_CPU=cortex-a76 下最小驱动 **8,054 checks / 0 failures**（720 frames、1440 decodes、853 error cases，3 布局×12 尺寸×4 图案×5 策略 + 错误路径）；完整 lean-hot 套件 **33,245 checks / 0 failures**（其中 4,920 项原版对照 0 failures），102,376 严格前缀全部拒绝且 parity_bad=0，50,515 单 bit 变异 parity_bad=0。AArch64 构建走标量 QNL_HAVE_SSE2=0 路径（未实现 NEON，SSSE3/AVX2 优化为 x86 专用）；QEMU 耗时/指令数不构成任何性能、周期或代码生成结论。
- **正确性**：x86 下 base_sse2、opt_ssse3、opt_avx2、opt_avx2_d1、opt_avx2_d2、opt_avx2_nt、opt_avx2_nt_all 七套构建均为 **33,250 checks / 0 failures（4,920 原版对照 / 0 failures）**；每个基准样本 decode 后 memcmp 原图；8 场景码流 SHA-256/bpp/tags 在 10 变体×3 轮共 30 个 JSON 中完全一致（8/8 场景，0 failures）；bpp 与第四轮完全一致（photo 908,650 B / 6.9324 bpp；win_img28 6,057,162 B / 5.2580 bpp；win_img0 4,456,446 B / 3.8684 bpp）。

## 1. 实现与优化点（research/qoi-next/isa-opt/qn_isa_decode.hpp）

qn_isa_decode.hpp 从 lean-hot/qn_lean_decode.hpp（sha256 7306989d…）复制演化；未改动的冻结副本 qn_lean_base_decode.hpp（sha256 与 lean-hot 完全相同）用于基线构建。默认宏下，qn_isa_decode 与 lean-hot 的语义相同；新增行为全部由编译开关控制，并在测试中与 lean-tiers 原版逐字节/逐状态对照。

1. **constexpr 查找表，消除每块 __cxa_guard 检查**（QN_ISA_CONST_TABLES，默认 1）。原实现的 lean_tables<MASK>() 是函数局部静态对象，动态构造函数使 expand2/expand5/expand6 的每个调用点都生成 __cxa_guard 变量加载、test 和条件分支；现改为 C++14 constexpr 在编译期构造 namespace-scope 只读表。汇编中 _ZGV guard 引用从基线（每策略多份实例）降为 0；DIFF2/DIFF5 handler 每块少一次 guard 加载/测试/分支。
2. **按组计 tag，去掉热路径逐块 tags++**。固定几何下任何无错误的解码遍历读到的 tag 数恒等于 expected_full_tags(layout,W,H)；因此 4:2:0 全几何 SIMD 路径每 32×2 组成功后 tags += 6，RGB24 SIMD 每 16 像素组 tags += 3（边界 fallback 的 decode_block_edge_scalar 使用局部 dummy 计数，不重复计入）。最终仍按原顺序检查 p != end → DEC_ERR_TRAILING、tags != 头 total_tags → DEC_ERR_CORRUPT；错误返回时机与优先级不变。汇编中每块原本的 movl/addl/movl 内存读改写消失。
3. **SSSE3 pshufb 广播左值**（QNL_HAVE_SSSE3，由 -mssse3/-mavx2 自动启用；QN_ISA_NO_PSHUFB 可关）。bcast_last 从 SSE2 的 psrldq+punpcklbw+punpcklwd+pshufd（4 条）变为单条 pshufb（掩码常量 15 与 expand4 的 0x0F 常量被编译器 CSE 为同一寄存器）；bcast(v) 也改为 pshufb 零掩码。它同时缩短块间 leftv 循环携带依赖链（5→2 cycles 量级），但真实 4K 下该链不是主瓶颈。RUN/RAW 本身已是单次 16B 向量 store / load+store，无进一步专用化空间；DIFF2 的 4 次 LUT 查询（256 项 lut2）保留——我们评估过 pshufb 位展开（约 15–17 条 ALU/4 次查表），指令数优势不明确，未纳入主变体。
4. **AVX2 / VEX 编码**（-O2 -mavx2）：不改源码，GCC 把 SSE2 intrinsics 编成 3-operand VEX（vpaddb/vpslldq/vpand 等），去掉大量 movdqa 复制；pshufb 使用 vpshufb；前缀和 4 级 pslldq+paddb 从 12 条降到 8 条（每 DIFF 块）。-O2 -mavx2 单独作用在未改源码上已降 instr/B 12–13%；与第 1–3 项叠加为 29–31%。
5. **派发实验（未采纳，仅诊断）**：QN_ISA_DISPATCH=1 把标签检查顺序改为 DIFF4→DIFF2→RUN→RAW→DIFF5（win28 分布 DIFF2 30% > RUN 16%）；=2 用 switch(tag) 让 GCC 生成跳转表（汇编中 hot 循环出现 jmp *）。两者 instr/B、branch miss/B 与 opt_avx2 相同（0.0204/B），没有收益，说明 branch miss 不是简单重排/跳表能消除的。
6. **Non-temporal store（QN_ISA_NT，仅 opt_avx2_nt / nt_all / d1_nt / d2_nt）**：在完整几何（W%32==0、H 偶）的 4:2:0 SIMD 路径上，若 dst 16B 对齐且 need ≥ QN_ISA_NT_MIN_BYTES（默认 8 MiB，即真实 3840×2400 的 13,824,000 B；1024² 的 1,572,864 B 走普通 store），Y 块、I420 U/V 块用 _mm_stream_si128 写输出；NV12 的 U/V 仍先解码到 16B 栈块（普通 store），再用 interleave_uv16<true> 以两条 16B stream store 写交织 UV。非 NT 路径、未对齐 dst、小帧与 generic 路径保持普通 store；NT 路径返回前（含组错误提前返回）调用 _mm_sfence()。nt_all 把阈值设为 0，用来观察小帧上 NT 的影响。
7. **不变式**：无字典/INDEX/alpha/单 Slice/LEFT/16 样本/32 B 头未变；编码器与格式未改；输出缓冲与输入不重叠（与原 API 约束一致，未新增 in-place 支持）。

## 2. 环境、变体与测量方法

- 环境（WSL2 x86-64）：Intel Core i9-9900K @ 3.60 GHz，16 逻辑核，Linux 6.18.58.1-microsoft-standard-WSL2；g++ 16.2.1 20260810；主构建 -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter（SSE2 基线，无 -march）。AArch64：aarch64-linux-gnu-g++ 16.2.0 + qemu-aarch64（binfmt_misc 直接执行 AArch64 ELF，QEMU_CPU=cortex-a76）。
- 变体（build.sh 按变体选头文件/编译参数；每个变体独立 include shim 与二进制）：
  - base_sse2：未改动 lean-hot 头（qn_lean_base_decode.hpp），-O2；
  - mssse3_flags / mavx2_flags：同一未改动头，仅 -O2 -mssse3 / -O2 -mavx2；
  - opt_sse2：qn_isa_decode.hpp，-O2（仅 constexpr LUT + 按组 tags，无 pshufb/VEX）；
  - opt_ssse3：qn_isa_decode.hpp，-O2 -mssse3（+ pshufb）；
  - opt_avx2：qn_isa_decode.hpp，-O2 -mavx2（+ VEX；主推荐构建）；
  - opt_avx2_d1 / d2：opt_avx2 + QN_ISA_DISPATCH=1/2；
  - opt_avx2_nt：opt_avx2 + QN_ISA_NT=1（8 MiB 阈值）；
  - opt_avx2_nt_all：opt_avx2 + QN_ISA_NT=1 + QN_ISA_NT_MIN_BYTES=0；
  - opt_avx2_d1_nt / d2_nt：派发+NT 组合（只进安静复测备选，未进正式 3 轮表）。
- 程序：isa_bench.cpp（同一源码按变体编译；decode-only，只测 {2,4,5} SIMD 解码）。每个二进制内有两个 op：isa（所选头+flags 的本变体解码器）与 sse2-baseline（另一编译单元 base_decode_tu.cpp，由未改动 lean-hot 头经 sed 改 namespace 为 qnbase，固定 -O2 SSE2 编译，经 extern "C" 调用）。因此每一轮、每一场景的 speedup/cycles 加速都是同进程、同缓冲、同码流的配对结果。样本按 (sample_index+op_index)%2 轮转交替；每样本 decode 后 memcmp 原图；预编码阶段对 2_4_5 做 scalar+SIMD 往返自检，并记录 stream SHA-256、bpp、tags。
- 采样：25 样本/轮，warmup 3；正式 3 轮（loadavg 4.51–5.72，C 段并发明显）+ 安静复测 3 轮（见 §5.3）。绑核：taskset -c 5 + 程序内 sched_setaffinity 到 CPU5（JSON cpu_pinned=5，sched_getcpu_start=5）。时间 CLOCK_MONOTONIC_RAW 中位与线性插值 P95；perf_event_open（per-thread，exclude_kernel=1、exclude_hv=1）采集 cycles/instructions/branch-instructions/branch-misses；所有 JSON perf_available=true、multiplexed=false。MP/s 按 25 样本中位耗时计算；bpp 含 32 B 头；instr/B、miss/B、cycles/B 按原始帧字节归一（4K=13,824,000 B，1024²=1,572,864 B）。
- 场景与 lean-hot 完全同生成代码/数据：photo、ui、gradient、noise 1024²（qoypp_bench::generate_planar + make_layout_image）；真实 win_img28 3840×2400 nv12/i420、win_img0 3840×2400 nv12（bin/qoi-next-research/data/real/）；共 8 场景。任务要求的 7 场景全部覆盖（另含 gradient/nv12 参照）。码流与第四轮一致（photo 908,650 B、win28 6,057,162 B、win0 4,456,446 B、ui 290,866 B、gradient 388,228 B、noise 1,671,200 B）。

## 3. 正确性、码流一致性与 AArch64

### 3.1 x86 原生正确性（isa_codec_test，33,250 checks）

isa_codec_test.cpp 由 lean-hot/lean_codec_test.cpp 生成（仅替换 include 为 qn_isa_decode/qn_isa_encode 与汇总前缀）；包含 20 尺寸×3 布局×3 图案×5 策略矩阵、档位边界/禁用标签/错误路径、1024² 生成图、真实 win_img28 3840×2400、NV12↔I420 转换、热点标签专项、102,376 严格前缀、50,515 单 bit 变异、与 lean-tiers 原版的 4,920 项逐字节/状态对照。日志在 results/test_logs/。

| 构建 | checks | failures | 原版对照 checks / failures | 备注 |
|---|---:|---:|---|---|
| base_sse2 | 33,250 | 0 | 4,920 / 0 | 未改动 lean-hot 头；与第四轮一致 |
| opt_ssse3 | 33,250 | 0 | 4,920 / 0 | pshufb 路径 |
| opt_avx2 | 33,250 | 0 | 4,920 / 0 | VEX+pshufb+constexpr+group tags |
| opt_avx2_d1 | 33,250 | 0 | 4,920 / 0 | 重排派发 |
| opt_avx2_d2 | 33,250 | 0 | 4,920 / 0 | switch 跳转表 |
| opt_avx2_nt | 33,250 | 0 | 4,920 / 0 | NT 路径由真实 win_img28 4K 帧覆盖（13.8 MiB ≥ 8 MiB 阈值） |
| opt_avx2_nt_all | 33,250 | 0 | 4,920 / 0 | NT 阈值 0：1024²/64² 等生成帧也走 NT，全部通过 |

opt_sse2 是 opt 头在无 pshufb/VEX（-O2）下的消融构建，未单列完整测试（其两条改动——constexpr LUT 与按组 tag——均包含在已测的 opt_ssse3/opt_avx2 中）；mssse3_flags/mavx2_flags 用未改动头，正式基准的预编码 scalar+SIMD 往返与逐样本 memcmp 均通过，未另建 33,250 测试二进制（语义同 base_sse2）。opt_avx2_nt_all 的 33,250 通过表示 NT store 在小帧/大帧的完整几何热路径均保持逐字节一致；测试中 generic/短尾/非对齐路径仍走普通 store。

### 3.2 码流/bpp 跨变体一致性

- 30 个正式 JSON（10 变体×3 轮）×8 场景：每个场景的 encoded_bytes、bpp、stream_sha256、tags 完全一致；summarize 输出 stream consistency 8 checks / 0 failures。
- 各场景码流与第四轮 lean-hot 结果一致：photo/nv12=i420 **908,650 B / 6.9324 bpp**（tags: 0/264/91715/2048/4277 = RUN/T2/T4/RAW/T5，与第四轮一致）；win_img28/nv12=i420 **6,057,162 B / 5.2580 bpp**；win_img0/nv12 **4,456,446 B / 3.8684 bpp**；ui/nv12 290,866 B / 2.2191；gradient/nv12 388,228 B / 2.9619；noise/nv12 1,671,200 B / 12.7502。编码器未改、bpp 未变。

### 3.3 AArch64 功能交叉编译与 QEMU 正确性（只证明正确性）

脚本：research/qoi-next/isa-opt/arm64/build_and_test.sh；日志：research/qoi-next/isa-opt/arm64/logs/；二进制：bin/qoi-next-research/build-isa-opt/arm64/{arm64_min_driver,isa_codec_test}。编译命令要点：

    aarch64-linux-gnu-g++ -O2 -DNDEBUG -std=c++14 -mcpu=cortex-a76 -static -Wall -Wextra -Wno-unused-parameter \
      -I.../arm64/include -Iresearch/qoi-next/isa-opt -I.../arm64/ref -Ibenchmark -Iinclude \
      isa_codec_test.cpp benchmark/bench_image.cpp benchmark/qoypp_bench_image.cpp -lm -o isa_codec_test

运行：在仓库根执行 timeout --foreground 1800s env QEMU_CPU=cortex-a76 bin/qoi-next-research/build-isa-opt/arm64/<bin>（binfmt_misc 直接执行 AArch64 ELF，进程实际由 /usr/bin/qemu-aarch64 执行；QEMU_CPU=cortex-a76 被接受）。

| 驱动 | 覆盖 | 结果 | 退出码 | QEMU 耗时 |
|---|---|---|---:|---:|
| arm64_min_driver | 3 布局(RGB24/I420/NV12)×12 尺寸(1×1…65×65、280×175) ×4 图案 ×5 策略，scalar+SIMD flags 两路往返；header/参数/容量/截断/trailing/total_tags 等错误 853 项；确定性重编码/头字段 | **8,054 checks / 0 failures**（720 frames，1440 decodes，853 error cases） | 0 | 1 s |
| isa_codec_test（lean-hot 完整套件） | 33,250 项全集（ARM 标量路径；5 项 QNL_HAVE_SSE2 专属内核单测按宏跳过 → 33,245） | **33,245 checks / 0 failures**；原版对照 4,920 / 0；102,376 前缀 accepted=0 parity_bad=0；50,515 变异 accepted=46,062 parity_bad=0 | 0 | 74 s |

二进制事实：file 显示 ELF 64-bit LSB executable, ARM aarch64, statically linked；readelf Machine AArch64、无 PT_INTERP（静态）；sha256 记录在 arm64/logs/binary_*.txt。qn_isa_decode.hpp sha256 375415e1…（与 ARM include shim 一致）。

**限制**：AArch64 上 __SSE2__ 未定义，QNL_HAVE_SSE2=0，解码全走与 lean-hot 相同的标量块路径（本任务未实现 NEON）；因此 ARM 结果只证明该子集在 AArch64 标量路径/constexpr 表下的功能正确性、可构建性与 QEMU 运行，不验证 SSSE3/AVX2 代码（x86 专用），也不提供任何性能、周期、指令数、代码生成质量或 Cortex-A76 实机结论。

## 4. 正式高负载轮结果（10 变体 × 8 场景 × 25 样本 × 3 轮，CPU5）

- 负载：30 个 JSON 的起始 loadavg 范围 **4.51–5.72**（1-min），运行期间有其它第五轮工作流（geometry、dict-tiers、alpha、corpus-hot 等）编译/基准并发；绝对 MP/s 轮间波动大（例如 win_img28/nv12 的 base 轮间 1491–1932 MP/s）。硬件计数 instr/B、branch-miss/B 与同轮配对的 cycles 加速、速度比是更可靠的证据。所有 perf 计数 perf_available=true、无 multiplexing。
- 稳定计数（全部场景×变体见 results/summary.csv / summary.json；下表为关键场景）：

| 场景 | bpp | base instr/B | mssse3_flags | mavx2_flags | opt_sse2 | opt_ssse3 | opt_avx2 | opt_avx2/base | base miss/B | opt_avx2 miss/B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 6.9324 | 2.585 | 2.585 | 2.262 | 2.355 | 2.168 | 1.840 | 0.712 | 0.0036 | 0.0036 |
| photo/i420 | 6.9324 | 2.531 | 2.531 | 2.222 | 2.303 | 2.116 | 1.810 | 0.715 | 0.0039 | 0.0036 |
| ui/nv12 | 2.2191 | 1.215 | 1.215 | 1.179 | 1.005 | 0.977 | 0.943 | 0.776 | 0.0007 | 0.0008 |
| gradient/nv12 | 2.9619 | 2.873 | 2.873 | 2.492 | 2.397 | 2.270 | 1.972 | 0.686 | 0.0004 | 0.0004 |
| noise/nv12 | 12.7502 | 1.604 | 1.604 | 1.582 | 1.415 | 1.238 | 1.218 | 0.759 | 0.0003 | 0.0003 |
| real/win_img28/nv12 | 5.2580 | 2.742 | 2.742 | 2.406 | 2.384 | 2.227 | **1.929** | **0.703** | **0.0204** | **0.0205** |
| real/win_img28/i420 | 5.2580 | 2.651 | 2.651 | 2.365 | 2.332 | 2.175 | **1.893** | 0.714 | 0.0204 | 0.0204 |
| real/win_img0/nv12 | 3.8684 | 3.023 | 3.023 | 2.630 | 2.545 | 2.401 | **2.083** | 0.689 | 0.0140 | 0.0143 |

- 真实 4K 与 photo 的逐轮 MP/s、P95、同轮配对 speedup 与硬件 cycles 加速（完整 8 场景×10 变体见 results/TABLES_formal.md；原始逐样本数据在 results/round{1,2,3}/<variant>.json）：

**photo/nv12**（bpp 6.9324，908,650 B；正式高负载轮）

| 变体 | MP/s R1/R2/R3 | ≥2G | speedup R1/R2/R3（中位） | 硬件 cycles 加速 R1/R2/R3（中位） | P95 µs R1/R2/R3 |
|---|---|---:|---|---|---|
| base_sse2 | 1873/2195/3303 | 2/3 | 1.00/0.86/1.02（1.00×） | — | 879/644/533 |
| mssse3_flags | 2010/2819/2243 | 3/3 | 0.97/1.08/0.98（0.98×） | — | 612/633/635 |
| mavx2_flags | 2942/2129/3287 | 3/3 | 1.07/1.01/1.02（1.02×） | — | 516/615/479 |
| opt_sse2 | 2072/2017/2781 | 3/3 | 1.07/1.03/1.04（1.04×） | — | 1046/902/678 |
| opt_ssse3 | 2333/2101/2386 | 3/3 | 1.22/1.19/1.22（1.22×） | — | 511/661/940 |
| opt_avx2 | 2440/2658/3192 | 3/3 | 1.28/1.36/1.16（1.28×） | 1.33/1.37/1.14（1.33×） | 495/734/521 |
| opt_avx2_d1 | 2948/2917/2485 | 3/3 | 1.38/1.53/1.35（1.38×） | — | 526/607/622 |
| opt_avx2_d2 | 2832/2712/3708 | 3/3 | 1.33/1.33/1.28（1.33×） | — | 448/467/481 |
| opt_avx2_nt | 2632/2610/4077 | 3/3 | 1.32/1.32/1.22（1.32×） | — | 472/1048/503 |
| opt_avx2_nt_all | 2992/4240/3174 | 3/3 | 1.21/1.29/1.19（1.21×） | — | 429/349/976 |

**real/win_img28/nv12**（bpp 5.2580，6,057,162 B；正式高负载轮）

| 变体 | MP/s R1/R2/R3 | ≥2G | speedup R1/R2/R3（中位） | 硬件 cycles 加速 R1/R2/R3（中位） | P95 µs R1/R2/R3 |
|---|---|---:|---|---|---|
| base_sse2 | 1491/1803/1932 | 0/3 | 1.02/0.96/1.11（1.02×） | — | 8068/6894/6172 |
| mssse3_flags | 1590/1437/1666 | 0/3 | 0.90/0.97/1.00（0.97×） | — | 6960/9200/7516 |
| mavx2_flags | 1886/1437/1874 | 0/3 | 1.16/1.06/1.10（1.10×） | — | 5961/8859/5813 |
| opt_sse2 | 1687/1684/1554 | 0/3 | 1.10/1.09/1.07（1.09×） | — | 6813/6541/6742 |
| opt_ssse3 | 1554/1669/2031 | 1/3 | 1.09/1.19/1.06（1.09×） | — | 8934/7814/6034 |
| opt_avx2 | 1688/1666/1887 | 0/3 | 1.24/1.29/1.14（1.24×） | 1.26/1.23/1.16（1.23×） | 7095/8516/6612 |
| opt_avx2_d1 | 1875/1827/2059 | 1/3 | 1.27/1.13/1.27（1.27×） | — | 6191/6315/5913 |
| opt_avx2_d2 | 1860/1930/2052 | 1/3 | 1.25/1.32/1.21（1.25×） | — | 6342/6255/6502 |
| opt_avx2_nt | 1904/2079/2011 | 2/3 | 1.23/1.19/1.19（1.19×） | 1.21/1.20/1.20（1.20×） | 6838/5709/6374 |
| opt_avx2_nt_all | 1867/2262/1857 | 1/3 | 1.27/1.20/1.23（1.23×） | — | 5927/5202/5932 |

**real/win_img28/i420**（正式高负载轮）

| 变体 | MP/s R1/R2/R3 | ≥2G | speedup 中位 | P95 µs R1/R2/R3 |
|---|---|---:|---:|---|
| base_sse2 | 1416/1729/1864 | 0/3 | 1.03× | 9430/7000/6608 |
| mavx2_flags | 1648/1496/1985 | 0/3 | 1.06× | 6680/9796/6291 |
| opt_ssse3 | 1896/1710/1855 | 0/3 | 1.11× | 5769/8021/6012 |
| opt_avx2 | 1776/1660/1887 | 0/3 | 1.19× | 6606/6952/5879 |
| opt_avx2_d1 | 1735/1837/1953 | 0/3 | 1.13× | 6488/7534/6358 |
| opt_avx2_d2 | 1823/1901/1970 | 0/3 | 1.17× | 5914/6485/5821 |
| opt_avx2_nt | 1850/2035/1912 | 1/3 | 1.11× | 6328/6559/5680 |
| opt_avx2_nt_all | 1757/2173/2055 | 2/3 | 1.19× | 6976/5644/6026 |

**real/win_img0/nv12**（正式高负载轮）

| 变体 | MP/s R1/R2/R3 | ≥2G | speedup R1/R2/R3（中位） | P95 µs R1/R2/R3 |
|---|---|---:|---|---|
| base_sse2 | 1614/1562/1690 | 0/3 | 1.01/0.99/0.92（0.99×） | 7422/9539/7223 |
| mavx2_flags | 1764/1450/1946 | 0/3 | 1.05/1.03/1.02（1.03×） | 6171/9087/6400 |
| opt_sse2 | 1731/1706/1798 | 0/3 | 1.09/1.16/1.09（1.09×） | 6886/7105/6010 |
| opt_ssse3 | 1784/1745/1723 | 0/3 | 1.18/1.20/1.12（1.18×） | 7371/9642/6474 |
| opt_avx2 | 1852/1663/1864 | 0/3 | 1.33/1.21/1.28（1.28×） | 6261/7206/9612 |
| opt_avx2_d1 | 1880/2096/2428 | 2/3 | 1.31/1.34/1.35（1.34×） | 6694/5789/4831 |
| opt_avx2_d2 | 1871/1896/2489 | 1/3 | 1.35/1.30/1.42（1.35×） | 6375/7604/5547 |
| opt_avx2_nt | 2191/2390/2016 | **3/3** | 1.36/1.39/1.37（1.37×） | 5083/5388/5710 |
| opt_avx2_nt_all | 2007/2556/2067 | **3/3** | 1.19/1.30/1.34（1.30×） | 5870/4132/6329 |

- 其它场景（正式高负载轮，MP/s 中位/≥2G）：ui/nv12 全部变体 3/3 ≥2G（约 4.0–8.3 G）；noise/nv12 全部 3/3（2.3–5.3 G）；gradient/nv12 除 base 2/3 外全部 3/3（约 2.0–4.5 G）。完整表见 results/TABLES_formal.md 与 results/bench_all.csv。
- 真实 4K 验收（正式高负载轮，见 results/acceptance.csv）：opt_avx2_nt 达到 win_img0/nv12 **3/3 ≥2G**、win_img28/nv12 2/3、win_img28/i420 1/3；opt_avx2 0/3、0/3、0/3；base 全 0/3。但在负载 4.5–5.7 下，这些绝对 MP/s 明显被压低（同轮配对基数也低）；是否稳定 ≥2G 以 §5.3 安静复测为准。

## 4b. 安静复测结果（6 变体 × 8 场景 × 25 样本 × 3 轮，CPU5；loadavg 2.15 → 1.62）

- **运行方式与负载**：lead 批准优先窗口；quiet_when_idle.sh 在 17:14:50–17:15:01 UTC 观察到 loadavg 2.35/2.15 且无 build-*/cc1plus 进程后，于 17:15:01Z 启动 6 变体×3 轮（round 4/5/6，每轮变体顺序轮转；round 4 顺序 opt_avx2, opt_avx2_nt, opt_avx2_nt_all, base_sse2, mavx2_flags, opt_ssse3，round 5/6 依次轮转），17:16:20Z 结束。起始 loadavg **2.15**、结束 **1.62**；18 个 quiet JSON 的起始 loadavg 范围 **1.64–2.15**（1-min）。期间无其它 33k 测试或基准进程；但仍有约 0.6–1.0 的残余可运行负载（loadavg 1.6–2.0 包含本基准自身约 1.0）。**base_sse2 的 R4/R5 明显被拖慢**：该二进制内 isa 与 sse2-baseline 两 op 同为未改头代码，paired self ratio 1.00/0.99/0.94，而其 R4/R5 绝对 MP/s 只有 1231/1318（win28/nv12）和 1239/1534（win0/nv12），同轮其它二进制的 baseline op 约 1.7–1.9 G。这说明绝对 MP/s 仍受环境波动影响，需结合同轮配对 speedup/cycles 阅读；下表如实列出绝对数与配对结果，不使用 base_sse2 R4/R5 的绝对数作为基线能力。
- **稳定计数与正式轮完全一致**：instr/B（opt_avx2 / base）：photo/nv12 1.840/2.585（0.712×）、win_img28/nv12 1.929/2.742（0.703×）、win_img28/i420 1.893/2.651（0.714×）、win_img0/nv12 2.083/3.023（0.689×）；branch miss/B 完全不变（0.0036/0.0204/0.0202/0.0140）。opt_avx2 的硬件 cycles 加速（配对）中位：photo/nv12 1.32×、photo/i420 1.34×、win_img28/nv12 1.24×、win_img28/i420 1.09×、win_img0/nv12 1.29×。
- 安静轮 6 变体在真实 4K 三个场景的逐轮 MP/s、≥2G、配对 speedup、硬件 cycles 加速（P95 与其它场景见 results/quiet_TABLES.md）：

**real/win_img28/nv12**（bpp 5.2580，6,057,162 B）

| 变体 | MP/s R4/R5/R6 | ≥2G | speedup R4/R5/R6（中位） | 硬件 cycles 加速 R4/R5/R6（中位） | P95 µs R4/R5/R6 |
|---|---|---:|---|---|---|
| base_sse2 | 1231/1318/1832 | 0/3 | 1.06/1.11/1.01（1.06×）* | 0.99/1.02/1.01（1.01×） | 10496/12605/6171 |
| mavx2_flags | 993/2026/1898 | 1/3 | 0.87/1.06/1.03（1.03×） | 1.07/1.05/1.06（1.06×） | 14253/5235/6278 |
| opt_ssse3 | 1586/1994/2205 | 1/3 | 1.14/1.14/1.23（1.14×） | 1.06/1.14/1.24（1.14×） | 9188/5705/5391 |
| **opt_avx2** | **2187/2195/2358** | **3/3** | **1.22/1.26/1.26（1.26×）** | **1.21/1.28/1.24（1.24×）** | 5131/4811/4494 |
| opt_avx2_nt | 1862/2020/2216 | 2/3 | 1.17/1.17/1.22（1.17×） | 1.21/1.19/1.19（1.19×） | 5848/6093/4598 |
| opt_avx2_nt_all | 1715/2089/2345 | 2/3 | 1.35/1.25/1.23（1.25×） | 1.29/1.23/1.22（1.23×） | 10521/5385/4625 |

*base_sse2 的 isa 与 baseline 同为未改头；R4/R5 两 op 都慢，paired ratio≈1.0 证明是环境而非代码差异。

**real/win_img28/i420**（bpp 5.2580，6,057,162 B）

| 变体 | MP/s R4/R5/R6 | ≥2G | speedup R4/R5/R6（中位） | 硬件 cycles 加速 R4/R5/R6（中位） | P95 µs R4/R5/R6 |
|---|---|---:|---|---|---|
| base_sse2 | 1189/1874/1990 | 0/3 | 1.01/1.02/0.99（1.01×） | 1.00/1.02/1.00（1.00×） | 12985/6184/5548 |
| mavx2_flags | 1507/2045/1933 | 1/3 | 1.12/1.04/0.98（1.04×） | 1.05/0.99/0.97（0.99×） | 8933/6174/6050 |
| opt_ssse3 | 1925/2125/2155 | 2/3 | 1.09/1.10/1.10（1.10×） | 1.18/1.11/1.09（1.11×） | 6647/5928/5153 |
| **opt_avx2** | **2073/2240/2106** | **3/3** | **1.12/1.25/1.08（1.12×）** | **1.08/1.23/1.09（1.09×）** | 5460/5289/5577 |
| opt_avx2_nt | 2088/2295/2193 | 3/3 | 1.13/1.14/1.09（1.13×） | 1.18/1.16/1.12（1.16×） | 5958/4770/5376 |
| opt_avx2_nt_all | 1318/2172/2115 | 2/3 | 1.03/1.21/1.14（1.14×） | 1.17/1.17/1.17（1.17×） | 13045/5511/5875 |

**real/win_img0/nv12**（bpp 3.8684，4,456,446 B）

| 变体 | MP/s R4/R5/R6 | ≥2G | speedup R4/R5/R6（中位） | 硬件 cycles 加速 R4/R5/R6（中位） | P95 µs R4/R5/R6 |
|---|---|---:|---|---|---|
| base_sse2 | 1239/1534/1959 | 0/3 | 1.02/1.02/0.98（1.02×） | 1.00/1.01/0.97（1.00×） | 12864/12643/5682 |
| mavx2_flags | 1314/2170/1964 | 1/3 | 1.31/1.13/1.14（1.14×） | 1.09/1.16/1.12（1.12×） | 12420/6450/6163 |
| opt_ssse3 | 1609/2175/2311 | 2/3 | 1.29/1.14/1.17（1.17×） | 1.22/1.18/1.20（1.20×） | 8653/5131/4529 |
| **opt_avx2** | **2081/2477/2501** | **3/3** | **1.11/1.30/1.29（1.29×）** | **1.18/1.37/1.29（1.29×）** | 10865/4787/4157 |
| opt_avx2_nt | 2089/1769/2653 | 2/3 | 1.28/1.26/1.25（1.26×） | 1.32/1.25/1.27（1.27×） | 5985/7210/3929 |
| opt_avx2_nt_all | 2425/2300/2487 | 3/3 | 1.25/1.18/1.29（1.25×） | 1.22/1.20/1.26（1.22×） | 4806/4696/5139 |

- photo 两个布局在安静轮：opt_avx2 均 3/3 ≥2G（photo/nv12 4473/3351/4426 MP/s，配对 1.33× 中位；photo/i420 3957/4514/4220，1.40× 中位）；opt_ssse3 也 3/3（2239/3784/3993；2103/4014/3378）；mavx2_flags 2/3、3/3；base 1/3、2/3。ui/noise/gradient 所有变体基本 3/3（detailed in quiet_TABLES.md）。
- 安静轮真实 4K 验收汇总：

| 变体 | win28/nv12 ≥2G（MP/s 中位） | win28/i420 ≥2G | win0/nv12 ≥2G | 三轮全 ≥2G 的真实 4K 场景数 |
|---|---:|---:|---:|---:|
| base_sse2 | 0/3 (1318) | 0/3 | 0/3 | 0/3 |
| mavx2_flags | 1/3 (1898) | 1/3 | 1/3 | 0/3 |
| opt_ssse3 | 1/3 (1994) | 2/3 | 2/3 | 0/3 |
| **opt_avx2** | **3/3 (2195)** | **3/3** | **3/3** | **3/3** |
| opt_avx2_nt | 2/3 (2020) | 3/3 | 2/3 | 1/3 |
| opt_avx2_nt_all | 2/3 (2089) | 2/3 | 3/3 | 1/3 |

- 结论：在安静窗口，**opt_avx2（不带 NT）是唯一在三个真实 4K 场景全部 3/3 ≥2G 的统一构建**；最低轮 2187（win28/nv12）、2073（win28/i420）、2081（win0/nv12），余量分别约 +9.4%、+3.7%、+4.1%，属于“刚好稳定过线”，不是大幅余量。NT 变体（8 MiB）安静轮反而在 win28/nv12 与 win0 只有 2/3（其绝对值/配对 speedup 低于 opt_avx2），说明 NT 的收益依赖高并发/内存压力，安静条件下不推荐默认开启；正式高负载轮 NT 在 win0/nv12 3/3 是其唯一明确优势场景。

## 5. 讨论

### 5.1 收益归因（稳定计数）

- 未改源码仅 -mavx2：instr/B 0.88×（photo/win28）、0.87×（win0）；但正式轮配对加速只有约 1.02–1.10×（真实 4K），说明单纯 VEX 省指令被分支 miss/内存停顿吃掉一部分。-mssse3 单独对未改源码几乎无变化（GCC 没有把 bcast_last 自动改写成 pshufb）。
- opt_sse2（constexpr LUT + 按组 tag，-O2 无 SIMD 增强）：instr/B 0.84–0.91×；配对加速约 1.02–1.09×。这是纯“去 guard/去逐块 tag 计数”的收益，在真实 4K 与 photo 上均稳定为正。
- opt_ssse3（+pshufb bcast_last）：instr/B 0.79–0.84×；配对加速约 1.06–1.22×。
- opt_avx2（+VEX 3-operand）：真实 4K/photo 的 instr/B 0.69–0.72×（UI 0.776、noise 0.759、gradient 0.686）；配对加速约 1.19–1.36×（正式轮中位：photo/nv12 1.28×、win28/nv12 1.24×、win28/i420 1.19×、win0/nv12 1.28×；安静轮中位 photo 1.33×/1.40×、win28/nv12 1.26×、win28/i420 1.12×、win0 1.29×）。硬件 cycles 的同轮加速与 wall 加速基本一致（例如 win28/nv12 1.23× vs 1.24×），排除了“只是减少了被抢占时间”的解释。
- dispatch 重排（d1）与 switch 跳转表（d2）没有降低 branch miss（0.0204/B），instr/B 相同；它们相对 opt_avx2 的少量速度差异（d1/d2 在 win0 上 2/3、1/3；win28/nv12 1/3）落在并发波动范围内，不作为推荐改动。
- 剩余瓶颈：真实 4K 的 branch miss/B 是 photo 的 4–6 倍（0.0204 vs 0.0036），约 282k misses/帧；按 15–20 cycle/miss 估算约 4.2–5.6M cycles/帧，在 opt_avx2 的 win28/nv12 上仍占约 20–30% 硬件 cycles。opt_avx2 的硬件 cycles 加速（1.16–1.26×）小于指令减少（1.42×），说明 IPC 下降、内存/分支延迟占比上升；4K 工作集（原始 13.8 MB + 码流 6.1 MB > 16 MB L3、≫ L2）和共享宿主内存竞争仍是 ISA 之外的主因。

### 5.2 “-O2 编译/ISA 能否把真实 4K 推至 ≥2G？”

- **只加编译开关不够**：-mssse3 与 -mavx2 flags 的 instr/B 改善有限（0–12%），真实 4K 配对加速约 1.0–1.1×；在正式高负载轮里 mavx2_flags 在 win28/nv12 仅 0/3 ≥2G（绝对 1437–1886），与 base 无本质差别。
- **专用实现能把真实 4K 提高约 20–35% 并显著降指令**：opt_avx2 在 win28/nv12 同轮配对 1.24×（正式轮），opt_avx2_nt 在 win0/nv12 同轮 1.37× 且 3/3 ≥2G（即便在并发负载下）；photo 类仍 3/3 且余量增大。
- **是否“稳定 ≥2G”**：见 §5.3 安静复测；正式高负载轮只证明方向与硬件计数，不作为最终绝对吞吐判据。

### 5.3 安静复测（loadavg 条件与结果）

- **窗口与条件**：按 lead 协调，quiet_when_idle.sh 等待到 17:14:50–17:15:01 UTC 的 loadavg 2.35/2.15（且无 build-*/cc1plus 进程）后启动 6 变体×25 样本×3 轮，17:15:01–17:16:20Z；起始 loadavg 2.15、结束 1.62（18 个 JSON 起始范围 1.64–2.15）。这不是完全空载：仍有约 0.6–1.0 的残余可运行负载，且 base_sse2 二进制的 R4/R5 两轮明显被拖慢（isa 与 baseline 同为未改头，paired self ratio 1.00/0.99/0.94；绝对 MP/s 1231/1318 对其它二进制同轮 baseline 1.7–1.9 G）。因此报告同时给出绝对 MP/s 与同轮配对 speedup/cycles，结论以两者一致处为准。完整数据见 §4b、results/quiet_TABLES.md、results/quiet_summary.json、results/quiet_round{4,5,6}/。
- **能否把真实 4K 稳定推至 ≥2G**：
  - **可以（opt_avx2，在安静窗口内）**：win_img28/nv12 **2187/2195/2358 MP/s（3/3 ≥2G）**、win_img28/i420 **2073/2240/2106（3/3）**、win_img0/nv12 **2081/2477/2501（3/3）**；同轮 pairing speedup 中位 1.26×/1.12×/1.29×，硬件 cycles 加速中位 1.24×/1.09×/1.29×。对照同轮基线（约 1.7–1.9 G）与第四轮 lean-hot SSE2 的 1.76–2.28 G，提升方向与量级一致。**但余量仅约 +3.7%~+9.4%**（最低轮相对 2000），且正式高负载轮（loadavg 4.51–5.72）opt_avx2 三个场景均为 0/3（1688–1887 / 1776–1887 / 1852–1864），所以更准确的说法是“**在安静/低并发窗口可稳定 ≥2G；在 4.5+ 并发负载下不能保证**”。无法据此声称在任意共享宿主负载下稳定 ≥2G。
  - **仅 ISA 编译开关不够**：mavx2_flags 安静轮为 1/3、1/3、1/3（win28/nv12 中位 1898；配对 1.03×）；opt_ssse3 为 1/3、2/3、2/3（win28/nv12 中位 1994）。必须叠加 constexpr LUT/按组 tag + pshufb + AVX2 VEX 才能把三个真实 4K 全部推过 2G。
  - **NT（8 MiB）在安静窗口无一致优势**：opt_avx2_nt 安静轮 2/3、3/3、2/3（win28/nv12 中位 2020，win0 中位 2089），opt_avx2_nt_all 2/3、2/3、3/3；二者在 win28/nv12 与 win0 反而不如 opt_avx2。结合正式轮 NT 在 win0/nv12 3/3（2191/2390/2016）的收益，NT 只在并发/内存压力较大时有利，安静时略损或不稳定；**推荐默认用 opt_avx2，不默认启用 NT**，NT 作为高内存压力下的可选编译开关（并保留 8 MiB + 16B 对齐门控）。
  - **稳定性的边界**：安静复测只有 3 轮，且窗口内仍有残余负载使 base_sse2 R4/R5 明显变慢；opt_avx2 的 3/3 说明在该窗口内的一致达标，不意味着在 loadavg 4.5–5.7 的正式轮也能达标。若必须“任意并发也稳定 ≥2G”，剩余差距主要来自不能降低的 branch miss（约 282k misses/帧，占硬件 cycles 约 20–30%）与 4K 内存工作集，需要格式/算法层面改动（多 Slice、共享标签、内容自适应等，超出本任务）。

### 5.4 NT store 观察

- 正式高负载轮：opt_avx2_nt 在 win0/nv12 达到 2191/2390/2016 MP/s（3/3 ≥2G），同轮配对 1.36–1.39×；同轮 opt_avx2 只有 1852/1663/1864（0/3）。在 win_img28/nv12 上 nt 与 avx2 的 instr/B、miss/B 完全相同（NT 不改计算），硬件 cycles 加速接近（nt 1.20× vs avx2 1.23× 中位），绝对 MP/s 2/3 ≥2G 但受并发波动影响大；win_img28/i420 1/3（nt_all 2/3）。
- NT 只改变输出写流量：13.8 MB 4K 输出避免 RFO 读+写分配，减少约 13.8 MB/帧的缓存/内存流量并降低对 6 MB 码流的 L3 挤占。对 1024²（1.5 MB 输出，L3 可容纳）阈值 8 MiB 使 nt 与 avx2 走同一普通 store 路径；nt_all（阈值 0）在 photo/noise/gradient 上没有一致加速（正式轮 photo/nv12 配对 1.21–1.29×，与 opt_avx2 1.16–1.36× 重叠），因此推荐保留 8 MiB 阈值，而不是全局 NT。
- 风险与边界：NT 依赖 dst 16B 对齐与 W%32==0/H 偶的完整几何；未对齐或 generic 路径绝不使用 NT。测试已覆盖真实 4K 的 NT 路径（opt_avx2_nt / nt_all 全部 33,250 checks/0）；_mm_sfence() 在返回前保证可见性。未做 NUMA/多线程并发读输出等场景。

## 6. 局限与未解决项

- **负载**：正式 3 轮 loadavg 4.51–5.72，明显非独占；绝对 MP/s 轮间波动（如 win28/nv12 base 1491–1932；photo base 1873–3303）。本报告以 instr/B、miss/B、同轮配对 speedup 与配对硬件 cycles 为主要证据；安静复测见 §5.3，但仍为单机 WSL2、未锁频、未 cgroup 隔离，且共享宿主。perf 的 cycles/branch-miss 是 WSL2 虚拟化计数。
- **范围**：只测 {2,4,5} SIMD 解码（4:2:0 8 场景 + RGB24 仅正确性、无 RGB24 吞吐）；未测编码（编码器未改）、字典/INDEX、alpha、多 Slice、长匹配、GPU；只测 3 个真实 4K 场景（win_img28 nv12/i420、win_img0 nv12），真实桌面 UI/视频/人像仍缺。
- **branch miss 未降低**：d1/d2 失败（miss/B 不变），说明未找到能降低约 282k misses/帧 的 ISA 级方案；更大的方向（内容自适应/分组共享标签/多 Slice/GPU）不在本任务写入范围。d1/d2 的少量速度差异不可靠，未作为推荐。
- **ISA 边界**：SSSE3/AVX2 是 x86 专用，AVX2 需 CPU/OS 支持（本机 i9-9900K 支持）；未测 AVX-512/Clang/-O3/-mtune 其它 GCC 版本；-mavx2 的 VEX 收效依赖 GCC 16.2.1 的寄存器分配，跨编译器可能不同。opt_sse2/mssse3_flags/mavx2_flags 未逐一套 33,250 全测（见 §3.1 说明）。
- **AArch64**：只做标量路径的功能交叉编译/QEMU 正确性；未实现 NEON，未做 AArch64 性能/周期/指令数/代码生成结论；QEMU 耗时（min 1 s、full 74 s）不能用于性能推断；未测 Clang、musl、其它 CPU 模型或实机。
- **NT**：仅对完整几何、16B 对齐、≥8 MiB 的 4:2:0 SIMD 帧启用；阈值 8 MiB 是经验值，未扫更多阈值；未测多线程/并发读者；NT 收益受并发负载影响。
- **正确性边界**：变异仅采样每字节 5 个 bit、3 个码流（50,515 条），非穷举；前缀截断只取 3 几何×5 策略×2 unpacker（102,376 条）；未上 ASAN/UBSAN；与原版的对照是同一份 lean-tiers 源码经 sed 改 namespace 生成，不是独立第二实现。
- **输出目录**：results/quick、results/logs、results/test_logs 内的日志为过程证据；正式证据为 results/round{1,2,3}/、results/summary.json、results/bench_all.csv、results/summary.csv、results/acceptance.csv、results/TABLES_formal.md、results/test_logs/、arm64/logs/。

## 7. 复现命令（WSL 仓库根 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next）

    # 构建全部/指定变体（all=test+bench；bench-only 加 QN_ISA_TARGET=bench）
    bash research/qoi-next/isa-opt/build_variants.sh base_sse2 mssse3_flags mavx2_flags opt_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2 opt_avx2_nt opt_avx2_nt_all
    QN_ISA_TARGET=bench bash research/qoi-next/isa-opt/build_variants.sh opt_avx2_d1_nt opt_avx2_d2_nt

    # x86 正确性（每个变体 33,250 checks）
    bash research/qoi-next/isa-opt/run_tests.sh base_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2 opt_avx2_nt opt_avx2_nt_all

    # 正式 3 轮（10 变体，CPU5，25 样本×3 轮；输出 results/round{1,2,3}/ 与 *.csv/summary.json）
    QN_ISA_BENCH_VARIANTS="base_sse2 mssse3_flags mavx2_flags opt_sse2 opt_ssse3 opt_avx2 opt_avx2_d1 opt_avx2_d2 opt_avx2_nt opt_avx2_nt_all" \
      QN_ISA_ROUNDS="1 2 3" QN_ISA_SAMPLES=25 bash research/qoi-next/isa-opt/run_bench.sh

    # 安静复测（等 loadavg<2.5、无其它构建/基准；6 变体×25×3；输出 results/quiet_round{4,5,6}/ 与 quiet_summary.*）
    QN_ISA_QUIET_THRESHOLD=2.5 QN_ISA_QUIET_ROUNDS="4 5 6" \
      QN_ISA_QUIET_VARIANTS="base_sse2 mavx2_flags opt_ssse3 opt_avx2 opt_avx2_nt opt_avx2_nt_all" \
      bash research/qoi-next/isa-opt/quiet_when_idle.sh

    # 汇总
    python3 research/qoi-next/isa-opt/summarize.py --results-dir research/qoi-next/isa-opt/results --pattern "round*/*.json"
    python3 research/qoi-next/isa-opt/summarize.py --results-dir research/qoi-next/isa-opt/results --pattern "quiet_round*/*.json" --out-prefix quiet_
    python3 research/qoi-next/isa-opt/make_report_tables.py --summary research/qoi-next/isa-opt/results/summary.json --tag 正式高负载轮

    # AArch64 交叉编译 + QEMU_CPU=cortex-a76（只做功能正确性；完整套件约 74s QEMU）
    bash research/qoi-next/isa-opt/arm64/build_and_test.sh

## 8. 文件清单

- research/qoi-next/isa-opt/qn_isa_decode.hpp：优化解码器（sha256 375415e1…；含 constexpr LUT、按组 tag、pshufb、dispatch 开关、NT 开关）。
- qn_lean_base_decode.hpp：冻结未改动 lean-hot 解码器（sha256 7306989d…，与 lean-hot/qn_lean_decode.hpp 完全相同），用于基线编译与消融。
- qn_isa_encode.hpp：未改 lean-hot 编码器（sha256 12c4b58b…，与 lean-hot/qn_lean_encode.hpp 完全相同）。
- isa_bench.cpp：decode-only 基准（同进程 SSE2 基线 TU + 待测变体；25 样本轮转、perf、SHA-256、逐样本 memcmp）。
- base_decode_tu.cpp：SSE2 基线翻译单元（extern "C" 包装，固定 -O2）。
- isa_codec_test.cpp（make_test.py 生成）、arm64_min_driver.cpp：正确性套件与最小 AArch64 驱动。
- build.sh / build_variants.sh / run_bench.sh / run_tests.sh / quick_check.sh / smoke.sh / quiet_when_idle.sh / summarize.py / make_report_tables.py / collect_facts.py / inspect_round.py。
- arm64/build_and_test.sh + arm64/logs/（build.log、runs.log、min/full stdout/stderr、binary_*.txt）。
- results/：round{1,2,3}/*.json（30 个正式原始 JSON，含逐样本 ns/cycles/instr/misses）、quiet_round*/*.json（安静复测，见 §5.3）、summary.json、summary.csv、bench_all.csv、acceptance.csv、TABLES_formal.md、quiet_summary.json/quiet_summary.csv/quiet_bench_all.csv/quiet_acceptance.csv/quiet_TABLES.md（若已生成）、test_logs/*.log、logs/*.log、summarize_formal.log；quick/ 为开发期 5 样本冒烟。
- 构建产物（gitignored）：bin/qoi-next-research/build-isa-opt/<variant>/{isa_bench,isa_codec_test,include/qn_lean_decode.hpp}、base_decode_tu.o、ref/、arm64/、logs/。
