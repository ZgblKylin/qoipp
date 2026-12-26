# QOI Next 第六轮：无字典编码器同轮 LZ4 对照（encoder-bench）

本报告承接 [第五轮验证 §6.2](../../../docs/qoi-next-validation-5.md#62-优先复测无字典编码器) 与 [第六轮验证计划](../PLAN.md#第六轮验证)：在同一构建、同一进程、同一轮内，对 **dict-tiers none 编码器**、**lean-hot 编码器**和 **LZ4 Frame level 0** 做逐输入配对的 encode-only 测量，判定每个输入是否“耗时、instr/B、完整字节数三项均低于同轮 LZ4”。原始测试数据只读地位于 ignored 的 `bin/qoi-next-research/data/`，本目录只保存测量结果与脚本。

## 0. 结论摘要

- **`dict-tiers none {2,4,5}` 让 `win_img0/nv12` 编码三轮 3/3 全过。** 同轮：码流 4,456,446 B vs LZ4 4,890,367 B（**0.9113×**）；instr/B **3.1115** vs LZ4 **8.9168**（**0.3489×**）；中位耗时比 **0.2525 / 0.2546 / 0.2452**（三轮 6.53 / 8.86 / 6.68 ms vs LZ4 25.85 / 34.81 / 27.25 ms）。`{2,4}` 同样 3/3 全过：instr 0.2988×、耗时 0.2304 / 0.2090 / 0.2267×、字节 0.9389×。
- **跨轮 instr 降幅确实转为同轮通过，但只因指令数真的越过了同轮 LZ4；不是所有输入都能转化。** `win_img0/nv12` 的 lean-hot `{2,4,5}` 第四轮 9.692 instr/B → 第五轮/本轮 dict-tiers none 3.111（−67.9%）；本轮同轮 LZ4 8.9168，故 0.3489× → 三项全过（3/3 轮）。**lean-hot 编码器本轮实测仍是 9.6915 instr/B（1.0869× LZ4）→ 仍只败在指令数（0/3 轮全过）**。photo、win_img28 的 lean-hot 第四轮本来就全过且仍全过；UI、gradient、noise 即使指令数下降也仍不过（见 §4.5）。
- **固定实拍集全部通过（dict-tiers none）**：win_img0/win_img28/win_img50 × NV12/I420 共 6/6 场景、`{2,4}` 与 `{2,4,5}` 两个策略均三轮全过；lean-hot 只有 4/6（win_img0 的 NV12/I420 均败在 instr，ratio 1.0869× / 1.1000×）。**固定生成集只有 photo（NV12 与 I420）全过**：每个候选组合 2/8 场景；ui、gradient、noise 两布局 × 两策略 × 两编码器全部失败。
- **扩展语料（22 个不透明项）**：dict-tiers none `{2,4,5}` 在 **I420 11/22、NV12 11/22** 流三轮全过（`{2,4}`：I420 9/22、NV12 11/22）；lean-hot `{2,4,5}` 仅 I420 6/22、NV12 5/22；RGB24 两策略均 **0/22**（RGB24 没有 dict-tiers 编码器，只有 lean-hot 候选）。通过流集中在自然照片/纸张/丝质/部分彩带；UI 类合成图、flat_blue、图表矢量、较碎的截图/纹理因**字节数**不过。
- **同轮判定三轮稳定**：276 个（输入×编码器×策略）组合的 `pass_all` 判定在 3 轮中**完全一致，0 个翻转**；11 个整体本已失败的组合有个别单项（均为 time）在 1 附近翻转。逐轮通过数：三轮的每范围通过数均相同（例如 corpus I420 dict none `{2,4,5}` 11/11/11，三轮全过 11/22）。
- **负载全程不是安静窗口**：每轮 loadavg 起始→结束（1 分钟值）为 3.29→7.36、7.08→7.23、6.96→5.85；场景前 1 分钟值范围分别 3.14–7.36、5.71–9.59、5.84–9.05。绝对 MP/s 跨轮波动很大（win0 dt-none 1412 / 1040 / 1380，同轮 LZ4 357 / 265 / 338 MP/s），但同轮耗时比 0.2525 / 0.2546 / 0.2452 稳定。**所有通过判定只用同轮配对；不使用跨轮绝对 MP/s 比较。**
- **字节一致性/正确性**：80 个场景（14 固定 + 66 语料流）check 模式 **1292 checks / 0 failures**。58 个 420 场景 × 两策略 = **116/116 对 dict-tiers none 与 lean-hot payload 逐字节相同、总码流字节相同，header 只有 flags 的 1 个字节（offset 17）不同**（`{2,4}`：4 vs 23556=0x5C04；`{2,4,5}`：1028=0x404 vs 56324=0xDC04）。把 flags 改写后双向互解均等于原帧。三轮每轮预编码 checks 各 1292/0；**32,700 个计时样本逐样本校验通过（三轮各 436 op×25 样本=10,900）**。
- 仅保留 **memcpy** 作为可选上下文对照（非判定项）；qoypp 对照未纳入本轮可选范围（第四/五轮及 task-31 另有覆盖）。

## 1. 输入与对照

### 1.1 输入

- **固定生成集**（1024×1024，qoypp_bench 生成器，与第四/五轮相同）：photo、ui、gradient、noise × NV12/I420 = 8 个场景。每场景输入原始字节 1,572,864 B。
- **真实窗口集**（只读 `bin/qoi-next-research/data/real/`）：win_img0、win_img28（3840×2400）与 win_img50（280×175）× NV12/I420 = 6 个场景；任务指定的 win_img28 nv12/i420、win_img0 nv12 在内，另补 win_img0 i420 与 win_img50 两布局作边界覆盖。
- **扩展语料**（只读 `bin/qoi-next-research/data/round3/`，已由前序 rebuilt 并验证，未改动）：37 项中 **22 个不透明项**（inventory `has_alpha=False`）× RGB24/I420/NV12 = **66 条流**；合计 153,880,448 px。22 项 = real_wallpaper 17、real_screenshot 1、synthetic 4；含 6 个奇数/非标准尺寸项（891×800、3840×2401、3839×2400、3841×2400、2736×1539、1200×800）。15 个 alpha 项不在本轮（由 task-28/task-31 另测）。列表由 [prepare_items.py](prepare_items.py) 生成到 ignored 的 `bin/qoi-next-research/build-encoder-bench/items.tsv`。

### 1.2 编码器、策略与 flags

| 编码器 | 代码 | 策略 | flags（header offset 16..19 小端） | 布局 |
|---|---|---|---:|---|
| dict-tiers none | [qn_dt_encode.hpp](../dict-tiers/qn_dt_encode.hpp) `encode_nv12/encode_i420`，`DICT_NONE`、`FIFO_LINEAR`、`simd=true`、STATS=false | {2,4} | **4** (0x0004) | NV12 / I420 |
| dict-tiers none | 同上 | {2,4,5} | **1028** (0x0404) | NV12 / I420 |
| lean-hot | [qn_lean_encode.hpp](../lean-hot/qn_lean_encode.hpp) `encode_frame` | {2,4} | **23556** (0x5C04, mask 0x05) | RGB24 / I420 / NV12 |
| lean-hot | 同上 | {2,4,5} | **56324** (0xDC04, mask 0x0D) | RGB24 / I420 / NV12 |

- 这两个编码器在 420 上生成的 **payload 逐字节相同**（§3）；差别只在 header flags（每对只有 offset 17 一个字节不同，`{2,4}` 4→0x5C 与 `{2,4,5}` 0x04→0xDC），因此两 encoder 列的“字节数”完全相同，判定差异只来自耗时与指令数。
- **LZ4 Frame level 0**：与 [lean-hot/lean_bench.cpp](../lean-hot/lean_bench.cpp) / [lean-tiers/lean_bench.cpp](../lean-tiers/lean_bench.cpp) 相同的代码路径：`LZ4F_preferences_t` 清零，`blockSizeID=LZ4F_max64KB`、`blockMode=LZ4F_blockLinked`、`contentChecksumFlag=LZ4F_noContentChecksum`、`compressionLevel=0`、`autoFlush=0`；`LZ4F_compressBegin → compressUpdate(整帧) → compressEnd`；`LZ4F_compressFrameBound` 分配输出。liblz4 **1.11.1**（头文件与运行时一致）。
- **memcpy**：把整帧原始输入复制到输出缓冲，仅作上下文（输出不是码流，不参与三项判定）。
- **RGB24 仅 lean-hot**：dict-tiers none 只有 4:2:0 实现（`qn_dt_encode.hpp` 没有 RGB24 API），因此 RGB24 的“同轮 LZ4 三项通过”只对 lean-hot 判定。集成后的统一编码器 RGB24 路径需下一阶段另测。

### 1.3 每场景的算子数

- 420 场景（58 个）：`dt-none-2_4_5`、`leanthot-2_4_5`、`dt-none-2_4`、`leanthot-2_4`、`lz4-frame-l0`、`memcpy` = 6 ops。
- RGB24 场景（22 个）：`leanthot-2_4_5`、`leanthot-2_4`、`lz4-frame-l0`、`memcpy` = 4 ops。
- 每轮 436 个 op × 25 样本 = 10,900 个计时样本；三轮共 **32,700** 个，全部逐样本校验。

## 2. 方法、判定与负载口径

### 2.1 构建与机器

- 同一可执行文件 `bin/qoi-next-research/build-encoder-bench/encoder_bench`（sha256 见 build 目录 `compile.log` 与 [results/ENV.txt](results/ENV.txt)）；来源是同一工作树的 `dict-tiers/qn_dt_*.hpp` 与 `lean-hot/qn_lean_*.hpp`，sha256 记录在 [results/ENV.txt](results/ENV.txt)。
- `g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter`，SSE2 基线，无 `-march/-mavx2`；GCC 16.2.1 20260810；WSL2 x86-64，Intel i9-9900K（8 核 16 线程）。
- 绑核 **CPU3**：`taskset -c 3` + 程序内 `sched_setaffinity`；`/sys/.../cpu3/topology/thread_siblings_list = 3,11`（SMT 兄弟 CPU11 本轮未被测试进程占用，但可能被其它工作流调度）。

### 2.2 测量流程

- 每个场景先做一次**不计时**的预编码：候选编码器输出记为 expect，下一轮的每个样本必须与其逐字节相同；同时做解码往返（SIMD+标量）、payload/header 对账与跨 flags 解码（§3）。LZ4 先自检一次（解码并和 raw 比对）。
- 每个场景 `warmup=3`：全部算子各跑 3 次并校验。随后 `samples=25`：对每个样本 `s`，按 `(s + k) % n` 的**轮转顺序**依次测 n 个算子（n=6 或 4）；每个样本单独 `perf_event_open` 计 cycles / instructions / branches / branch-misses（`exclude_kernel=1 exclude_hv=1`，读取 running/enabled，无 multiplex），`CLOCK_MONOTONIC_RAW` 计墙钟，`rdtscp` 计 TSC。校验在计时之后、不计入。
- 记录：每样本 ns、tsc、hw cycles、hw instructions、branches、branch misses 全部数组；每 op 的 median/P95/min/max、MP/s、instr/B、branches/B、branch-miss/B、cycles/B、TSC/B；每场景前后完整 `/proc/loadavg`；每轮 start/end `/proc/loadavg`。
- **口径**：`instr/B` = median(hw instructions) / **原始输入字节**（420 4K=13,824,000 B；RGB24 4K=27,648,000 B），不是码流字节；`bpp` = 8×完整码流字节 / 像素，**含 32 B header**；`编码 MP/s` = pixels / median_ns；`time_ratio` = 候选 median_ns / 同轮 LZ4 median_ns；`instr_ratio`、`bytes_ratio` 同向（<1 为候选更好）。P95 用线性插值，仅独立报告，不用于通过判定。

### 2.3 同轮三项判定

对每个输入、每个候选（编码器×策略）、每一轮分别与**同一轮同进程同一输入**的 LZ4 比较：

- `pass_time` = candidate median_ns < LZ4 median_ns
- `pass_instr` = candidate instr/B < LZ4 instr/B
- `pass_bytes` = candidate 完整码流字节 < LZ4 完整帧字节
- `pass_all` = 三者同时成立；`all3_pass` = 三轮 `pass_all` 都为 1。逐轮通过数及三轮全过比例见 §4/§5 的表。

**负载**：全部轮次均非安静窗口（T0）。loadavg 是 1/5/15 分钟指数平均，存在滞后；例如 R1 组起始 3.29，结束 7.36，中途场景前后值覆盖 3.14–7.36。因此本报告不把 loadavg 当作单样本瞬时竞争估计，也不跨轮比较绝对 MP/s；用同进程/同轮/轮转次序/逐样本配对消除（见 §6）。每个场景前后的完整 loadavg 字符串在 round JSON 中可核。

## 3. 正确性、往返与字节一致性

- **check 模式（80 场景）**：**1292 checks / 0 failures**（[verification.json](results/verification.json)）。其中 58 个 420 场景 × 20 checks（raw size；lean SIMD/标量往返 ×2 策略；dt-none SIMD/标量往返 ×2 策略；payload 相等、header 除 flags 相等、总字节相等各 ×2 策略；改写 flags 双向互解 ×2 策略；LZ4 往返） = 1160；22 个 RGB24 场景 × 6 checks（raw size；lean SIMD/标量往返 ×2 策略；LZ4 往返）= 132。
- **payload 与字节一致性（116/116 对）**：44 条语料 420 流 ×2 策略 = 88 对；14 个固定 420 场景 ×2 策略 = 28 对。全部 `payload_equal=true`、`payload_diff_bytes=0`、`total_bytes_equal=true`、`header_except_flags_equal=true`；**唯一 header 差异是 offset 17 的 1 个字节**。每对的 `dt_flags`/`lean_flags`/`dt_total_tags`/`lean_total_tags` 见 [parity.csv](results/parity.csv)。
- **往返**：dict-tiers none 的流用 `qndt::decode_nv12/decode_i420`（SIMD 与标量）解回原始帧；lean-hot 的流用 `qnlean::decode_frame`（SIMD 与标量）解回原始帧；均逐字节相同。**跨 flags 互解**：把 lean-hot 流 flags 改写为 dict-tiers flags 后由 qndt 解码、把 dict-tiers 流 flags 改写为 lean-hot flags 后由 qnlean 解码，结果均等于原始帧。
- **计时样本校验**：候选每个样本的输出必须等于预编码流；LZ4 每个样本后都完整解压并和 raw 比对。三轮共 **32,700 个样本，0 失败**；每轮预编码 checks 也是 1292/0（见各轮 JSON `preencode_checks`）。
- **LZ4 输出稳定性**：每个 LZ4 样本的 comp_size 与首次预编码 `ref_bytes` 一致，否则 fail。
- 证据：[verification.json](results/verification.json)、[parity.csv](results/parity.csv)、[verification_scenarios.csv](results/verification_scenarios.csv)。

## 4. 固定集结果

完整逐轮表见 [results/TABLES.md](results/TABLES.md)（T2/T3/T4/T8）与 [results/criterion.csv](results/criterion.csv)。以下比值均为“候选/LZ4”，<1 更好；“全过”字符串是 R1|R2|R3 的 pass_all。

### 4.1 任务指定固定输入（{2,4,5}）

| 输入 | 编码器 | 码流 B | 字节比 | instr/B 候选→LZ4 | instr 比 | 耗时比 R1/R2/R3 | 时/指/字/全（R1/R2/R3） | 三轮全过 |
|---|---|---:|---:|---|---:|---|---|---|
| gen/photo/nv12 | dict-tiers-none | 908,650 | 0.5797 | 3.7565→7.5450 | 0.4979 | 0.4498/0.4626/0.4746 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| gen/photo/nv12 | lean-hot | 908,650 | 0.5797 | 3.8758→7.5450 | 0.5137 | 0.4225/0.5071/0.5039 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| gen/photo/i420 | dict-tiers-none | 908,650 | 0.5954 | 3.4085→10.2385 | 0.3329 | 0.2711/0.2805/0.2863 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| gen/photo/i420 | lean-hot | 908,650 | 0.5954 | 3.8033→10.2385 | 0.3715 | 0.3394/0.3438/0.3445 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| gen/ui/nv12 | dict-tiers-none | 290,866 | 34.8092 | 1.6265→1.0331 | 1.5743 | 1.4926/1.3502/1.4167 | 时 000 / 指 000 / 字 000 / 全 000 | 否 |
| gen/ui/nv12 | lean-hot | 290,866 | 34.8092 | 2.0847→1.0331 | 2.0178 | 2.3441/1.8651/2.2128 | 时 000 / 指 000 / 字 000 / 全 000 | 否 |
| gen/gradient/nv12 | dict-tiers-none | 388,228 | 19.0149 | 2.5794→1.2015 | 2.1467 | 1.4421/1.3263/1.3837 | 时 000 / 指 000 / 字 000 / 全 000 | 否 |
| gen/gradient/nv12 | lean-hot | 388,228 | 19.0149 | 9.6245→1.2015 | 8.0101 | 5.8001/5.5276/5.3591 | 时 000 / 指 000 / 字 000 / 全 000 | 否 |
| gen/noise/nv12 | dict-tiers-none | 1,671,200 | 1.0624 | 3.1548→1.0586 | 2.9803 | 0.8735/0.9545/0.8403 | 时 111 / 指 000 / 字 000 / 全 000 | 否（败 instr+bytes） |
| gen/noise/nv12 | lean-hot | 1,671,200 | 1.0624 | 3.4318→1.0586 | 3.2419 | 1.2184/1.1948/1.1268 | 时 000 / 指 000 / 字 000 / 全 000 | 否 |
| real/win_img28/nv12 | dict-tiers-none | 6,057,162 | 0.8248 | 3.4555→10.9963 | 0.3142 | 0.2718/0.2595/0.2433 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| real/win_img28/nv12 | lean-hot | 6,057,162 | 0.8248 | 6.7629→10.9963 | 0.6150 | 0.4405/0.4757/0.4436 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| real/win_img28/i420 | dict-tiers-none | 6,057,162 | 0.8329 | 3.1574→10.9195 | 0.2892 | 0.2455/0.2389/0.2998 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| real/win_img28/i420 | lean-hot | 6,057,162 | 0.8329 | 6.6389→10.9195 | 0.6080 | 0.4661/0.4304/0.5067 | 时 111 / 指 111 / 字 111 / 全 111 | **是** |
| real/win_img0/nv12 | dict-tiers-none | 4,456,446 | 0.9113 | 3.1115→8.9168 | **0.3489** | **0.2525/0.2546/0.2452** | 时 111 / 指 111 / 字 111 / 全 111 | **是（3/3）** |
| real/win_img0/nv12 | lean-hot | 4,456,446 | 0.9113 | 9.6915→8.9168 | **1.0869** | 0.6062/0.6277/0.6107 | 时 111 / 指 **000** / 字 111 / 全 000 | 否（只败 instr） |

> 表中 `时/指/字/全` 的每一位是 R1/R2/R3 的通过标志。完整 14 个固定场景（含 ui/i420、gradient/i420、noise/i420、win0/i420、win50 nv12/i420 及全部 {2,4} 候选）在 [TABLES.md](results/TABLES.md) T3/T4；全部逐轮原始值在 [criterion.csv](results/criterion.csv)。

### 4.2 重点：win_img0/nv12 逐轮中位、P95 与三项

| 轮 | 候选 | 中位 ms | P95 ms | MP/s | LZ4 中位 ms | LZ4 P95 ms | LZ4 MP/s | time 比 | instr 比 | bytes 比 | 全过 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 1 | dt-none {2,4,5} | 6.528 | 8.485 | 1411.87 | 25.847 | 31.406 | 356.56 | 0.2525 | 0.3489 | 0.9113 | 是 |
| 2 | dt-none {2,4,5} | 8.860 | 13.854 | 1040.16 | 34.806 | 41.440 | 264.78 | 0.2546 | 0.3489 | 0.9113 | 是 |
| 3 | dt-none {2,4,5} | 6.680 | 8.392 | 1379.56 | 27.246 | 29.221 | 338.25 | 0.2452 | 0.3489 | 0.9113 | 是 |
| 1 | lean-hot {2,4,5} | 15.669 | 19.962 | 588.17 | 25.847 | 31.406 | 356.56 | 0.6062 | 1.0869 | 0.9113 | 否（instr） |
| 2 | lean-hot {2,4,5} | 21.847 | 27.810 | 421.84 | 34.806 | 41.440 | 264.78 | 0.6277 | 1.0869 | 0.9113 | 否（instr） |
| 3 | lean-hot {2,4,5} | 16.638 | 19.118 | 553.90 | 27.246 | 29.221 | 338.25 | 0.6107 | 1.0869 | 0.9113 | 否（instr） |

- 输入为 `real/win_img0/nv12`（3840×2400，数据来自 `bin/qoi-next-research/data/real/win_img0_nv12.raw`）。候选码流 4,456,446 B vs LZ4 4,890,367 B（−8.87%）；`bpp` = 3.8684 vs 4.2443。
- **`{2,4,5}` 与 `{2,4}`**：`{2,4}` 的 dt-none 为 4,591,800 B（0.9389×）、instr 2.664（0.2988×）、time 0.2304/0.2090/0.2267 → 同样 **3/3 全过**；`{2,4,5}` 在字节上更小（4,456,446 B，−2.95% vs {2,4}），但 instr 稍高 3.1115 vs 2.664，仍是 LZ4 的 0.349×，不影响通过。
- **win_img0/i420**：dt-none `{2,4,5}` 4,456,446 B vs LZ4 4,824,380 B（0.9237×），instr 2.8443 vs 8.6538（0.3287×），time 0.2494/0.2543/0.2575 → 3/3 全过；lean-hot instr 比 1.1000× → 只败 instr。故 win_img0 的两个 420 布局都从 dict-tiers none 获得编码三项全过。
- **win_img28（两布局）**：dict-tiers none 与 lean-hot `{2,4,5}` 都 3/3 过（instr 比 = 0.3142/0.2892 与 0.6150/0.6080；字节比 0.8248/0.8329；耗时比 0.24–0.30/0.43–0.51）。
- `{2,4}` vs `{2,4,5}` 的全量对照见 T4：除 corpus/部分边界外结论一致；{2,4,5} 并非全胜（例如 win_img0 instr 更高），但通过判定相同。

### 4.3 跨轮指令降幅 → 同轮通过？

来源：第四轮 lean-hot [encode_summary.csv](../lean-hot/results/encode_summary.csv)、第五轮 dict-tiers none [key_compare_quiet.csv](../dict-tiers/results/key_compare_quiet.csv)、本轮同轮实测（[prior_vs_round6.csv](results/prior_vs_round6.csv)）。第四/五轮与第六轮的指令数比值逐项一致（第四轮 lean 值与本轮 lean-hot 逐项相同；第五轮 dict-tiers none 值与本轮相同），所以可以把跨轮 instr 变化与同轮判定直接对上。

| 输入（{2,4,5}） | 编码器 | R4 lean instr/B | R5/R6 dt-none instr/B（对照） | R6 候选 instr/B | R4 LZ4 instr/B | R6 LZ4 instr/B | R4 instr 比 | R6 instr 比（三轮同） | R6 time 比 R1/R2/R3 | R4 all3 轮 | R6 全过轮 | R6 三轮全过 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---|---:|---|---|
| gen/photo/nv12 | dict-tiers-none | 3.876 | 3.7565 | 3.7565 | 7.545 | 7.5450 | 0.514 | 0.4979 | 0.4498/0.4626/0.4746 | 3 | 111 | 是 |
| gen/photo/nv12 | lean-hot | 3.876 | 3.7565 | 3.8758 | 7.545 | 7.5450 | 0.514 | 0.5137 | 0.4225/0.5071/0.5039 | 3 | 111 | 是 |
| real/win_img28/nv12 | dict-tiers-none | 6.763 | 3.4555 | 3.4555 | 10.996 | 10.9963 | 0.615 | 0.3142 | 0.2718/0.2595/0.2433 | 3 | 111 | 是 |
| real/win_img28/nv12 | lean-hot | 6.763 | 3.4555 | 6.7629 | 10.996 | 10.9963 | 0.615 | 0.6150 | 0.4405/0.4757/0.4436 | 3 | 111 | 是 |
| real/win_img0/nv12 | dict-tiers-none | 9.692 | 3.1115 | 3.1115 | 8.917 | 8.9168 | 1.087 | **0.3489** | 0.2525/0.2546/0.2452 | **0** | **111** | **是** |
| real/win_img0/nv12 | lean-hot | 9.692 | 3.1115 | 9.6915 | 8.917 | 8.9168 | 1.087 | **1.0869** | 0.6062/0.6277/0.6107 | 0 | 000 | 否 |

- **是（仅 win_img0 等真正越过 LZ4 的输入）**：R4 win_img0/nv12 lean-hot 9.692 vs LZ4 8.917 → 1.087× 只败 instr（time 0.586–0.633、bytes 0.9113 都过）；R5/R6 dict-tiers none instr → 3.111（−67.9%），本轮同轮 LZ4 仍是 8.9168 → 0.3489×，time 0.245–0.255×，bytes 0.9113× → **同轮三项全过，且三轮 3/3**。
- **不转化的情况**：lean-hot 本身本轮 instr 仍 9.6915（1.0869×）→ 只败 instr；photo/win_img28 本来就 3/3，本轮仍 3/3（无回退）；UI/gradient/noise 的 instr 即使比 R4 lean-hot 大幅下降，仍分别 >1 或同时败 bytes（§4.5）→ 没有任何轮转成通过。
- 结论：**跨轮 instr 降幅本身不是通过依据；只有与同轮 LZ4 的三项逐轮比较才是。**

### 4.4 其余固定场景与 {2,4}

- 固定生成集（8 场景 ×4 候选）：每个候选组合只通过 2/8 = photo/nv12 与 photo/i420；ui/i420、ui/nv12、gradient/i420、gradient/nv12、noise/i420、noise/nv12 均 0/3 轮全过。
- 固定真实集（6 场景 ×4 候选）：dict-tiers none 的 `{2,4}`/`{2,4,5}` 都是 **6/6** 三轮全过；lean-hot 都是 **4/6**（win_img0 的 NV12 与 I420 败 instr：1.0869×/1.1000×；其余 win_img28、win_img50 全过）。
- `{2,4}` 的固定集结论与 `{2,4,5}` 在通过集合上一致：生成集 photo 仍 2/8、真实集 dict-none 仍 6/6、lean-hot 仍 4/6；差异是 instr 与字节数（例如 UI dt-none `{2,4}` instr 比 1.1986 vs `{2,4,5}` 1.5743、bytes 比 36.29 vs 34.81，均不通过）。完整见 T4。

### 4.5 UI / gradient / noise 的失败项（{2,4,5}）

| 输入 | 编码器 | time 比 R1/R2/R3 | instr 比 | bytes 比 | 失败项 |
|---|---|---|---:|---:|---|
| gen/ui/nv12 | dict-tiers-none | 1.4926/1.3502/1.4167 | 1.5743 | 34.8092 | **时+指+字 三项**（3 轮） |
| gen/ui/nv12 | lean-hot | 2.3441/1.8651/2.2128 | 2.0178 | 34.8092 | 三项（3 轮） |
| gen/ui/i420 | dict-tiers-none | 1.3117/1.0936/1.1712 | 1.3903 | 34.1753 | 三项（3 轮） |
| gen/gradient/nv12 | dict-tiers-none | 1.4421/1.3263/1.3837 | 2.1467 | 19.0149 | 三项（3 轮） |
| gen/gradient/i420 | dict-tiers-none | 1.3423/1.3965/1.3417 | 1.9392 | 19.0149 | 三项（3 轮） |
| gen/gradient/nv12 | lean-hot | 5.8001/5.5276/5.3591 | 8.0101 | 19.0149 | 三项（3 轮） |
| gen/noise/nv12 | dict-tiers-none | 0.8735/0.9545/0.8403 | 2.9803 | 1.0624 | **instr+bytes**；time 3/3 通过 |
| gen/noise/i420 | dict-tiers-none | 0.8419/0.8619/0.8903 | 2.7170 | 1.0624 | **instr+bytes**；time 3/3 通过 |
| gen/noise/nv12 | lean-hot | 1.2184/1.1948/1.1268 | 3.2419 | 1.0624 | 三项（3 轮） |
| gen/noise/i420 | lean-hot | 1.0472/1.0801/1.1419 | 3.1937 | 1.0624 | 三项（3 轮） |

- **UI**：流以 RUN 为主（生成的 ui/nv12 `{2,4,5}`：83,210 RUN / 98,304 满块，另有 8,745 RAW、2,061 DIFF5），与 LZ4 1.03 instr/B、8,356 B 的强长匹配相比，QOI Next 三项全败：字节 34.81×（NV12）/34.18×（I420），instr 1.57×/1.39×，耗时 1.31–1.49×（dt-none；lean-hot 更慢 1.49–2.34×）。`{2,4}` 下 UI/I420 的 time 比 0.99/0.98/0.84 看似过，但 instr 比 1.0067 仍 >1、bytes 35.63× → 仍不通过；ui/nv12 `{2,4}` 也三项全败。
- **gradient**：以 DIFF2+DIFF4 为主（gradient/nv12 `{2,4,5}`：64,525 DIFF2、31,744 RUN、1,923 RAW、仅 48 DIFF4、64 DIFF5），LZ4 只写 20,417 B；候选 388,228 B（19.01×）。dt-none `{2,4,5}` instr 2.15×、time 1.33–1.44×（三个轮全败）；lean-hot 更差（time 5.36–6.09×、instr 8.01×）。`{2,4}` 结论相同。
- **noise**：98,304/98,304 满块全部 RAW（0 RUN/DIFF2/DIFF4/DIFF5），码流 1,671,200 B（16 样本块 RAW 17 B/16 B + 32 B 头）比 LZ4 1,572,971 B 大 **6.24%** → bytes 必败；instr 2.98×（dt-none）/3.24×（lean-hot）也败。**唯一例外项是 time**：dt-none `{2,4,5}` 的 0.87/0.95/0.84（NV12）与 0.84/0.86/0.89（I420）三轮通过（`{2,4}` 的 NV12 为 2/3 轮，I420 3/3），但仅 time 通过不构成“全过”。
- 因此 **UI、gradient、noise 在固定生成集的所有候选/布局/策略下均未通过同轮 LZ4 三项**；“指令数大幅下降”对 UI/gradient 是下降（相对旧 lean-hot），但仍不达标，noise 的瓶颈在字节与指令。

## 5. 扩展语料结果（22 不透明项 × 3 布局）

### 5.1 三轮通过汇总

来自 [summary_by_group.csv](results/summary_by_group.csv)；`通过 R1/R2/R3` 是每轮 pass_all 的场景数，`三轮全过` 是三轮 pass_all 均 1 的场景数/分母；比值为中位（bytes加权比 = 总候选字节/总LZ4字节，instr加权比 = 按输入字节加权的 instr/B 之比）。

| 范围 | 编码器 | 策略 | n | 通过 R1/R2/R3 | 三轮全过 | time比中位 | instr比中位 | bytes比中位 | bytes加权比 | instr加权比 |
|---|---|---|---:|---|---|---:|---:|---:|---:|---:|
| corpus/i420 | dict-tiers-none | {2,4} | 22 | 9/9/9 | 9/22 | 0.2884 | 0.3649 | 1.0721 | 1.0034 | 0.3267 |
| corpus/i420 | dict-tiers-none | {2,4,5} | 22 | 11/11/11 | **11/22** | 0.3349 | 0.4205 | 1.0515 | 0.9669 | 0.3957 |
| corpus/i420 | lean-hot | {2,4} | 22 | 4/4/4 | 4/22 | 0.6812 | 0.9247 | 1.0721 | 1.0034 | 0.9985 |
| corpus/i420 | lean-hot | {2,4,5} | 22 | 6/6/6 | 6/22 | 0.7055 | 1.0149 | 1.0515 | 0.9669 | 1.0620 |
| corpus/nv12 | dict-tiers-none | {2,4} | 22 | 11/11/11 | **11/22** | 0.3186 | 0.3810 | 1.0489 | 0.9941 | 0.3530 |
| corpus/nv12 | dict-tiers-none | {2,4,5} | 22 | 11/11/11 | **11/22** | 0.3728 | 0.4374 | 1.0327 | 0.9579 | 0.4224 |
| corpus/nv12 | lean-hot | {2,4} | 22 | 6/6/6 | 6/22 | 0.7192 | 1.0475 | 1.0489 | 0.9941 | 1.0115 |
| corpus/nv12 | lean-hot | {2,4,5} | 22 | 5/5/5 | 5/22 | 0.7201 | 1.1058 | 1.0327 | 0.9579 | 1.0714 |
| corpus/rgb24 | lean-hot | {2,4} | 22 | 0/0/0 | 0/22 | 0.8478 | 1.7209 | 1.3047 | 1.2266 | 1.4756 |
| corpus/rgb24 | lean-hot | {2,4,5} | 22 | 0/0/0 | 0/22 | 0.8732 | 1.7926 | 1.2586 | 1.1761 | 1.5738 |

（按 `{2,4}`/`{2,4,5}` 展开后的分母：`{2,4,5}` 的 420 语料 44 条流中 **22 条全过**；RGB24 22 条全不过。`{2,4}` 的 420 语料 44 条中 20 条全过。）

### 5.2 三轮全过的语料流

- **dict-tiers none `{2,4,5}`，I420（11/22）与 NV12（11/22）通过流完全相同**：`real_bloom_bright_uhd`、`real_glow_green`、`real_land_lake_forest`、`real_land_mountains`、`real_land_sunrise`、`real_land_sunset_hires`、`real_paper_grey_oddw`、`real_paper_pink`、`real_ribbon_oddw`、`real_ribbon_orange`、`real_silk_dark`。
- **dict-tiers none `{2,4}`**：NV12 通过上面同一组 11 条；I420 通过 9 条（上面去掉 `real_ribbon_oddw`、`real_ribbon_orange`——`{2,4}` 在 I420 对这两条的 bytes 比为 1.0021/1.0088，`{2,4,5}` 变为 0.9432/0.9449 后通过）。
- **lean-hot `{2,4,5}`**：I420 6 条（`real_land_lake_forest`、`real_land_mountains`、`real_land_sunrise`、`real_ribbon_oddw`、`real_ribbon_orange`、`real_silk_dark`）；NV12 5 条（去掉 `real_land_mountains`，其 instr 比 1.0010 恰败）；RGB24 0 条。
- **lean-hot `{2,4}`**：I420 4 条（lake/ mountains/ sunrise/ silk_dark）；NV12 6 条（lake/ mountains/ sunrise/ ribbon_oddw/ ribbon_orange/ silk_dark）；RGB24 0 条。
- 语料只有 4 个 synthetic 不透明项（3 个 UI 类 + `syn_chart_vector`），另有 real_screenshot `real_shot_game_character`；**这 5 项在任何候选/布局下都不全过**。其余通过项全部为 `real_wallpaper` 中的自然照片/纸张/丝质/彩带/glow 类。

### 5.3 失败原因与边界

失败模式计数（round 1；T=耗时、I=指令、B=字节，PASS=三项全过；按 pass_all 计三轮结论一致）：

| layout | 编码器 | 策略 | PASS | 仅 B | 仅 I | I+B | T+I+B |
|---|---|---|---:|---:|---:|---:|---:|
| i420 | dict-tiers-none | {2,4} | 9 | 12 | 0 | 1 | 0 |
| i420 | dict-tiers-none | {2,4,5} | 11 | 10 | 0 | 1 | 0 |
| i420 | lean-hot | {2,4} | 4 | 8 | 5 | 3 | 2 |
| i420 | lean-hot | {2,4,5} | 6 | 4 | 5 | 4 | 3 |
| nv12 | dict-tiers-none | {2,4} | 11 | 10 | 0 | 1 | 0 |
| nv12 | dict-tiers-none | {2,4,5} | 11 | 9 | 0 | 1 | 1 |
| nv12 | lean-hot | {2,4} | 6 | 5 | 5 | 4 | 2 |
| nv12 | lean-hot | {2,4,5} | 5 | 2 | 6 | 6 | 3 |
| rgb24 | lean-hot | {2,4} | 0 | 4 | 0 | 10 | 8 |
| rgb24 | lean-hot | {2,4,5} | 0 | 1 | 1 | 12 | 8 |

- **dict-tiers none 在 420 上几乎只败给字节**：`{2,4,5}` 的 I420 11 个失败中 10 个“仅字节”、1 个 `syn_chart_vector` 为 I+B；NV12 9 个仅字节、1 个 I+B（`syn_chart_vector`）、1 个 T+I+B（`syn_chart_vector`，另因 time 在边界）。时间大多轻松过（中位 0.28–0.37×）。失败字节比为 1.13–17.84×（I420：game_character 1.426、glow_purple 1.131、ribbon_oddh 1.148、paper_pale_blue 1.217、bloom_dark_1200 1.127、flat_blue 17.84、silk_light 1.370、syn_ui_dashboard_light 4.388、dashboard_dark 3.993、code_editor_dark 4.258、syn_chart_vector 5.978）。
- **RGB24 是最弱布局**：0/22 两策略；全部 22 条 bytes 均 > LZ4（2_4_5 加权 1.176×，中位 1.259×，最差 7.062×，仅 `real_silk_dark` 的 bytes 0.936× 通过但 instr 1.038× 败）；instr 比中位 1.79×（2_4_5）——既不舍字节也不省指令。最接近的少数：`real_silk_dark` 0.936× bytes / instr 1.038×（只败 instr）；`real_ribbon_orange` 1.0077× bytes / instr 0.974（只败 bytes）；`real_land_lake_forest` 1.0137× bytes / instr 1.019（败 instr+bytes 且都 <1.4%）。
- **lean-hot 的 420 失败以指令为主**：round 1 模式中，i420 `{2,4,5}` 22 条有 6 条全过、12 条 instr 失败（其中 3 条同时 time 失败）、4 条仅 bytes 失败；nv12 5 条全过、15 条 instr 失败（其中 3 条同时 time 失败）、2 条仅 bytes 失败。它比 dict-tiers none 慢且 instr 更高（同一 payload、不同实现），所以同轮 pass 数更少。
- **贴边案例（说明判定对边界的敏感性，但不改变三轮统一结论）**：`real_land_sunset_hires/i420` 的 dict-tiers none `{2,4}` 以 **10,691,260 B vs LZ4 10,691,425 B（少 165 B，0.999985×）** 通过 bytes；`lean-hot` 同字节数同过 bytes，且 time/instr 也过 → 进入三轮全过名单。`real_land_mountains/nv12` 的 lean-hot `{2,4,5}` instr 比 **1.0010** 败；`real_ribbon_oddh/i420` lean-hot `{2,4,5}` instr 1.0015 败（因此不进 6 条名单）。`real_ribbon_orange/i420` dict-none `{2,4}` bytes 1.0088 败，换 `{2,4,5}` 后 0.9449 过。
- 完整逐策略名单/每项比值：[criterion_summary.csv](results/criterion_summary.csv)、[summary_by_group.csv](results/summary_by_group.csv)、[TABLES.md](results/TABLES.md) T5–T8。

## 6. 负载、轮间波动与同轮配对

| 轮 | 起止 UTC | 每轮 loadavg 起始→结束（1 分钟值） | 场景前 1 分钟 loadavg 范围 | 场景后范围 | 每轮预编码 checks/失败 | 该轮 op 行/样本 |
|---|---|---|---|---|---|---|
| 1 | 19:18:36→19:22:21 | 3.29→7.36（3.29 4.35 3.07 → 7.36 5.35 3.70） | 3.14–7.36 | 3.14–7.36 | 1292/0 | 436 / 10,900 |
| 2 | 19:23:16→19:28:13 | 7.08→7.23（7.08 5.61 3.89 → 7.23 7.11 5.04） | 5.71–9.59 | 5.71–9.68 | 1292/0 | 436 / 10,900 |
| 3 | 19:28:21→19:34:31 | 6.96→5.85（6.96 7.06 5.05 → 5.85 7.14 5.83） | 5.84–9.05 | 5.84–9.05 | 1292/0 | 436 / 10,900 |

- 三轮均 **perf_available=true、perf_multiplexed=false**（无缩放、无多路复用），TSC 标定 3.59997 / 3.59997 / 3.59996 GHz。
- **负载并非安静**：其它工作流在同时编译/测试（integrate-core、integrate-alpha、realset 等）；1 分钟 loadavg 起始仅反映前 ~1 分钟平均。R1 从 3.29 升到 7.36（中途场景前值到 7.36），R2/R3 一直在 5.7–9.6。**loadavg 是平均量，既滞后又不是单样本瞬时负载**；本报告只把每场景 before/after 值作为环境证据，不用其筛选/归一化样本。
- **同轮配对的直接证据（win_img0/nv12，{2,4,5}）**：绝对速度在三轮大幅波动——dt-none 1411.87 / 1040.16 / 1379.56 MP/s；同轮 LZ4 356.56 / 264.78 / 338.25 MP/s（R2 两者同时慢约 26%，25.7%–26.3%）；但同轮 median 时间比 0.2525 / 0.2546 / 0.2452，稳定。lean-hot 588.17 / 421.84 / 553.90 对同轮 LZ4 的比 0.6062 / 0.6277 / 0.6107。**绝不能用跨轮绝对 MP/s（或跨轮 instr）判通过。**
- **稳定性**：276 个候选组合的 `pass_all` 三轮完全一致（0 个由过转败/由败转过）；11 个组合的个别单项（全部是 time，发生在 1 附近）在轮间翻转，全部属于整体本已失败（如 `gen/noise/nv12` dt-none `{2,4}` 0.914/1.008/0.813、flat_blue、rgb24 若干）；未改变任何 all3 结论。每个组合的 time 比三轮 relative spread（(max−min)/median）中位 11.8%、最大 86.2%；instr 与 bytes 三轮逐项完全一致（instr/B 为硬件计数、码流字节为确定值）。
- 因为 R2/R3 是高并发（loadavg 7–9），**绝对 MP/s/P95 仅作该窗口的参考**；三项判定为同轮配对结果，三轮一致。若需要安静窗口的绝对吞吐，请在低负载时用同一命令复跑（不改判定口径）。

## 7. 局限与未解决项

- **编码器覆盖**：dict-tiers none 编码器只实现 420（NV12/I420）；RGB24 只有 lean-hot 候选（其 0/22 是 lean-hot 的结论，不是 dict-tiers 的）。合并统一编码器（task-27 的 integrate-core）完成后需要在其统一 flags/实现上重跑同轮 LZ4，特别是 RGB24 路径。
- **仅编码**：本任务不做解码吞吐；解码/集成/alpha/共享标签由 task-27/28/29 与其它工作流负责。4 个算子全部使用 SSE2 基线（无 `-mavx2`），编码器的 ISA 优化不是本轮范围。
- **可选对照**：只纳入 memcpy（上下文）；未纳入 qoypp 编码对照（可选）。
- **输入**：固定生成集 1024² photo/ui/gradient/noise（与第四/五轮同生成器）；真实窗口仅 3 张（win0/win28 4K、win50 小图）；语料 22 个不透明项、只读重建 data/round3；15 alpha 项不在本轮。语料中无独立 noise 类（noise 只在固定生成集），corpus 的 synthetic 是 3 个 UI 类 + chart_vector。
- **LZ4 配置**：只测 `LZ4F_max64KB + blockLinked + noContentChecksum + compressionLevel=0 + autoFlush=0` 的 liblz4 1.11.1（与历史轮参考一致）；其它块大小/level/checksum 可能改变结果。
- **测量**：高并发共享机器（负载 3–9.6）、WSL2 虚拟化、未锁频、仅 3 轮 ×25 样本；50/95 分位对突发负载敏感。instr/B 为硬件计数且跨轮稳定；time 比边界（1 附近）不稳定已按逐轮标志报告。没有 flush cache；输出缓冲复用；轮转次序降低但不消除顺序偏差。
- **通过判定不含 P95**（按 PLAN：耗时看每轮中位数；P95 独立报告）。P95 逐轮数值在 criterion.csv 的 `cand_p95_ns`、`lz4_p95_ns`、`p95_ratio` 列。
- 语料通过项集中在 11 条 real_wallpaper 流，不代表新真实 UI/游戏/透明素材（task-32 realset 另测）。

## 8. 复跑、产物与文件清单

### 8.1 复跑命令（WSL，仓库根）

```bash
# 一键：生成 items.tsv → build → check → 3 轮 (25 样本×3 warmup,CPU3) → summarize → make_tables
bash research/qoi-next/encoder-bench/run_all.sh
# 复用已构建二进制/已有 items.tsv（只是重跑 check+3轮+汇总）：
ENCODER_BENCH_SKIP_BUILD=1 bash research/qoi-next/encoder-bench/run_all.sh
# 仅重算 CSV/TABLES（给定 rounds JSON 已在 results/ 中）：
python3 research/qoi-next/encoder-bench/summarize.py --rounds 1,2,3
python3 research/qoi-next/encoder-bench/make_tables.py
```

`run_all.sh` 的实际已跑步骤等价于以下命令（CPU3）：`bash build.sh`；`taskset -c 3 bin/qoi-next-research/build-encoder-bench/encoder_bench --mode check --cpu 3 --set all --out research/qoi-next/encoder-bench/results/verification.json`；对 R=1,2,3：`taskset -c 3 ... --mode bench --round R --cpu 3 --set all --samples 25 --warmup 3 --out .../roundR.json`。`pilot_win0.json` 是正式前对 win_img0 nv12/i420 的 round0 快速 pilot（25×3），仅作早报证据，不参与三轮汇总。

### 8.2 文件

- 脚本：[encoder_bench.cpp](encoder_bench.cpp)（单可执行 bench：check/bench、预编码、parity、perf、逐样本验证、JSON 输出）、[build.sh](build.sh)、[run_all.sh](run_all.sh)、[prepare_items.py](prepare_items.py)、[summarize.py](summarize.py)、[make_tables.py](make_tables.py)。
- 原始结果：[verification.json](results/verification.json)（80 场景 checks+parity+tags）、[round1.json](results/round1.json)、[round2.json](results/round2.json)、[round3.json](results/round3.json)、[pilot_win0.json](results/pilot_win0.json)；每轮含全部 80 场景 × 每 op 的 25 个原始样本（ns/tsc/cycles/instr/branches/misses）与 loadavg。
- 汇总：[criterion.csv](results/criterion.csv)（每轮每输入每候选的三项判定与比值、P95）、[criterion_summary.csv](results/criterion_summary.csv)（每输入×编码器×策略三轮聚合）、[summary_by_group.csv](results/summary_by_group.csv)、[encode_rounds.csv](results/encode_rounds.csv)（每轮每 op 的统计行）、[parity.csv](results/parity.csv)、[prior_vs_round6.csv](results/prior_vs_round6.csv)、[round_meta.csv](results/round_meta.csv)、[TABLES.md](results/TABLES.md)、[summary.json](results/summary.json)、[ENV.txt](results/ENV.txt)。
- 构建/日志（ignored，不入库）：`bin/qoi-next-research/build-encoder-bench/`（`encoder_bench`、`items.tsv`、`meta.txt`、`compile.log`、`check.log`、`round{1,2,3}.log`、`pilot_win0.log`、`summarize.log`）。构建二进制 sha256 见 compile.log。
- 未改动 `docs/qoi-next-validation-5.md`、`qoi-next-plan.md`、`research/qoi-next/PLAN.md` 等用户未提交修改；未 git add/commit/stage。
