# QOI Next 多档位 {2,3,4,5,6}+RAW 专用实现验证（tiers-fast）报告

对应共享任务 `task-9` / 时间线 `tree-97bb1ccc78382107` / tasks=`tiers-fast`。写入范围仅
`research/qoi-next/tiers-fast/` 与 `bin/qoi-next-research/build-tiers/`；`prototype/`、`fastpath/`
未修改；未执行 git add/commit/stage。

## 0. 结论摘要

- **同一专用实现（同一份 `qn_tier_decode.hpp`/`qn_tier_encode.hpp`）实现了 16 样本块的
  自适应有符号位宽档位 {2,3,4,5,6} + RAW，保留 RUN/INDEX。** 生成 `photo` 1024² 的
  NV12/I420（dict=none，photo 上 direct/FIFO 同码率因为 INDEX=0）实测码流
  **852,996 B = 6.507843 bpp（含 32 B 头）**：T2 264 / T3 27,827 / T4 63,888 /
  T5 4,277 / T6 0 / RAW 2,048 / RUN 0 / INDEX 0。减去 32 B 头后的 payload
  852,964 B、档位计数与 E2b 统计模型逐项一致（E2b 的 6.507599 不含头，含头为 6.507843）。
- **速度（主构建 g++ -O2 SSE2，CPU1，25/51 样本中位数）**：photo 1024² 上
  `tier-simd-none` 为 **1.63–2.02 G MP/s**（三次 25/25/51 样本运行：NV12 1629.5 /
  1951.6 / 1840.9；I420 2016.1 / 1803.5 / 1962.9），`tier-simd-fifo` 为
  **1.64–1.81 G MP/s**；`tier-simd-direct`（FNV）约 0.66–0.73 G。
  作为同次对照，fastpath 基线 `fast-simd-none` 为 2.91–3.46 G、`fast-simd-fifo` 2.49–2.92 G。
- **对关键问题的回答：6–7 bpp 已由真实实现达成；2–4 G 只在 2 G 下沿附近，未稳定进入。**
  5 个 photo 场景×运行中只有 1 个中位数（I420 主运行 2016.1）≥ 2000 MP/s，其余为
  1.63–1.96 G；同实现全档位的速度是同次 fastpath-none 基线的 50–66%。
  因此**不能把“同一配置同时达到 6–7 bpp 与 2–4 G MP/s”记为已稳定确认**；准确表述是：
  bpp 达标、速度约为 2 G 下沿（差的运行约 1.6–1.8 G），还需消除多档位调度的开销才能
  稳健进入 2–4 G。
- **多档位本身的代价**：同一实现只启用 {2,4}（7.128 bpp，`tier-base-simd-none`）时
  2.22–2.63 G；打开 {3,5,6} 后 bpp −0.620（−8.7%）但速度降 **约 20–25%**，
  instr/B 2.92–2.97 → 3.99–4.05，branch-miss/B 0.0038–0.0040 → 0.0081–0.0085（约 2.1–2.2 倍）。
  另外，即便只用 {2,4}，这套含 5 个档位分支的实现也比 fastpath 精简基线慢约 20–25%
  （instr/B 2.97 对 2.49）——**代码体积/寄存器压力与分支可预测性**都是成本，
  不只是非 4 bit 解包指令。
- **UI/真实/RGB24**：全档位对 bpp 有收益（ui/nv12 none 2.3135→2.1826、direct
  0.9636→0.9499、FIFO 0.7543→0.7537；真实 win_img28 420 5.4585→4.7043；photo/rgb24
  15.1572→14.0312），但 SIMD 解码都达不到 2–4 G：ui/nv12 1.08–1.16 G、noise/nv12
  0.98 G、win_img28/nv12 0.86–0.96 G、win_img28/i420 0.81–0.90 G、photo/rgb24 0.50 G。
  UI 的 FIFO 下标量/SWAR 路径达到 2.45–2.47 G（SIMD 反而 1.16 G），noise 的标量
  路径 2.18 G（全部 RAW，SIMD 0.98 G）。
- **验证**：`tier_codec_test` **9925 checks / 0 failures**；scalar/SWAR/SSE2 三种解包、
  三种字典、两种策略在尺寸矩阵/生成图/真实图上逐字节往返；E2b 交叉校验 14 条 none 流
  全部 OK（`results/e2b_crosscheck.json`）；{2,4} 策略的 payload 与 prototype
  `qn_encode`（none/direct/FIFO）逐字节一致；prototype 拒绝实验档位流，本解码器也拒绝
  prototype 基线流（flags 区分）。

## 1. 实验码流（非定稿、与 prototype 基线区分）

**头**（沿用 32 B 布局，仅 flags 不同）：

- magic `QNXT`、version 1、model 0/1、sampling 0/2、alpha=0、width/height、slice_rows=0、
  预留字节 0、offset 24 的 `total_tags` 统计所有完整块发出的标签数（短尾不带标签、不计）。
- `flags = dict | (1<<2) | (1<<10)`：bits 0–1 字典 0=none、1=direct(FNV-1a 64 槽)、2=FIFO 64 槽；
  bit 2 固定为 1（DIFF2 启用）；**bit 10 = 0x400 为本次实验的 tiers 扩展标志**，其余位必须 0。
  即 none=1028、direct=1029、FIFO=1030。prototype 的基线 flags 是 4/5/6，遇到 bit 10 报错；
  本解码器要求 flags 精确等于上述值，因此拿到 prototype 基线流返回 `DEC_ERR_FORMAT`。
- **实验性质**：只支持 alpha=0、RGB24/I420/NV12、单 Slice、LEFT 预测、tag_group/long_match/
  rgb_transform/2D 预测器均关闭。标签值、flags 位都未定稿，不要与 prototype 码流混用。

**标签**（1 B 标签；完整块 16 样本）：

| 标签 | 名称 | 载荷 | 残差范围与语义 |
|---|---|---:|---|
| 0x00 | RUN | 0 B | 16 个样本都等于当前左值 |
| 0x01 | DIFF2 | 4 B | b=2，有符号残差 ∈ [-2, 1]（与 prototype DIFF2 一致） |
| **0x06** | **DIFF3** | **6 B** | b=3，∈ [-4, 3]（新增） |
| 0x02 | DIFF4 | 8 B | b=4，∈ [-8, 7]（与 prototype DIFF4 一致） |
| **0x07** | **DIFF5** | **10 B** | b=5，∈ [-16, 15]（新增） |
| **0x08** | **DIFF6** | **12 B** | b=6，∈ [-32, 31]（新增） |
| 0x03 | RAW | 16 B | 原值 |
| 0x40–0x7F | INDEX | 0 B | 低 6 位为字典槽号（须已写入） |

其他标签（含 prototype 的 TAIL 0x04、LM 0x05、0x09–0x3F、≥0x80）在本实验子集均返回
`DEC_ERR_CORRUPT`。对 b∈{2..6}，每个样本存 b 位补码低 b 位，**按样本 i 放在位偏移 i·b 处、
小端 LSB-first**；载荷 `ceil(16b/8)=2b` B。b=2/4 与 prototype 的 DIFF2/DIFF4 位序相同；
b=3/5/6 是新档位。符号扩展例子：3 bit 的 0..3 表示 0..3，4..7 表示 −4..−1。

**编码决策顺序**（完整块，16 样本）：RUN → INDEX（仅 direct/FIFO 查字典）→ 最小可行档位
b ∈ {2,3,4,5,6}（所有残差在 [−2^(b−1), 2^(b−1)−1]）→ RAW。
残差 `r_i = int8(vals[i] − prev)`，`prev` 为左值或前一个样本（模 256 后按 int8 解释）。
与 prototype 相同：只有完整且非 RUN、非 INDEX 的档位/RAW 块写字典；RUN、INDEX、短尾不写。
短尾按几何直接写 n 个原值字节、无标签、不查/不写字典、更新左值；4:2:0 奇数末行无下行 Y。
扫描组顺序与 prototype 一致：4:2:0 为每组 32×2（上行 Y×2、下行 Y×2、U、V），RGB24 为 16×1 的 R/G/B。

**字典**：none 不查不写；direct 用 prototype 同款 FNV-1a(16 B) 折叠 6 bit；FIFO 64 槽按写指针
顺序覆盖，编码器扫描 64 槽精确比较（fastpath 编码器没有 FIFO，本次补上）。

**消融策略 `TIERS_2_4`**：同一代码把 3/5/6 关闭，决策退化为 RUN→INDEX→DIFF2→DIFF4→RAW；
输出头仍带 bit 10（否则原型会接受它，不能证明实验码流可区分）。用于同实现内量化“多档位”
的代价；去掉 flags 的 bit 10 后其 payload 与 prototype `qn_encode` 完全相同（测试逐字节核对）。

## 2. 实现

- `qn_tier_decode.hpp`：独立 C++14 头文件（namespace `qntier`）；`qn_tier_encode.hpp`：编码器。
  未 include/修改 fastpath/prototype 源码；只复制并扩展了解包与扫描思路。
- 解码入口：`decode_rgb24 / decode_i420 / decode_nv12 (src, n, dst, cap, W, H, unpack, dict)`，
  `unpack ∈ {UNPACK_SCALAR, UNPACK_SWAR, UNPACK_SIMD}`。三种都实现了全部档位。
- **SSE2 SIMD 档位解包**（主路径，shared `simd::finish`：4 级 `pslldq+paddb` 前缀和、加左值、
  存 16 B、广播末字节回向量左值）：
  - b=2：一个 256 项 `lut2`（1 KB）把 1 B 映射为 4 个符号扩展残差，4 次查表 → 128 位；
  - b=3：4 个 12-bit 组各含 4 个残差；把 `2g` 复制进 4 个 16-bit lane，`pmulhuw` 配
    `2^(15−3i)` 提取 `g>>3i`，再 `(raw^4)−4` 二补码、`packs_epi16` 打包成 16 B；
  - b=4：`pand/psrlw/punpcklbw` 解半字节 + 符号扩展（与 fastpath 同思路）；
  - b=5：`lut10[1024]`（2 KB），8 次查表拼 16 B；b=6：`lut12[4096]`（8 KB）。
  - 快速循环要求 `end−p ≥ 17`（覆盖最坏 RAW）；不足时转入 `noinline` 的
    `decode_block_edge_scalar`（全边界检查的标量解码），不会越界读。非整宽/奇数高走通用的
    全边界检查标量几何路径（仍逐字节正确）。
- **SIMD 调度布局**（编译期 `QNT_SIMD_DISPATCH`，默认 **1**）：
  - 0 = 仅 DIFF4 内联；其他档位+RAW/RUN/INDEX/错误进一个 `noinline decode_non4_simd`；
  - **1（默认，实测最好）= DIFF4 + DIFF3 内联；其余同 0；**
  - 2 = 五个档位全部内联（初版）；
  - 3 = 五个档位全部内联但共享一段前缀和/写回/字典尾部。
  消融见 `5.3：1 与 3 在噪声内相近（1 的绝对 MP/s 最高），0/2 明显更慢。默认取 1。
- **SCALAR 变体**：通用 LSB-first 位读取 + 逐样本累加；**SWAR 变体**：用同一通用位读取先展开
  16 B 残差，再用 fastpath 的 64 位 `badd64/prefix8` 字节前缀和。两者未针对速度做专门展开
  （比 fastpath 的 nibble/表查找 SWAR 慢），只作正确性与次级对照，不是性能结论的依据。
- **编码器**：SSE2 计算 `psubb` 残差；对 b=2..6 分别用阈值比较掩码（`cmpgt_epi8` 的
  hi/lo 对）判定可行性并选最小档；b=2 标量拼 32 位、b=3 用 32-bit lane 折叠、b=4 用
  `packus_epi16` 还原 fastpath 写法、b=5/6 用通用位写入器；无 SSE2 时有纯标量回退（未在
  本次 x86 构建启用）。容量上界与 fastpath 相同（32 + raw + 完整块数），不足返回
  `DEC_ERR_CAPACITY`。编码器支持 none/direct/FIFO；FIFO 编码为 64 槽线性扫描，慢是预期。

## 3. 正确性与验证

`tier_codec_test`（默认 dispatch=1 主构建）输出 **`9925 checks, 0 failures`**，覆盖：

1. **小尺寸矩阵**：1:1、2×2、15×1、16×1、17×1、31×3、32×2、33×3、37×19、47×3、48×3、
   63×5、64×64、280×175 × 3 格式（RGB24/I420/NV12）× 3 组确定性图案（含 RUN、小残差、
   tier2/3/4/5/6、RAW、块复制/行复制等）× 3 字典 × 2 策略；
2. **逐样本/逐字节往返**：每种流用 scalar、SWAR、SIMD 三个解码器解码，`memcmp` 原帧全等；
   编码容量不足、解码容量不足返回 `DEC_ERR_CAPACITY`；
3. **档位边界精心构造的 16×1 RGB24 帧**：残差 +1,+2,+4,+8,+16,+32 分别得到
   DIFF2、DIFF3、DIFF4、DIFF5、DIFF6、RAW；−1,−2,−4,−8,−16,−32,−33 分别得到
   DIFF2、DIFF2、DIFF3、DIFF4、DIFF5、DIFF6、RAW（三个通道块都核对标签与解码）；
4. **最小档位判定**：对 dict=none 的 full 与 2_4 流，从原图按 LEFT 重新计算每块的最小可行
   档位，与扫描出的实际标签序列逐元素比较，全等；
5. **生成图**：photo/ui/noise × rgb24/i420/nv12 1024² 全部重往返（3 解包 × 3 字典 × 2 策略）；
6. **真实图**：`bin/qoi-next-research/data/real/win_img28_{i420,nv12}.raw`（3840×2400）
   全部重往返，并核对 E2b 计数；真实 RGB24 的正确性未在本次测试中加载（RGB24 正确性
   由小矩阵与生成 photo/ui/noise 覆盖）；
7. **与 prototype 的关系**：{2,4} 策略流在 all 字典下与 prototype `qn_encode` 的 32 B 头之后
   完全一致（头只差 bit 10）；prototype 解码实验档位流返回非 0；本解码器解码 prototype
   基线流返回 `DEC_ERR_FORMAT`；photo 1024² NV12 的 baseline 策略 none/direct/FIFO 三者
   `934312 B` 且 payload 与 prototype 一致（对应 7.1282 bpp）；
8. **错误路径**（64×64 NV12 none 流）：魔数、版本、去掉 bit10、多余 flag、reserved20/28、
   total_tags、按错误字典解、截断、尾随字节、标签 0x04/0x05/0x09/0x80 均报错；
   将首标签改为未初始化 INDEX 报 `DEC_ERR_INDEX`；RAW 载荷截断报 `DEC_ERR_TRUNCATED`；
   该流的**所有严格前缀（cut=32..size−1）全部被拒绝**；输出容量不足报容量错误；
9. **SIMD 解包内核直接单测**：对 b=2..6 各 5000 组随机载荷，`expandB` 与标量位读取的
   16 个残差逐字节比较全部一致（开发中曾借此定位 expand3 的二补码符号扩展与 expand5 的
   32-bit 边界位移 bug，现已修复）。

**E2b 交叉校验**（`crosscheck_e2b.py` → `results/e2b_crosscheck.json`）：14 条 none 流
（7 场景 × full/2_4）的 payload 字节数与全部档位计数均与 E2b 模型相等（`all_ok=true`）。
关键行：

| 场景 | 策略 | payload B | E2b B | T2 | T3 | T4 | T5 | T6 | RAW | RUN |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12、photo/i420 | full | 852,964 | 852,964 | 264 | 27,827 | 63,888 | 4,277 | 0 | 2,048 | 0 |
| photo/nv12、photo/i420 | 2_4 | 934,280 | 934,280 | 264 | 0 | 91,715 | 0 | 0 | 6,325 | 0 |
| ui/nv12 | full | 286,052 | 286,052 | 576 | 1,989 | 1,723 | 2,061 | 201 | 8,544 | 83,210 |
| noise/nv12 | full | 1,671,168 | 1,671,168 | 0 | 0 | 0 | 0 | 0 | 98,304 | 0 |
| win_img28/i420、nv12 | full | 5,419,360 | 5,419,360 | 261,337 | 262,671 | 113,108 | 38,499 | 28,107 | 19,178 | 141,100 |
| photo/rgb24 | full | 1,839,064 | 1,839,064 | 0 | 1,856 | 167,604 | 23,788 | 288 | 3,072 | 0 |
| win_img28/i420、nv12 | 2_4 | 6,288,124 | 6,288,124 | 261,337 | 0 | 375,779 | 0 | 0 | 85,784 | 141,100 |

## 4. 测量方法

- 环境（WSL2 x86-64）：Intel Core i9-9900K @ 3.60 GHz，16 逻辑核，Linux
  6.18.58.1-microsoft-standard-WSL2，GCC/G++ 16.2.1；TSC 标定 3.59996 GHz；
  perf_event_open 的 cycles/instructions/branch-instructions/branch-misses 可用且未 multiplex
  （`perf_available=true`）。主构建：`g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra
  -Wno-unused-parameter`（**SSE2 基线，无 -march/-mssse3/-mavx2**），默认
  `QNT_SIMD_DISPATCH=1`。构建目录 `bin/qoi-next-research/build-tiers/`。
- 绑核：`taskset -c 1` + 程序内 `sched_setaffinity`（CPU1；hotpath 用 CPU2，已避让）。
  每次运行/每个场景记录 `/proc/loadavg`（JSON 的 `loadavg_before/after_decode/encode`）。
  主运行 loadavg 0.88→0.94（start→end，7 场景）；25 样本 photo repeat 0.59→0.65；
  51 样本稳定性运行 0.32→0.42；dispatch 消融运行 12 样本时 0.99–1.34。
- 计时：每场景先 warmup 3（消融为 2），再采 25（消融/稳定性分别 12/51）次单次调用；
  每个样本按 `(sample_index + op_index) % n` 轮转顺序测所有算子；计时区间只含被测调用
  （`CLOCK_MONOTONIC_RAW` 与 `__rdtscp` 前后夹住，perf 由 ioctl 启停，不含校验）。
  取 ns 中位数算 MP/s；TSC cycles/B、HW cycles/B、instr/B、branch-miss/B 均按**原始帧
  输入字节**归一（与 fastpath/bench 一致）：420 1024²=1,572,864 B、420 4K=13,824,000 B、
  RGB24 1024²=3,145,728 B。bpp 按 `8×码流字节/像素` 且**含 32 B 头**。
- 校验：解码每个样本后 `memcmp` 原帧；编码每个样本后与预编码的期望码流逐字节比较
  且预编码流已用解码器往返验证。预编码阶段也核对三种字典流的 SIMD 往返与 baseline-payload
  与 prototype 一致。
- 样本：`photo/ui/noise` 1024² 来自 `benchmark/bench_image.cpp`（RGB）与
  `benchmark/qoypp_bench_image.cpp`（YUV 的 I420/NV12）；真实图来自
  `bin/qoi-next-research/data/real/win_img28_*.raw`（3840×2400）。与 fastpath bench 同一来源。
- 主测量命令见 `9`；数据在 `results/`：`bench_tiers.json/.csv` + `SUMMARY.md`、
  `bench_tiers_photo_repeat.json`、`bench_tiers_photo_long51.json`、4 个
  `ablation_dispatch*.json`、`e2b_crosscheck.json`。

**噪声提醒**：这是 WSL2 虚拟化共享宿主，单次运行的 MP/s 波动明显：例如 `memcpy` 的
p95/median 最高 2.55；`tier-simd-none` 的 25/25/51 三次运行在 1.63–2.02 G 间跳动
（±20%）。同一份二进制中 fastpath-none 为 2.91–3.46 G，低于 fastpath REPORT 的
3.55–3.66 G；instr/B 与 branch-miss/B 在各次运行间稳定（如 4.05/3.99、0.0083/0.0085），
因此**相对同次 fastpath 基线的比例与 instr/B、branch-miss 更适合做结论依据**。

## 5. 结果

### 5.1 码率与档位分布（主运行，bpp 含 32 B 头；`results/bench_tiers.json`）

| 场景 | 流（策略/字典） | 字节 | bpp | RUN | INDEX | T2 | T3 | T4 | T5 | T6 | RAW |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| photo/nv12 | full none/direct/FIFO | 852,996 | **6.5078** | 0 | 0 | 264 | 27,827 | 63,888 | 4,277 | 0 | 2,048 |
| photo/nv12 | 2_4 none | 934,312 | 7.1282 | 0 | 0 | 264 | 0 | 91,715 | 0 | 0 | 6,325 |
| photo/nv12 | proto none | 934,312 | 7.1282 | 0 | 0 | 264 | 0 | 91,715 | 0 | 0 | 6,325 |
| photo/i420 | full none/direct/FIFO | 852,996 | **6.5078** | 0 | 0 | 264 | 27,827 | 63,888 | 4,277 | 0 | 2,048 |
| photo/i420 | 2_4 none；proto none | 934,312 | 7.1282 | 0 | 0 | 264 | 0 | 91,715 | 0 | 0 | 6,325 |
| photo/rgb24 | full none | 1,839,096 | 14.0312 | 0 | 0 | 0 | 1,856 | 167,604 | 23,788 | 288 | 3,072 |
| photo/rgb24 | 2_4 none；proto none | 1,986,688 | 15.1572 | 0 | 0 | 0 | 0 | 169,460 | 0 | 0 | 27,148 |
| ui/nv12 | full none | 286,084 | 2.1826 | 83,210 | 0 | 576 | 1,989 | 1,723 | 2,061 | 201 | 8,544 |
| ui/nv12 | full direct | 124,510 | 0.9499 | 83,210 | 13,150 | 1 | 244 | 147 | 215 | 3 | 1,334 |
| ui/nv12 | full FIFO | 98,786 | 0.7537 | 83,210 | 15,055 | 1 | 5 | 5 | 10 | 3 | 15 |
| ui/nv12 | 2_4 none | 303,232 | 2.3135 | 83,210 | 0 | 576 | 0 | 3,712 | 0 | 0 | 10,806 |
| ui/nv12 | 2_4 FIFO（=proto FIFO） | 98,868 | 0.7543 | 83,210 | 15,055 | 1 | 0 | 10 | 0 | 0 | 28 |
| noise/nv12 | full none | 1,671,200 | 12.7502 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 98,304 |
| real win_img28/i420 | full none | 5,419,392 | 4.7043 | 141,100 | 0 | 261,337 | 262,671 | 113,108 | 38,499 | 28,107 | 19,178 |
| real win_img28/i420 | full direct | 5,356,394 | 4.6496 | 141,100 | 14,732 | 247,988 | 261,440 | 113,081 | 38,499 | 28,107 | 19,053 |
| real win_img28/i420 | full FIFO | 5,349,482 | 4.6436 | 141,100 | 16,437 | 246,352 | 261,368 | 113,079 | 38,499 | 28,107 | 19,058 |
| real win_img28/i420 | 2_4 none（=proto none） | 6,288,156 | 5.4585 | 141,100 | 0 | 261,337 | 0 | 375,779 | 0 | 0 | 85,784 |
| real win_img28/nv12 | full none/direct/FIFO；2_4 none | 与 i420 相同 | 与 i420 相同 | — | — | — | — | — | — | — | — |

要点：
- **生成 photo 420：full 比 2_4 少 81,316 B（−0.620 bpp，−8.70%）**，全部来自 T3
  （把 27,827 块从 9 B 降到 7 B，省 55,654 B）与 T5（4,277 块从 17 B 降到 11 B，省
  25,662 B）；T6 为 0。E2b 的 6.508 预测由真实码流复现（含头 6.5078）。
- **UI**：full 相对 2_4 的 none 降 0.131 bpp（286,084 vs 303,232）；direct 降 0.014
  （0.9499 vs 0.9636）；FIFO 只降 0.0006（0.7537 vs 0.7543，绝大多数块是 RUN/INDEX，
  tier 命中极少）。**FIFO 仍是对 UI 最有利的字典规则**（0.754 bpp vs none 2.183）。
- **真实图**：420 的 full none 4.7043 比 baseline 5.4585 降 0.754 bpp（与 E2b 一致）；
  FIFO 再降 0.061（4.6436）。真实图 420 出现大量 T2/T3/T5/T6（T6 3.25%），与生成
  photo（T6=0）不同。
- noise 全 RAW、各策略同码率；RGB24 的 full 也比 2_4 降 1.126 bpp（14.0312 vs 15.1572）。
- NV12 与 I420 的码流字节/档位计数逐项相同（逻辑样本相同，仅 UV 交错与写回路径不同）。

### 5.2 photo 1024² 解码主表（CPU1，-O2 SSE2；25 样本主运行 / 25 样本 repeat / 51 样本 long）

MP/s 为各自运行的中位数；TSC cyc/B 为 TSC 周期/输入字节；instr/B、branch-miss/B 用主运行。
“运行 1”= 7 场景主运行（loadavg 0.88→0.94）；“运行 2”= photo 25 样本 repeat（0.59→0.65）；
“运行 3”= photo 51 样本（0.32→0.42）。

| 场景 | 字典 | 实现 | 运行1 MP/s | 运行2 MP/s | 运行3 MP/s | 均值 | TSC cyc/B (1/2/3) | instr/B | br-miss/B |
|---|---|---|---:|---:|---:|---:|---|---:|---:|
| photo/nv12 | none | **tier-simd-none**（6.508 bpp） | 1629.5 | 1951.6 | 1840.9 | **1807** | 1.470 / 1.229 / 1.303 | 4.05 | 0.0083 |
| photo/nv12 | none | tier-base-simd-none（2_4，7.128 bpp） | 2486.0 | 2219.2 | 2256.0 | 2320 | 0.965 / 1.081 / 1.063 | 2.97 | 0.0040 |
| photo/nv12 | none | fast-simd-none（fastpath 基线，7.128） | 3249.4 | 2957.1 | 2907.9 | 3038 | 0.738 / 0.810 / 0.825 | 2.49 | 0.0039 |
| photo/nv12 | FIFO | **tier-simd-fifo**（6.508） | 1784.5 | 1808.5 | 1775.7 | **1790** | 1.343 / 1.326 / 1.351 | 4.63 | 0.0077 |
| photo/nv12 | FIFO | fast-simd-fifo（7.128） | 2487.7 | 2557.5 | 2571.3 | 2539 | 0.965 / 0.937 / 0.933 | 3.03 | 0.0039 |
| photo/nv12 | direct | **tier-simd-direct**（6.508） | 674.5 | 697.1 | 701.0 | 691 | 3.553 / 3.440 / 3.421 | 10.98 | 0.0076 |
| photo/nv12 | direct | fast-simd-direct（7.128） | 897.3 | — | 849.7 | — | 2.670 / — / 2.823 | 7.09 | 0.0038 |
| photo/i420 | none | **tier-simd-none**（6.508） | 2016.1 | 1803.5 | 1962.9 | **1928** | 1.189 / 1.330 / 1.222 | 3.99 | 0.0085 |
| photo/i420 | none | tier-base-simd-none（2_4，7.128） | 2628.7 | 2426.1 | 2559.4 | 2538 | 0.913 / 0.989 / 0.937 | 2.92 | 0.0038 |
| photo/i420 | none | fast-simd-none（7.128） | 3458.4 | 3139.4 | 3129.1 | 3242 | 0.694 / 0.764 / 0.767 | 2.44 | 0.0039 |
| photo/i420 | FIFO | **tier-simd-fifo**（6.508） | 1789.4 | 1635.6 | 1721.0 | **1715** | 1.341 / 1.467 / 1.394 | 4.58 | 0.0081 |
| photo/i420 | FIFO | fast-simd-fifo（7.128） | 2918.4 | 2601.9 | 2637.9 | 2719 | 0.822 / 0.920 / 0.909 | 2.98 | 0.0038 |
| photo/i420 | direct | **tier-simd-direct**（6.508） | 734.3 | 655.2 | 709.6 | 700 | 3.264 / 3.662 / 3.381 | 10.90 | 0.0076 |
| photo/i420 | direct | fast-simd-direct（7.128） | 1032.1 | — | 867.5 | — | 2.325 / — / 2.766 | 7.05 | 0.0038 |

同次参照：`memcpy` 在三次运行中为 NV12 17924/17894/17022 MP/s、I420 16157/16967/17564；
fastpath 基线（`fast-simd-*`）与 fastpath REPORT 的 3547/2852/1035（NV12 none/FIFO/direct）
同量级但本次机器更慢（主运行 3249/2488/897）。`tier-simd-none` 相对同次
`fast-simd-none`：NV12 50.2%/66.0%/63.3%，I420 58.3%/57.5%/62.7%——**约 0.50–0.66×**。
`tier-simd-fifo` 相对同次 fastpath-fifo：NV12 71.7%/70.7%/69.1%，I420 61.3%/62.9%/65.2%。

**结论行**：全档位 none 的三次运行均值 1.81 G（NV12）/1.93 G（I420），FIFO 1.79/1.72 G；
只有 I420 主运行 2016.1 一个中位数越过 2,000；**没有稳健进入 2–4 G**，属于“2 G 下沿附近”。

### 5.3 SIMD 调度消融（photo/nv12，12 样本，warmup 2，仅作趋势）

每次运行各自带同进程 fastpath 基线，因此给归一化比值；各运行 loadavg 0.99–1.34，且
12 样本噪声大，不能据此比较 1% 级差异。

| dispatch | 布局 | tier-simd-none MP/s | /同次 fast-none | tier-simd-fifo | tier-base-simd-none | 同次 fast-none | 同次 fast-fifo |
|---|---|---:|---:|---:|---:|---:|---:|
| 0 | DIFF4 内联，其他全部 noinline | 1545.1 | 0.53 | 1206.6 | 2594.2 | 2901.4 | 1839.9 |
| **1（默认）** | DIFF4+DIFF3 内联，其他 noinline | **2037.9** | 0.62 | 1918.0 | 2623.4 | 3290.2 | 2663.1 |
| 2 | 五档全内联（初版） | 1822.8 | 0.56 | 1731.6 | 2360.1 | 3262.5 | 2749.6 |
| 3 | 五档全内联 + 共享尾部 | 1973.6 | 0.63 | 1733.5 | 2516.4 | 3112.4 | 2663.7 |

解读：所有档位都内联（2）函数巨大（反汇编约 11k 指令/实例，出现大量栈溢出与寄存器
压力），反而比“只内联 DIFF4+DIFF3”（1）与“共享尾部”（3）慢；只内联 DIFF4（0）把 28% 的
T3 块送去 noinline 调用，也慢。1 与 3 归一化后接近（0.62 vs 0.63），默认取绝对 MP/s
最高且控制流更直接的 1。**调度/代码生成本身的成本与档位分布强相关**：photo 的
T3+T4 占 93.3%，把它们都放热路径才接近 fastpath 的结构。

### 5.4 其他场景（主运行 25 样本；bpp 含头）

| 场景 | 实现 | bpp | MP/s | TSC cyc/B | instr/B | br-miss/B |
|---|---|---:|---:|---:|---:|---:|
| ui/nv12 | fast-simd-none | 2.3135 | 2060.9 | 1.163 | 3.99 | 0.0009 |
| ui/nv12 | **tier-simd-none** | 2.1826 | 1084.4 | 2.211 | 7.36 | 0.0010 |
| ui/nv12 | tier-scalar-none | 2.1826 | 1584.4 | 1.511 | 4.43 | 0.0019 |
| ui/nv12 | tier-swar-none | 2.1826 | 1609.5 | 1.489 | 4.63 | 0.0019 |
| ui/nv12 | fast-simd-fifo | 0.7543 | 2137.3 | 1.122 | 3.88 | 0.0010 |
| ui/nv12 | **tier-simd-fifo** | 0.7537 | 1155.7 | 2.075 | 7.36 | 0.0010 |
| ui/nv12 | **tier-scalar-fifo** | 0.7537 | **2474.8** | 0.969 | 3.15 | 0.0010 |
| ui/nv12 | **tier-swar-fifo** | 0.7537 | **2448.8** | 0.980 | 3.09 | 0.0010 |
| ui/nv12 | fast-simd-direct；tier-simd-direct | 0.9636；0.9499 | 2129.5；1033.5 | 1.126；2.320 | 4.21；7.76 | 0.0009；0.0012 |
| noise/nv12 | fast-simd-none；tier-simd-none | 12.7502 | 1629.5；975.9 | 1.471；2.456 | 3.99；7.76 | 0.0004 |
| noise/nv12 | tier-scalar-none | 12.7502 | **2181.4** | 1.100 | 3.64 | 0.0004 |
| real win_img28/nv12 | fast-simd-none | 5.4585 | 1031.3 | 2.327 | 7.26 | 0.0207 |
| real win_img28/nv12 | **tier-simd-none** | 4.7043 | 962.9 | 2.492 | 7.05 | 0.0279 |
| real win_img28/nv12 | tier-base-simd-none（2_4） | 5.4585 | 1186.4 | 2.022 | 5.79 | 0.0192 |
| real win_img28/nv12 | fast-simd-fifo；tier-simd-fifo | 5.3955；4.6436 | 931.3；864.7 | 2.576；2.775 | 7.47；7.55 | 0.0214；0.0294 |
| real win_img28/nv12 | fast-simd-direct；tier-simd-direct | 5.4016；4.6496 | 606.3；534.0 | 3.958；4.494 | 10.69；12.91 | 0.0206；0.0309 |
| real win_img28/i420 | fast-simd-none；**tier-simd-none** | 5.4585；4.7043 | 889.7；904.1 | 2.697；2.654 | 7.13；6.96 | 0.0203；0.0279 |
| real win_img28/i420 | tier-base-simd-none（2_4） | 5.4585 | 1060.7 | 2.262 | 5.70 | 0.0191 |
| photo/rgb24 | fast-simd-none；**tier-simd-none** | 15.1572；14.0312 | 602.2；502.8 | 1.991；2.386 | 6.83；7.93 | 0.0107；0.0119 |
| photo/rgb24 | tier-base-simd-none（2_4） | 15.1572 | 544.4 | 2.202 | 7.44 | 0.0100 |

观察：
- **UI（RUN 占 84.65%）**：tier SIMD 只有 1.08–1.16 G，远慢于 fastpath 的 2.06–2.14 G；
  tier scalar/SWAR 的 FIFO 路径 2.45–2.47 G，越过 2 G 下沿且快于同场景 fastpath SIMD FIFO
  的 2.14 G。原因：SIMD 调度把 RUN/INDEX/RAW 放进 noinline `decode_non4_simd`（UI 的 RUN
  也走该调用），而标量路径把 RUN/RAW 保留在同一函数且无向量状态/寄存器压力。**对屏幕
  内容，当前 SIMD 布局不是好选择**；hotpath 工作流另做非 DIFF4 热路径优化。
- **noise（100% RAW）**：多档位无收益；SIMD 0.98 G，标量 2.18 G，说明 RAW 主导时
  SIMD 分支/冷调用是负收益（fastpath 基线同样有此现象：SIMD 1.63 G < scalar 2.36 G）。
- **真实 win_img28**：T2/T3/T5/T6 分布宽、tag 变化大，branch-miss/B 0.028–0.031（约
  photo 的 3.4 倍），SIMD 0.81–0.96 G，仍远低于 2 G；全档位相对 2_4 略降速但 420
  bpp 从 5.4585 降到 4.7043（−13.8%）。NV12 与 I420 趋势一致（I420 略快/相近）。
- **RGB24**：full 0.50 G，仍远低于 2 G；全档位比 2_4 降约 8%，主要受每像素
  3 个块与 SSE2 标量交错写回限制（SSSE3/AVX2 未在本次 tiers 构建测试）。

### 5.5 编码结果（主运行；全档位 full 与 2_4 对照）

| 场景 | 实现 | bpp | 编码 MP/s | TSC cyc/B | instr/B |
|---|---|---:|---:|---:|---:|
| photo/nv12 | **tier-enc-none** | 6.5078 | **1435.2** | 1.671 | 5.24 |
| photo/nv12 | tier-enc-direct | 6.5078 | 643.8 | 3.727 | 13.34 |
| photo/nv12 | tier-enc-fifo | 6.5078 | 172.5 | 13.910 | 42.46 |
| photo/nv12 | tier-enc-base-none（2_4） | 7.1282 | 2512.8 | 0.954 | 2.65 |
| photo/i420 | tier-enc-none / direct / fifo | 6.5078 | 1517.7 / 616.5 / 175.4 | 1.581 / 3.891 / 13.678 | 5.18 / 13.31 / 42.32 |
| photo/i420 | tier-enc-base-none（2_4） | 7.1282 | 2694.2 | 0.891 | 2.51 |
| photo/rgb24 | tier-enc-none / direct / fifo | 14.0312 | 408.8 / 235.2 / 102.9 | 2.935 / 5.099 / 11.664 | 9.36 / 17.48 / 46.75 |
| ui/nv12 | tier-enc-none / direct / fifo | 2.1826 / 0.9499 / 0.7537 | 4874.8 / 3589.8 / 2741.4 | 0.492 / 0.668 / 0.874 | 1.69 / 2.31 / 2.51 |
| noise/nv12 | tier-enc-none / direct / fifo | 12.7502 | 2064.5 / 623.3 / 162.2 | 1.161 / 3.848 / 14.789 | 3.72 / 11.84 / 40.97 |
| real win_img28/nv12 | tier-enc-none / direct / fifo | 4.7043 / 4.6496 / 4.6436 | 693.5 / 453.4 / 165.8 | 3.460 / 5.293 / 14.475 | 8.40 / 14.98 / 39.03 |
| real win_img28/nv12 | tier-enc-base-none（2_4） | 5.4585 | 904.7 | 2.652 | 5.49 |

编码器结论：full 档位编码为 1.44–1.52 G（photo 420 none），比 2_4 的 2.51–2.69 G 慢
约 43–45%，主要是 T3 的 16 样本打包与 5 档判定；direct 的 FNV 每块 16 次串行乘仍是
大头（644 vs 1435），FIFO 的 64 槽线性查找很慢（172）。编码不是本轮主要目标，这里只
提供可复跑的数字与对比，未做打包指令级优化。fastpath REPORT 的 photo/nv12
`fast-enc-none` 3022.7 / `fast-enc-direct` 943.7 是更早、更快机器的基线（本次同机
fastpath 基线约慢 10–20%）：同实现 2_4 的 2512.8 与之接近，full 多档位明显更慢。

## 6. 瓶颈分析

1. **多档位标签使每块分支不可预测**：photo/nv12 的 98,304 个满块里 T4 65.0%、T3 28.3%，
   tag 在相邻块间随图像纹理变化。branch-miss/B：tier full 0.0083–0.0085，2_4 0.0038–0.0040，
   fastpath 0.0039。多出的约 0.0044 miss/B ≈ 每帧约 6,900 次额外误预测；按每次 ~15 cycle
   估算约 0.066 TSC cyc/B，占 full-vs-base TSC 差（1.30 vs 1.00 cyc/B，约 0.30）的
   约 1/5——**是显著因素，但不是主要部分**。
2. **更大的热循环代码 / 寄存器压力**：dispatch=2 的五档全内联使单个 `decode_420_impl`
   函数膨胀到约 11k 条指令（含各调用点的 5 档展开与大量栈溢出），比 fastpath 的精简循环
   显著多出 `mov`/`movdqa` 栈存取；即便只跑 2_4 码流，该函数的 instr/B 2.92–2.97
   也高于 fastpath 的 2.44–2.49（+0.48 instr/B ≈ 每块 +7.7 条）。dispatch=1/3 缩小了
   热循环但 full 的 instr/B 仍 3.99–4.05（比 fastpath +1.56）。**这部分是当前实现距
   2–4 G 的主要缺口**：要进入 2–4 G，需要把满档位/非 4 bit 的额外指令与调度压到
   约 fastpath+0.5 instr/B 以内。
3. **非 4 bit 展开本身的成本**：T3（28.3%）用 pmulhuw + 打包约比 T4 多 ~10 条指令/块，
   T5（4.35%）用 8 次 LUT 查表，T6 在 photo 为 0 块（真实图 3.25%）。按块权重估算展开
   指令约 +4 条/块（+0.25 instr/B）；但实测 full-vs-base +1.08 instr/B（+17 条/块），
   所以**“更多分支 + 更大的内联体/溢出”比“解包指令”更贵**。
4. **字典**：photo 上 direct 仍被每块 16 次 FNV 乘拖到 674–734 MP/s（full）与
   ~0.80–0.90 G（fastpath）；FIFO 的额外 16 B 写回/有效位写使 full 由 none 1.81 G
   降至 1.79 G（均值意义接近），但 UI/真实图 FIFO 的 INDEX 命中降低 bpp 并减少冷路径
   块数（ui fifo 0.754 bpp，real 4.644）。**若定稿要 2–4 G，direct+FNV 不可行**，FIFO 或
   none 才有机会。
5. **内容类型决定上限**：photo 的 T3+T4=93.3%，热路径命中；真实图/RGB24/UI/noise 的标签
   更分散（真实图 RAW/T2/T3/RUN 混合，branch-miss 0.028–0.031），当前 SIMD 的
   “DIFF4+DIFF3 内联、其余冷处理”只能覆盖 photo；UI/noise 甚至标量/SWAR 更快。
   因此 2–4 G 即使对 photo 也只是边缘，不能外推到真实图/UI/RGB24。
6. **ISA**：本轮只测 SSE2 -O2 主构建；fastpath 的 SSSE3/AVX2 对基线 420 的 none 有
   ~10–12% 提升。本次 tiers 未测 -mssse3/-mavx2（时间预算内不必），但若要
   把 1.8–2.0 G 推进 2–4 G，最直接的下一步是：SSSE3 pshufb 做查表/左值广播、减少
   档位调度寄存器压力、把 RAW/RUN/INDEX 做成热路径（hotpath 工作流已有基线结论）。

## 7. 对研究目标与设计的判断

- **码率**：同一真实实现复现了 E2b 的 6.508 bpp（含头 6.5078）目标，生成 photo 420
  落入 6–7；真实 win_img28 420 由 5.4585 降到 4.7043，UI/RGB24 也降。**多档位是真实
  可获得的 bpp 收益，不是统计模型的假设。**
- **速度**：同一实现（full 档位 + SSE2，none/FIFO）在生成 photo 上约 1.6–2.0 G MP/s，
  没有稳定跨过 2 G；同时达成的“6–7 bpp 且 2–4 G”在本机/本实现下**只能说是边缘可达、
  尚未稳健成立**。若必须写严格的达标结论，应写：**bpp 达标，吞吐未稳定达标**。
- **多档位的代价**：相对同实现 {2,4}，开启 {3,5,6} 速度损失 ~20–25%（photo none：
  2.32/2.54 G → 1.81/1.93 G），branch miss 翻倍，instr/B +1.05；因此不能把 E2b 的
  bpp 收益与 fastpath 的速度数字直接拼成“同一配置达标”。若下一版只保留 T3/T4 + RAW
  （去掉 T5/T6）对 photo 码率仍为 6.508（T5 的 0.196 bpp 收益来自 4,277 块；删去会
  回到 T5 块用 RAW，bpp 约 6.70，仍在 6–7），可少两个档位分支与 lookup，可能是
  吞吐/码率的折中——本次未实测该组合。
- **建议**：(a) 若要继续追 2–4 G，优先做“按首标签/组特化”的分发、把 T3 做成无分支
  热路径与 RAW/RUN/INDEX 热路径，并测 SSSE3/AVX2；(b) UI/真实图不要依赖当前 SIMD
  调度，应按内容选择标量/SWAR 或字典策略；(c) 编码 FIFO 需改成有索引的查找，否则
  170 MP/s 的编码代价不适合定稿；(d) 实验码流的 bit10/tag0x06–0x08 仅用于本轮，
  定稿前需规范评审。

## 8. 局限

- 单机 WSL2 虚拟化（i9-9900K）共享宿主，MP/s 跨运行波动 ±20%，绝对值只作同机同次相对；
  TSC 与硬件 cycles 比值变化；没有 cpufreq/锁频。建议以 instr/B、branch-miss/B 与
  “相对同次 fastpath 基线”为准。主运行 memcpy p95/median 最高 2.55。
- 只测 SSE2 -O2 主构建与上述 4 种 dispatch 的 12 样本消融；未测 -mssse3/-mavx2 的
  tiers 构建（fastpath 的 ISA 结论不能直接外推）；AArch64/NEON 未测。
- 只实现固定布局 RGB24/I420/NV12、alpha=0、单 Slice、LEFT、无 rgb_transform/2D/
  long_match/tag_group；不是定稿格式实现，未测 alpha/其他色度布局/解码流式。
- 真实图只测 win_img28（i420/nv12）；真实 RGB24 解码未在测试套件加载（生成 RGB24 与
  小矩阵覆盖）；win_img0/win_img50 未测；生成图 UI/noise 只测 nv12，i420/rgb24 的
  UI/noise 在正确性套件中覆盖但没有性能数字。
- 编码器 FIFO 为线性 64 槽扫描；b=5/6 与 b=2 的打包未指令级优化；编码数字只作补充。
- SCALAR/SWAR 变体用通用位循环展开，未针对速度优化；它们的 UI 数字（scalar/SWAR fifo
  2.45–2.47 G）是在“SIMD 更慢”语境下的对照，不代表 SWAR 的上限。
- 错误路径覆盖了主要头/标签/截断/前缀/容量，但不是完整 fuzz；未逐一复刻 prototype
  错误码语义（只区分成功/失败类别）。实验码流与 prototype 码流互不接受（已测试）。

## 9. 复现

在 WSL 仓库根目录 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`：

```bash
# 构建（默认 -O2 SSE2 + QNT_SIMD_DISPATCH=1）并跑 9925 项正确性检查
bash research/qoi-next/tiers-fast/build.sh -O2 all
bin/qoi-next-research/build-tiers/tier_codec_test

# 正式 25 样本主表（CPU1）
taskset -c 1 bin/qoi-next-research/build-tiers/tier_bench --cpu 1 --samples 25 --warmup 3 \
  --scenarios photo/nv12,photo/i420,photo/rgb24,ui/nv12,noise/nv12,real/win_img28/nv12,real/win_img28/i420 \
  --out research/qoi-next/tiers-fast/results/bench_tiers.json
python3 research/qoi-next/tiers-fast/summarize.py research/qoi-next/tiers-fast/results/bench_tiers.json
python3 research/qoi-next/tiers-fast/crosscheck_e2b.py

# 稳定性重复（25 样本 repeat + 51 样本 long51）
taskset -c 1 bin/qoi-next-research/build-tiers/tier_bench --samples 25 --warmup 3 \
  --scenarios photo/nv12,photo/i420 --out research/qoi-next/tiers-fast/results/bench_tiers_photo_repeat.json
taskset -c 1 bin/qoi-next-research/build-tiers/tier_bench --samples 51 --warmup 3 \
  --scenarios photo/nv12,photo/i420 --out research/qoi-next/tiers-fast/results/bench_tiers_photo_long51.json
python3 research/qoi-next/tiers-fast/summarize.py research/qoi-next/tiers-fast/results/bench_tiers_photo_repeat.json
python3 research/qoi-next/tiers-fast/summarize.py research/qoi-next/tiers-fast/results/bench_tiers_photo_long51.json

# 一键（含 --all 会追加 repeat 与 long51）
bash research/qoi-next/tiers-fast/run_all.sh --all

# dispatch 消融（可选，12 样本 photo/nv12；单独构建目录位于 build-tiers/ 下）
for N in 0 1 2 3; do
  QNT_BUILD_DIR=$PWD/bin/qoi-next-research/build-tiers/var$N \
    bash research/qoi-next/tiers-fast/build.sh "-O2 -DQNT_SIMD_DISPATCH=$N" bench
  taskset -c 1 bin/qoi-next-research/build-tiers/var$N/tier_bench --samples 12 --warmup 2 \
    --scenarios photo/nv12 --out research/qoi-next/tiers-fast/results/ablation_dispatch_$N_photo_nv12.json
done
```

说明：`bench_tiers.json` 为本报告主表；`bench_tiers_photo_repeat.json`、
`bench_tiers_photo_long51.json` 为 photo 稳定性运行（对应 CSV/MD 由 `summarize.py` 生成）；
`ablation_dispatch{0,1,2,3}_*` 为 12 样本消融；`e2b_crosscheck.json` 为 E2b 核对结果。
构建产物全部在 `bin/qoi-next-research/build-tiers/`（不入库）；临时分析脚本已清理。

## 10. 文件清单

- `qn_tier_decode.hpp`：实验档位码流解码器（scalar/SWAR/SSE2 三解包，4 种 SIMD 调度布局）。
- `qn_tier_encode.hpp`：实验档位编码器（none/direct/FIFO；full 与 2_4 两种策略）。
- `tier_codec_test.cpp`：9925 项验证（矩阵、档位边界、最小档位、E2b 计数、prototype 互操作、错误路径、内核单测）。
- `tier_bench.cpp`：CPU 绑定、TSC/perf、逐样本校验、JSON 输出（场景/流/标签/算子）。
- `build.sh`、`run_all.sh`、`summarize.py`、`crosscheck_e2b.py`。
- `results/bench_tiers.json`、`results/bench_tiers.csv`、`results/SUMMARY.md`（主运行 7 场景，25 样本）。
- `results/bench_tiers_photo_repeat.json/.csv/.md`（25 样本）、`results/bench_tiers_photo_long51.json/.csv/.md`（51 样本）。
- `results/ablation_dispatch{0,1,2,3}_*.json`（12 样本调度消融）、`results/e2b_crosscheck.json`。
- `REPORT.md`（本文件）、`progress.md`（过程记录）。
