# QOI Next 第三轮同模式共享标签 N=6 验证报告（shared-tag）

对应共享任务 `task-12` / 时间线 `tree-ef590f593fe7e17f` / tasks=`shared-tag`。写入范围仅
`research/qoi-next/shared-tag/` 与 `bin/qoi-next-research/build-shared-tag/`；`prototype/`、
`tiers-fast/`、`fastpath/`、`hotpath/` 未修改；未执行 git add/commit/stage。

## 0. 结论摘要

- **同一份 {2,4} 专用实现同时实现了逐块基线与同模式共享标签 N=6。** 生成 `photo` 1024×1024 的
  NV12 与 I420（LEFT、无字典、无 alpha、单 Slice、16 样本块）码流逐字节相同：
  - `base24`（{2,4} 逐块）：**934,312 B = 7.1282 bpp**，与 PLAN 及第二轮基线一致；
  - `shared6`（N=6，混合组保留原标签）：**876,506 B = 6.6872 bpp**，与 PLAN 估算
    `934312 + 16384 − 6×12365 = 876506` 完全一致；
  - `shared6+groupraw`（额外允许全 RAW 组头）：**876,452 B = 6.6868 bpp**。该照片流中
    实际存在 9 个全 RAW 组，每组比混合写法少 6 B。
  16,384 个组中全 DIFF4 组 12,365 个、混合组 4,019 个、全 RAW 组 0 个（`shared6` 流）；
  显式块标签从 98,304 降到 24,114。逐块统计为 RUN 0 / DIFF2 264 / DIFF4 91,715 / RAW 6,325，
  与 PLAN 的独立计数一致。
- **主要结论（固定目标输入 `photo/nv12`）**：`shared6` 三轮解码中位数
  **3018.4 / 2896.6 / 3045.5 MP/s**，同码流 6.6872 bpp；`shared6+groupraw` 为
  **2797.7 / 2681.8 / 2914.3 MP/s**，6.6868 bpp。两者三轮中位数均 ≥ 2,000 MP/s 且落在
  6–7 bpp，按本轮稳定达标判据记录为**达标**。逐块 `base24` 虽然三轮也均 ≥ 2,000 MP/s
  （3046.4 / 2471.3 / 3099.5），但 7.1282 bpp 超出 6–7，**不满足码率判据**。
- **`photo/i420` 同配置也三轮 ≥ 2,000 MP/s**：`shared6` 2967.9 / 2068.2 / 2666.1，
  `shared6+groupraw` 2967.1 / 2008.8 / 3018.4；但 round2 余量仅 0.4–3.4%，且该轮 loadavg
  为 3.13→3.36，属于**边缘达标**，不能外推到更重负载。
- **共享标签的收益是码率，不是吞吐提升。** 相对逐块基线，码流少 57,806 B（−0.4410 bpp，
  −6.19%）；解码中位数与之同量级（NV12 三轮均值 `shared6` 2986.8 对 `base24` 2872.4，
  +4.0%；I420 为 2567.4 对 2721.1，−5.7%）。`shared6` 的 instr/B 从 2.4877 降到 2.3573，
  但 branch-miss/B 从 0.00347 升到 0.00563（组头/混合组分支）；两个方向的代价相抵。
- **编码对比 LZ4 Frame level 0（同轮、同程序）**：在 `photo/nv12` 与 `photo/i420` 上，
  `shared-enc` 三轮的耗时、instr/B、码流字节**三项均低于**同轮 LZ4（详见 5.3）。因此目标
  photo 输入的“每种输入编码需 LZ4 三项均低”成立。`base-enc` 与 `sharedraw-enc` 也同样三项
  均低。**`noise/nv12` 不成立**：LZ4 编码耗时在 3 轮中有 2 轮更低、instr/B 为 1.06 对 3.93、
  字节为 1,572,971 对 1,589,280（+1.04%）。若“每输入”包含噪声，则编码验收不通过。
- **整组 RAW 与连续 RAW**：`noise/nv12` 上逐块连续 RAW（`base24`）为 12.7502 bpp
  （原始帧的 1.0625×），`shared6` 混合组为 12.8752 bpp（1.0729×），`shared6+groupraw`
  为 12.1252 bpp（1.0104×）。同轮解码中位 `sharedraw-dec` 为 5539.2 / 2752.2 / 5796.4 MP/s，
  分别是 `memcpy`（20480.0 / 5589.4 / 16358.4 MP/s）的 0.270× / 0.492× / 0.354×；逐块 RAW
  为 0.221× / 0.432× / 0.262×。整组 RAW 在码率与速度上都优于连续逐块 RAW，但仍比 LZ4
  （1,572,971 B，12.0008 bpp）略大，且编码不敌 LZ4。
- **适用范围有限**：`ui/nv12`、`gradient/nv12`、真实 `win_img28`（NV12/I420）中，
  全 DIFF4 组数量为 0、0、1,043（占 144,000 组的 0.72%），`shared6` 比 `base24` 多
  0.1195–0.1250 bpp；解码速度也无收益。共享标签只应在全 DIFF4 组占比高的内容上启用。
- **验证**：`sharedtag_test` **33,875 checks / 0 failures**；含 864 组尺寸/图案/模式矩阵、
  16,493 条严格截断前缀、74 个头部/损坏用例、114 组偶数 Slice 组合、18 次输入页尾保护编码、
  36 次码流页尾保护解码、27 组 NV12/I420 互转逻辑对照，以及 26/26 条 baseline payload 与
  prototype `qn_encode` 逐字节相同。scalar 与 SIMD 在全部有效流上逐字节一致，在截断与
  损坏用例上返回相同错误码。

## 1. 实验码流（非定稿）

只支持 4:2:0、alpha=0、LEFT、16 样本块、无字典、单 Slice 主配置。头仍为 32 B，布局与
prototype 相同，flags 使用三个实验位；prototype 拒绝这些流，本解码器也拒绝 flags 不含
共享标签族标志的流（含 prototype 的 `flags=4`）。

| 偏移 | 长度 | 字段 |
|---:|---:|---|
| 0 | 4 | `QNXT` |
| 4 | 1 | version = 1 |
| 5 | 1 | model = 1（YUV） |
| 6 | 1 | sampling = 2（4:2:0） |
| 7 | 1 | alpha = 0 |
| 8 | 4 | width，LE32 |
| 12 | 4 | height，LE32 |
| 16 | 4 | flags，LE32 |
| 20 | 1 | slice_rows（0 或偶数） |
| 21 | 1 | group_n（分组流必须 6，逐块流必须 0） |
| 22 | 2 | 保留，必须 0 |
| 24 | 4 | full_blocks，由几何推导的完整 16 样本块数，LE32 |
| 28 | 4 | 保留，必须 0 |

flags：

| 位 | 值 | 含义 |
|---|---:|---|
| 2 | 0x0004 | DIFF2 启用（必须为 1） |
| 11 | 0x0800 | shared-tag 实验族（必须为 1） |
| 12 | 0x1000 | 分组语法；此时 `group_n=6` |
| 13 | 0x2000 | 允许 `GROUP_RAW` 组头（要求 bit 12） |

合法流 flags 恰为三种：`base24=0x804`、`shared6=0x1804`、`shared6+groupraw=0x3804`。
字典位和其他位必须为 0。`full_blocks = H·⌊W/16⌋ + 2·⌈H/2⌉·⌊⌈W/2⌉/16⌋`，O(1) 计算并
写入头部；解码器只校验它，不使用它作为解析长度。

完整块标签沿用 prototype 值：`0x00 RUN`、`0x01 DIFF2`（4 B）、`0x02 DIFF4`（8 B）、
`0x03 RAW`（16 B）；不足 16 样本的尾块直接写有效长度原值，无标签。位序与 prototype 相同：
样本 i 的 b bit 残差放在样本 i·b 的 LSB-first 位置；b=2/4 与 prototype 的 DIFF2/DIFF4 一致。

扫描组为 32×2：上行 Y 左、上行 Y 右、下行 Y 左、下行 Y 右、U、V，共 6 块。分组的 N=6 即
一个完整几何组，并写 1 B 组头：

| 组头 | 名称 | 后续内容（N=6 块） |
|---:|---|---|
| 0x00 | GROUP_MIXED | 6 条普通块记录（各自标签与载荷） |
| 0x01 | GROUP_DIFF4 | 6×8 B DIFF4 载荷，无块标签 |
| 0x02 | GROUP_RAW | 6×16 B RAW 载荷，无块标签；仅 flags bit 13 允许 |

全 DIFF4 组为 `1 + 48 = 49 B`，逐块写法为 `6×(1+8)=54 B`，节省 5 B；全 RAW 组为
`1+96=97 B`，逐块写法为 `6×(1+16)=102 B`，节省 5 B；混合组为 `1 + 原语法`，最坏
`1+6×17=103 B`，比逐块最坏多 1 B。容量上界 `encode_bound_420` 为
`32 + W·H + 2·cw·ch + full_blocks + complete_groups`（分组模式），完整组数为
`⌊W/32⌋·⌊H/2⌋`。

**不完整几何组**：只有 6 块都满 16 样本且下行 Y 存在时，该组才是完整几何组并使用组头；
否则该组不写组头，其全部块（含其中仍为 16 样本的块）都使用逐块语法，尾块写原值样本。
**组不跨 Slice**：4:2:0 的 `slice_rows` 必须为 0 或偶数；Slice 边界落在组行之间，完整组
因此不会跨 Slice。本实验流不实现 prototype 的 Slice 目录；`slice_rows` 只记录和校验这个
对齐约束，payload 与单 Slice 相同（LEFT 预测本来即每行复位）。

## 2. 实现

- `qn_shared_decode.hpp`：独立 C++14 头文件（namespace `qnshared`）。`decode_nv12` /
  `decode_i420(src, src_size, dst, dst_size, W, H, unpack)`，`unpack ∈ {UNPACK_SCALAR,
  UNPACK_SIMD}`。标量路径是覆盖任意尺寸/短尾/偶数 Slice 的参考实现；SSE2 快路径仅用于
  `W % 32 == 0 && H 为偶数` 的完整几何，其余几何走同一标量参考路径。
- `qn_shared_encode.hpp`：`encode_nv12` / `encode_i420(src, W, H, dst, cap, &n, mode,
  slice_rows)`，`mode ∈ {MODE_BASE, MODE_SHARED, MODE_SHARED_RAW}`。SSE2 快路径覆盖同一
  完整几何；任意尺寸/短尾走标量几何路径。`encode_bound_420(W, H, mode)` 给出最坏情况上界。
- **严格单遍**。解码器只用单调前进的 `const uint8_t* p` 读取输入，从不写输入，不保留可
  回退的游标；输出写入互不重叠的 16 B 块区间。快路径在读一个组前检查剩余字节：分组的
  最坏组为 103 B、逐块组为 102 B，不足时进入逐字节检查的标量处理；快路径内不会越过
  输入末尾。编码器所有输出都经 `Writer::put/put8` 追加到 `dst + pos`，`pos` 只增不减，
  没有 seek/回填接口；32 B 头（含推导的 `full_blocks`）在首个载荷字节之前一次写出，
  之后不再改写头部或长度。编码器对每组只保留一个 `BlockRec recs[6]` 暂存（判完组模式后
  立即写出），不会跨组缓存。
- **工作内存**：`sizeof(BlockRec)=18 B`，6 块组暂存 108 B；NV12 的 U/V 临时缓冲 32 B；
  解码左值状态 4 B（每分量 1 B，另有 NV12 U/V 临时 32 B）；DIFF2 静态查找表 1,024 B
  （`static const`，首次使用时初始化）。两个头文件不使用堆分配；基准中的输入帧、输出帧、
  码流缓冲区与每算子输出缓冲区由调用方/基准预分配并逐样本复用。
- **编码容量语义**：调用方可用 `encode_bound_420` 预分配；容量足够容纳实际码流时可成功
  （不必达到最坏上界），容量不足时返回 `DEC_ERR_CAPACITY`，此前已追加的 `dst` 字节可能
  被部分写入；Writer 从不写出 `cap` 之外。解码在写任何输出前检查 `dst_size`，不足返回
  `DEC_ERR_CAPACITY`。

## 3. 正确性验证

复跑 `bin/qoi-next-research/build-shared-tag/sharedtag_test`，输出
`RESULT: 33875 checks, 0 failures`（完整日志：[results/test_output.txt](results/test_output.txt)）。
每个正例流都由标量解码器与 SIMD 解码器各解一次并与原帧 `memcmp`，同时检查输出尾部的
金丝雀字节和输入未被修改；截断/损坏用例还要求两个解码器返回相同状态码。

| 类别 | 覆盖与计数 |
|---|---|
| 尺寸/图案/模式矩阵 | 24 个尺寸（1×1 至 280×175，含 1×2、31×3、32×2、37×19、47×3、63×5、65×3、97×19 等）× NV12/I420 × 6 种图案（全零、常量、+1 斜坡、+5 步长、随机、逐块混合）× 3 模式 = 864 组，均已标量+SIMD 往返 |
| 生成图小尺寸 | 47×3、33×3、37×19、64×64、280×175 × photo/ui/noise × NV12/I420 × 3 模式 = 90 组 |
| 分片/边界 | 64×64、60×36、48×3、37×19 上 slice_rows ∈ {2,4,6,8,16,32} 的偶数组合 114 组；除偏移 20 的 slice_rows 字节外码流与单 Slice 逐字节相同；断言完整组行不跨 Slice；奇数 slice_rows（1、3）编码返回 `DEC_ERR_FORMAT`，头部注入奇数也被两种解码器以 `DEC_ERR_FORMAT` 拒绝 |
| 截断与尾随 | 6 条流（photo 64×64 NV12 的 3 模式、photo 37×19 NV12 的 3 模式）全部严格前缀 16,493 条均被拒绝，且标量/SIMD 状态码一致；追加 1..32 B 尾随字节返回 `DEC_ERR_TRAILING` |
| 头部与损坏 | 74 个用例：魔数/版本/model/sampling/alpha、缺 DIFF2 位、缺实验族位（含 prototype flags=4）、未知位、字典位、保留字节、full_blocks±1、宽度改写、奇数 Slice、group_n≠6 与非分组流带 group_n；基线与共享流的非法标签/组头；无 groupraw 标志时的 `GROUP_RAW`；清 groupraw 标志解整组 RAW 流；共享 payload 在打开 groupraw 下仍成功等。两解码器返回状态一致 |
| 容量与空参数 | 精确实际大小成功；`cap=actual−1` 及 0/16/32/100 等不足容量返回 `DEC_ERR_CAPACITY` 且 `cap` 之外无写入；解码 `dst_size=need−1` 返回容量错误且不写出；`src/dst` 空、非法 unpack、W/H 参数不匹配均被拒绝 |
| 输入页尾保护 | 在 `mmap` 的数据页后紧接 `PROT_NONE` 页：18 次编码（photo 1024×1024 与 37×19、48×3 × NV12/I420 × 3 模式）与 36 次解码均未触发越界读或崩溃，结果与普通缓冲逐字节一致 |
| NV12/I420 | 27 组内容/尺寸/模式：NV12 与 I420 输入编码出的码流逐字节相同；两种布局解码分别等于对应原帧，且解出的 Y/U/V 逻辑平面一致（photo/ui/noise × 1024×1024/280×175/64×64 × 3 模式） |
| prototype 互操作 | 26/26 条单 Slice `base24` 流（含 1024×1024 photo 的 NV12/I420、280×175、64×64、48×3、37×19、33×3、31×3、17×1、15×1、1×1、2×2、65×3、97×19）的 32 B 之后 payload 与 prototype `qn_encode(dict=none,diff2=1)` 逐字节相同，头部除 flags（0x804 对 4）外全部相同；把 flags 改回 4 后 prototype 可正确解码我们的 payload；prototype 拒绝我们的三类实验流；本解码器以 `DEC_ERR_FORMAT` 拒绝 prototype 基线流 |
| 单遍结构 | 只追加的 Writer：用 `cap=40` 对 64×64 photo 共享流编码，前 32 B 头与完整参考流相同、返回容量错误、`cap` 之后无写入；`encode_nv12` 在 `cap=actual` 成功且逐字节等于参考流 |

照片流计数（`sharedtag_test` 与基准 JSON 的独立扫描一致）：
`base24 = 934,312 B`，RUN 0 / DIFF2 264 / DIFF4 91,715 / RAW 6,325；
`shared6 = 876,506 B`，组 16,384、全 DIFF4 组 12,365、混合组 4,019、显式标签 24,114；
`shared6+groupraw = 876,452 B`，全 RAW 组 9、混合组 4,010、显式标签 24,060。
噪声 1024×1024 NV12 的 `base24 = 1,671,200 B`（98,304 个 RAW 标签），
`shared6 = 1,687,584 B`（16,384 个混合组各多 1 B），
`shared6+groupraw = 1,589,280 B`（16,384 个全 RAW 组、无显式块标签），
与 6.3 的独立公式一致。

## 4. 基准方法

- 环境（WSL2）：Intel Core i9-9900K @ 3.60 GHz，16 逻辑核，
  Linux 6.18.58.1-microsoft-standard-WSL2，GCC/G++ 16.2.1；TSC 标定 3.6000 GHz；
  `perf_event_open` 的 cycles/instructions/branch-instructions/branch-misses 可用且未 multiplex
  （perf_available=true）。主构建 `g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra
  -Wno-unused-parameter`，SSE2 基线，无 `-march`/`-mssse3`/`-mavx2`。构建目录
  `bin/qoi-next-research/build-shared-tag/`。
- 绑核：`taskset -c 1` 加程序内 `sched_setaffinity`（CPU1；其他工作流使用 CPU2–4/CUDA）。
  三轮 1 分钟 loadavg：round1 3.02→3.02、round2 3.13→3.36、round3 3.33→3.33；补充运行
  2.67→2.98。共享宿主上各轮绝对吞吐波动明显（例如同轮 memcpy 在 5.2–10.6 G 之间），
  因此结论只用同轮/同二进制内的相对值与稳定的 instr/B、branch-miss/B，并逐轮记录 loadavg。
- 计时：每个场景先预热 3 次，再采 25 个样本；一个样本内对所有算子各调用一次，算子顺序按
  `(sample + op_index) % n` 轮转；每次调用前后用 `CLOCK_MONOTONIC_RAW` 与 `__rdtscp`
  夹住，并同时启停 perf 计数器；校验（`memcmp` 或逐字节比较预编码流）在计时区间之外完成。
  输入帧、共享输出缓冲、各算子输出缓冲与压缩上下文都在构造时分配并跨样本复用。
- 归一化：bpp `= 8×码流字节/像素`，**含 32 B 头**；instr/B 与 branch-miss/B 按**原始输入
  帧字节**归一（1024×1024 420 为 1,572,864 B，3840×2400 为 13,824,000 B）；MP/s 为
  `像素数/中位 ns`；P95 为对 25 个样本排序后在 0.95 分位线性插值。
- 对照：`memcpy` 为同尺寸原帧复制；`lz4-dec/lz4-enc` 使用 LZ4 Frame level 0，
  `LZ4F_preferences_t` 中 `blockSizeID=LZ4F_max64KB`、`blockMode=LZ4F_blockLinked`、
  `contentChecksumFlag=LZ4F_noContentChecksum`、`compressionLevel=0`、`autoFlush=0`，
  与第二轮基线配置相同；`qoypp` 使用 `include/qoypp.hpp` 的 NV12/yuv420p 同格式编解码。
- 样本：生成 `photo/ui/noise/gradient` 1024×1024 来自 `benchmark/qoypp_bench_image.cpp`；
  真实图来自 `bin/qoi-next-research/data/real/win_img28_{nv12,i420}.raw`（3840×2400，
  I420/NV12 逻辑样本相同）。主三轮只跑 `photo/nv12`、`photo/i420`、`noise/nv12`；
  `ui/nv12`、`ui/i420`、`gradient/nv12`、`real/win_img28/nv12`、`real/win_img28/i420`
  为单轮补充（25 样本/3 预热）。

## 5. 结果

### 5.1 码流字节、bpp 与组统计

1024×1024 主场景（含 32 B 头）：

| 场景 | base24 B / bpp | shared6 B / bpp | shared6+groupraw B / bpp | 组数 | 全 DIFF4 | 混合 | 全 RAW | shared 显式标签 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | 934,312 / 7.1282 | 876,506 / 6.6872 | 876,452 / 6.6868 | 16,384 | 12,365 | 4,019 | 0（groupraw 9） | 24,114 |
| photo/i420 | 与 photo/nv12 逐字节相同 | 同左 | 同左 | 16,384 | 12,365 | 4,019 | 0（groupraw 9） | 24,114 |
| noise/nv12 | 1,671,200 / 12.7502 | 1,687,584 / 12.8752 | 1,589,280 / 12.1252 | 16,384 | 0 | 16,384（groupraw 0） | 0（groupraw 16,384） | 98,304（groupraw 0） |

补充场景（单轮，bpp 含头；可见 UI/渐变/真实图几乎没有全 DIFF4 组）：

| 场景 | base24 bpp | shared6 bpp | sharedraw bpp | 组数 | 全 DIFF4 | 混合 | 全 RAW（sharedraw） |
|---|---:|---:|---:|---:|---:|---:|---:|
| ui/nv12、ui/i420 | 2.3135 | 2.4385 | 2.4346 | 16,384 | 0 | 16,384 | 85 |
| gradient/nv12 | 2.9649 | 3.0899 | 3.0899 | 16,384 | 0 | 16,384 | 0 |
| real/win_img28/nv12、i420 | 5.4585 | 5.5780 | 5.5689 | 144,000 | 1,043 | 142,957 | 1,753 |

### 5.2 解码（CPU1，25 样本；每轮中位数 MP/s，括号内为该轮 P95 µs）

`photo/nv12`：

| 实现 | round1 | round2 | round3 | instr/B | br-miss/B | bpp |
|---|---|---:|---:|---:|---:|---:|
| memcpy | 8609.0（195.7） | 7147.8（243.8） | 10034.2（277.4） | 0.0003 | 0.00001 | 12.0000 |
| lz4-dec | 5393.9（451.7） | 4841.1（474.8） | 5745.6（292.5） | 0.2099 | 0.00367 | 11.9590 |
| qoypp | 587.3（2836.0） | 606.1（3160.7） | 614.0（2659.4） | 11.918 | 0.02315 | 5.9005 |
| base24 | 3046.4（568.5） | 2471.3（632.8） | 3099.5（561.5） | 2.4877 | 0.00347 | 7.1282 |
| **shared6** | **3018.4（541.6）** | **2896.6（643.6）** | **3045.5（593.8）** | **2.3573** | **0.00563** | **6.6872** |
| **shared6+groupraw** | **2797.7（656.5）** | **2681.8（765.6）** | **2914.3（538.9）** | **2.3577** | **0.00558** | **6.6868** |

`photo/i420`：

| 实现 | round1 | round2 | round3 | instr/B | br-miss/B | bpp |
|---|---|---:|---:|---:|---:|---:|
| memcpy | 10591.7（152.8） | 5216.8（269.0） | 9287.7（221.9） | 0.0003 | 0.00001 | 12.0000 |
| lz4-dec | 3803.3（406.3） | 3040.2（561.7） | 4011.4（436.7） | 0.7448 | 0.00816 | 11.6443 |
| qoypp | 586.0（2182.9） | 457.7（3092.0） | 560.6（2597.4） | 12.584 | 0.02384 | 5.9005 |
| base24 | 3092.2（526.2） | 2181.8（593.0） | 2889.4（634.9） | 2.4247 | 0.00348 | 7.1282 |
| **shared6** | **2967.9（503.2）** | **2068.2（807.7）** | **2666.1（491.3）** | **2.2837** | **0.00561** | **6.6872** |
| **shared6+groupraw** | **2967.1（479.3）** | **2008.8（817.7）** | **3018.4（501.3）** | **2.2854** | **0.00556** | **6.6868** |

同轮相对 `memcpy` 的中位吞吐：`shared6` 在 `photo/nv12` 为 0.35× / 0.405× / 0.30×，
在 `photo/i420` 为 0.28× / 0.396× / 0.287×。标量参考路径（`base-scalar-dec` /
`shared-scalar-dec`）photo/nv12 约 590–612 MP/s、I420 约 550–612 MP/s，仅用于状态一致性
对照，不是性能候选。

要点：

- `shared6` 相对 `base24` 的 instr/B 更低（NV12 2.3573 对 2.4877，−5.2%），但
  branch-miss/B 更高（0.00563 对 0.00347，约 1.62×）：省下的标签检查被混合组/组头的
  不可预测分支部分抵消。两者的中位吞吐在运行波动范围内同量级，码率收益（−0.441 bpp，
  −6.19%）是明确收益。
- round2 的绝对吞吐整体偏低（loadavg 3.13→3.36，memcpy/NV12 也只有 7147.8 MP/s）；
  i420 的 `shared6` 与 `sharedraw` 分别只有 2068.2 与 2008.8 MP/s，属于边缘达标。
- `qoypp` 与 LZ4 的 `photo` 码率比本候选更小（5.9005 / 11.9590 bpp），但解码吞吐仅
  587–614 / 4841–5746 MP/s；本候选以更大的码率换取 2.9–3.0 G 解码吞吐（bpp 6.6872）。

### 5.3 编码对比 LZ4 Frame level 0（同轮，25 样本）

每格为“中位 µs（MP/s）”，最后两列为三轮共用的 instr/B 与码流字节/bpp。

`photo/nv12`：

| 编码器 | round1 | round2 | round3 | instr/B | 字节 / bpp |
|---|---|---:|---:|---:|---:|
| lz4-enc | 1276.4（821.5） | 1168.6（897.3） | 1054.4（994.5） | 7.545 | 1,567,492 / 11.9590 |
| qoypp | 3237.9（323.8） | 3098.0（338.5） | 2738.3（382.9） | 16.124 | 773,389 / 5.9005 |
| base24 | 883.1（1187.4） | 863.7（1214.1） | 713.2（1470.2） | 5.100 | 934,312 / 7.1282 |
| **shared6** | **649.7（1613.9）** | **753.9（1390.9）** | **617.2（1698.9）** | **4.426** | **876,506 / 6.6872** |
| **shared6+groupraw** | **608.9（1722.1）** | **872.9（1201.3）** | **546.1（1920.1）** | **4.506** | **876,452 / 6.6868** |

`photo/i420`：

| 编码器 | round1 | round2 | round3 | instr/B | 字节 / bpp |
|---|---|---:|---:|---:|---:|
| lz4-enc | 1387.7（755.6） | 2185.5（479.8） | 1406.9（745.3） | 10.238 | 1,526,236 / 11.6443 |
| qoypp | 2805.7（373.7） | 4062.0（258.1） | 2874.0（364.8） | 15.664 | 773,389 / 5.9005 |
| base24 | 676.2（1550.7） | 1101.8（951.7） | 706.8（1483.6） | 5.166 | 934,312 / 7.1282 |
| **shared6** | **506.6（2069.8）** | **807.3（1298.9）** | **513.0（2044.0）** | **4.483** | **876,506 / 6.6872** |
| **shared6+groupraw** | **521.4（2011.1）** | **822.1（1275.5）** | **511.0（2052.0）** | **4.632** | **876,452 / 6.6868** |

编码的逐轮 P95：`photo/nv12` 的 `shared6` 为 1058.6 / 1109.5 / 921.3 µs（LZ4 为 1963.7 /
1910.1 / 1548.1 µs），`photo/i420` 的 `shared6` 为 813.3 / 1345.4 / 852.4 µs（LZ4 为
1774.6 / 3799.2 / 2181.0 µs）。全部算子的逐轮 P95、min、max 见
[results/bench_rounds.csv](results/bench_rounds.csv) 与原始 JSON 的 `samples_ns`。

在 `photo/nv12` 与 `photo/i420` 上，`base24`、`shared6`、`shared6+groupraw` 三轮的
中位耗时、instr/B、码流字节都低于同轮 `lz4-enc`；例如 `photo/nv12` 的 `shared6` 在三轮
的耗时分别为 LZ4 的约 0.51× / 0.65× / 0.59×，instr/B 为 0.59×，字节为 0.56×。`qoypp`
在 photo 上码流更小（5.9005 bpp）但编码速度只有 258–383 MP/s，且明显慢于本编码器。
注意 `photo` 上 LZ4 的字节数接近原始帧（NV12 1,567,492 B 对原始 1,572,864 B），所以
“字节更少”不是困难项；真正制约编码对比的是耗时与指令数，本实现在 photo 上两项也都低。

### 5.4 噪声：整组 RAW、连续 RAW 与相对 memcpy

`noise/nv12` 原始帧 1,572,864 B；全部 98,304 个完整块在 {2,4} 下都是 RAW。

| 流 | 字节 | bpp | 相对原始帧 | round1 MP/s（P95 µs） | round2 | round3 | 相对同轮 memcpy（R1/R2/R3） | instr/B | br-miss/B |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|
| base24（连续逐块 RAW） | 1,671,200 | 12.7502 | 1.0625× | 4535.4（385.7） | 2416.6（1227.0） | 4281.6（364.0） | 0.221 / 0.432 / 0.262 | 1.2062 | 0.00034 |
| shared6（全为混合组） | 1,687,584 | 12.8752 | 1.0729× | 4415.1（338.8） | 2062.5（1025.7） | 4736.1（298.1） | 0.216 / 0.369 / 0.290 | 1.2996 | 0.00035 |
| **shared6+groupraw（全组 RAW）** | **1,589,280** | **12.1252** | **1.0104×** | **5539.2（305.4）** | **2752.2（1287.1）** | **5796.4（229.9）** | **0.270 / 0.492 / 0.354** | **0.8108** | **0.00002** |
| memcpy | 1,572,864 | 12.0000 | 1.0000× | 20480.0（118.8） | 5589.4（1909.2） | 16358.4（140.0） | 1 | 0.0003 | 0.00001 |

噪声编码同轮对照：

| 编码器 | round1 µs（MP/s） | round2 | round3 | instr/B | 字节 / bpp |
|---|---|---:|---:|---:|---:|
| lz4-enc | 441.8（2373.4） | 535.5（1958.1） | 467.8（2241.5） | 1.0586 | 1,572,971 / 12.0008 |
| base24 | 571.8（1833.8） | 814.8（1286.9） | 619.4（1692.9） | 4.6030 | 1,671,200 / 12.7502 |
| shared6 | 626.3（1674.2） | 827.0（1267.9） | 707.9（1481.2） | 5.1557 | 1,687,584 / 12.8752 |
| shared6+groupraw | 474.4（2210.3） | 464.3（2258.4） | 470.0（2231.0） | 3.9265 | 1,589,280 / 12.1252 |

- 整组 RAW 把 16,384 个全 RAW 组从 103 B（组头+6 条 RAW 记录）降到 97 B（组头+96 B 载荷），
  相对连续逐块 RAW 节省 81,920 B（5 B/组），噪声膨胀从 1.0625× 降到 1.0104×；
  相对 `shared6` 的混合写法节省 98,304 B。相对 LZ4 Frame 仍多 16,309 B（+1.04%）。
- 整组 RAW 的解码吞吐为同轮 memcpy 的 0.27–0.49×，比连续逐块 RAW 高约 14–35%
  （按各轮中位数比值 5539.2/4535.4=1.221、2752.2/2416.6=1.139、5796.4/4281.6=1.354），
  instr/B 从 1.2062 降到 0.8108。原因是一次组头分支后连续复制 96 B，避开了每块的
  RAW 标签分支（branch-miss/B 仅 0.00002）。
- 编码上，整组 RAW 仅在 round2 快于 LZ4；instr/B 3.93 对 1.06 明显更高，码流也略大，
  因此噪声输入的编码三项均低不成立。LZ4 在噪声上的优势来自其面向随机数据的
  literal 级复制，不包含逐块结构。

### 5.5 补充场景：UI、渐变与真实 win_img28（单轮，25 样本）

| 场景 | base24 解码 MP/s / bpp | shared6 解码 MP/s / bpp | sharedraw 解码 MP/s / bpp | 同轮 memcpy MP/s |
|---|---:|---:|---:|---:|
| ui/nv12 | 5095.1 / 2.3135 | 5475.6 / 2.4385 | 5137.6 / 2.4346 | 13565.0 |
| ui/i420 | 5910.8 / 2.3135 | 5201.3 / 2.4385 | 5524.6 / 2.4346 | 16156.8 |
| gradient/nv12 | 3088.6 / 2.9649 | 2934.7 / 3.0899 | 2747.8 / 3.0899 | 11755.3 |
| real/win_img28/nv12 | 1844.1 / 5.4585 | 1735.9 / 5.5780 | 1822.3 / 5.5689 | 8175.3 |
| real/win_img28/i420 | 1871.7 / 5.4585 | 1827.7 / 5.5780 | 1822.2 / 5.5689 | 6559.9 |

- UI、渐变与真实 `win_img28` 的全 DIFF4 组占比极低（0%、0%、0.72%），`shared6` 几乎
  全部落入混合组，因此每个完整组多 1 B：UI 与渐变 +0.1250 bpp，真实图 +0.1195 bpp；
  `sharedraw` 只回收其中全 RAW 组的部分开销，仍高于基线。解码吞吐差异在运行波动内，
  没有一致收益。**不应把这些内容作为共享标签的默认启用对象。**
- 对照：UI 上 LZ4 解码 8335.3 / 8908.9 MP/s（8,356 / 8,511 B），qoypp 解码 5637.5 /
  6826.7 MP/s（30,795 B，0.2349 bpp）；渐变上 qoypp 687.4 MP/s（2.3491 bpp）、LZ4
  8738.1 MP/s（20,417 B）；真实 `win_img28/nv12` 上 qoypp 447.8 MP/s（4.4683 bpp）、
  LZ4 解码 1745.4 MP/s（7,344,026 B）、本候选 1844.1 MP/s（5.4585 bpp，`base24`）。
  这些内容的码率/速度权衡与 photo 不同，不能由 photo 外推。

### 5.6 验收判定

| 判据 | 结果 |
|---|---|
| `photo/nv12`：同一码流 6–7 bpp 且三轮解码中位数均 ≥ 2,000 MP/s | `shared6`：6.6872 bpp，3018.4 / 2896.6 / 3045.5 → **是**；`shared6+groupraw`：6.6868 bpp，2797.7 / 2681.8 / 2914.3 → **是**；`base24`：7.1282 bpp 超出 → 否 |
| `photo/i420`：同一码流 6–7 bpp 且三轮解码中位数均 ≥ 2,000 MP/s | `shared6`：2967.9 / 2068.2 / 2666.1 → **是（round2 边缘）**；`shared6+groupraw`：2967.1 / 2008.8 / 3018.4 → **是（round2 边缘）**；`base24` bpp 超出 → 否 |
| `photo/nv12` 编码：耗时、instr/B、字节三项均低于同轮 LZ4 | `base24` / `shared6` / `shared6+groupraw` 三轮均 **是** |
| `photo/i420` 编码：同上 | 三者三轮均 **是** |
| `noise/nv12` 编码：同上 | 否：LZ4 耗时在 2/3 轮更低、instr/B 1.06 对 3.93–5.16、字节 1,572,971 对 1,589,280（最小的 `sharedraw` 仍大 1.04%） |
| `ui`、`gradient`、真实 `win_img28` | 不属于 6–7 bpp 稳定达标范围；共享分组使 bpp 变差，不建议使用 |

结论表述：**在固定的生成 `photo/nv12` 上，`shared6` 与 `shared6+groupraw` 均以 6.6872 /
6.6868 bpp 的三轮解码中位数 ≥ 2,000 MP/s，稳定达标；`photo/i420` 也达标但 round2 余量很小。
编码对 `photo/nv12` 与 `photo/i420` 三项均优于 LZ4；对 `noise/nv12` 不优于 LZ4，故若“每输入”
包含噪声，则编码验收整体不成立。**

## 6. 局限与未解决项

- 单机 WSL2（i9-9900K）共享宿主，三轮的 1 分钟 loadavg 为 3.02–3.36（另有工作流占用
  CPU2–4/CUDA），轮间绝对吞吐波动明显（同轮 memcpy 可差近 2 倍）；结果只用于同机同轮
  比较，不代表目标 Xeon/AArch64 的绝对性能。i420 round2 的 2068.2 / 2008.8 MP/s 接近
  2,000 下沿，跨负载稳定性有限。
- 只实现固定 4:2:0、alpha=0、LEFT、无字典、16 样本块、无 RGB/变换/2D 预测/多档位；
  N 固定为 6，PLAN 中 N=4/8/16/32 的灵敏度对照未实现（其跨扫描组暂存成本也未测）。
- SIMD 快路径仅覆盖 `W % 32 == 0 && H 为偶数` 的完整几何；奇数尺寸、短尾、不完整几何组、
  任意偶数 `slice_rows` 走标量参考路径，已做逐字节正确性验证，但没有性能结论。
- 不实现 prototype 的 Slice 目录、`qn_decode_slice` 随机 Slice 解码或流式分块接口；
  `slice_rows` 只作为一个必须为偶数、保证组不跨 Slice 的头部约束，payload 与单 Slice 相同。
- 本报告是实验码流验证，不是定稿规范；未做规范文档、两页 PDF、独立解码器互操作或
  AArch64/CUDA 验证；flags 位与标签值只在本实验约定。
- 错误路径测试含 74 个定向损坏用例与 16,493 条严格截断前缀，但不是完整 fuzz；错误码
  是本解码器自己的枚举，不保证与 prototype 的数值错误码相同。
- “不回读输入”由代码结构（只前进的游标、Writer 只追加）与 mmap 页尾保护测试支持，
  不是形式化证明；页尾保护只捕获越过缓冲末尾的读，不捕获缓存或向后重读语义。
- 基准的 `photo` 结果为三轮 25 样本；补充的 UI/渐变/真实 `win_img28` 仅单轮 25 样本，
  真实图只覆盖 `win_img28`（未覆盖 `win_img0`/`win_img50`），不代表真实视频帧/屏幕内容
  总体。工作内存计数不含调用方输入、输出与码流缓冲。
- 编码容量不足时可能已向 `dst` 写入部分字节（返回值标明容量错误）；调用方应先以
  `encode_bound_420` 分配。这一点与“失败时不写任何输出”的契约不同，本报告不主张后者。

## 7. 复现

在 WSL 仓库根目录 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`：

```bash
# 构建（-O2 -DNDEBUG -std=c++14，SSE2 基线）并跑 33875 项正确性检查
bash research/qoi-next/shared-tag/build.sh -O2 all
bin/qoi-next-research/build-shared-tag/sharedtag_test

# 三轮主表（CPU1，25 样本，3 预热）
for n in 1 2 3; do
  taskset -c 1 bin/qoi-next-research/build-shared-tag/sharedtag_bench --samples 25 --warmup 3 --cpu 1 \
    --scenarios photo/nv12,photo/i420,noise/nv12 \
    --out research/qoi-next/shared-tag/results/bench_round$n.json
done
# 单轮补充场景
taskset -c 1 bin/qoi-next-research/build-shared-tag/sharedtag_bench --samples 25 --warmup 3 --cpu 1 \
  --scenarios ui/nv12,ui/i420,gradient/nv12,real/win_img28/nv12,real/win_img28/i420 \
  --out research/qoi-next/shared-tag/results/bench_supplementary.json

# JSON -> CSV/Markdown
python3 research/qoi-next/shared-tag/summarize.py \
  research/qoi-next/shared-tag/results/bench_round1.json \
  research/qoi-next/shared-tag/results/bench_round2.json \
  research/qoi-next/shared-tag/results/bench_round3.json \
  research/qoi-next/shared-tag/results/bench_supplementary.json

# 一键重建全部（构建、测试、三轮、补充、汇总）
bash research/qoi-next/shared-tag/run_all.sh
```

## 8. 文件清单

- `qn_shared_decode.hpp`：实验码流解码器（scalar 参考路径、SSE2 快路径、组/头校验）。
- `qn_shared_encode.hpp`：实验码流编码器（{2,4}、N=6 组暂存、GROUP_RAW、严格追加 Writer）。
- `sharedtag_test.cpp`：33,875 项正确性/边界/互操作测试。
- `sharedtag_bench.cpp`：CPU 绑核、TSC/perf、逐样本校验、LZ4/qoypp/memcpy 对照、JSON 输出。
- `build.sh`、`run_all.sh`、`summarize.py`。
- `results/bench_round1.json`、`results/bench_round2.json`、`results/bench_round3.json`：
  三轮主测量原始数据（每轮 3 场景 × 12 算子 × 25 样本）。
- `results/bench_supplementary.json`：UI/渐变/真实 `win_img28` 单轮补充数据。
- `results/bench_rounds.csv`：所有 JSON 的长表汇总（182 行，含每算子 decode/encode 指标）。
- `results/streams.csv`：所有场景的字节/bpp/块/组统计。
- `results/SUMMARY.md`：由 `summarize.py` 自动生成的表（与本节数字同源）。
- `results/test_output.txt`：正确性测试完整输出（末行 `RESULT: 33875 checks, 0 failures`）。
- `REPORT.md`：本文件。
