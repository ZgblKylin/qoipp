# QOI Next 第五轮：任意宽高与奇尺寸 420 SIMD 快路径（geometry）

任务：共享任务 task-23。工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。本轮只写入 `research/qoi-next/geometry/` 与 `bin/qoi-next-research/build-geometry/`；未 git add/commit/stage，未修改其他目录。

输入依据：[docs/qoi-next-validation-4.md](../../../docs/qoi-next-validation-4.md)、[lean-hot/REPORT.md](../lean-hot/REPORT.md)、[corpus-bench/REPORT.md](../corpus-bench/REPORT.md) 与 lean-hot/lean-tiers 编解码器。第四轮遗留：lean-hot 的 420 SIMD 快路径仅 `W%32==0 && H偶`，6 个奇宽/奇高语料项整帧走通用标量路径，慢 2–4×，4K P95 14–30ms。

## 0. 结论摘要

- **已把 420 SIMD 快路径扩展到任意 W/H、奇数高度、任意短尾和末单行**。内部 32 列完整组复用原六块内联解码；末条带（`W%32!=0`）由新的 tail-group 解码器处理 Y/U/V 短尾；奇数 H 的末单行由新的四块单行组处理。原 `W%32==0 && H偶` 快速路径原样保留；RGB24、编码器、头部和格式均未改动。
- **正确性默认构建：645,627 checks / 0 failures**（2m13.6s，CPU2）。覆盖 25 尺寸 × 5 图案 × 3 布局 × `{2,4}`/`{2,4,5}`；主套件 750 流、4,320 次有效解码、130,717 个截断前缀（392,151 次解码）、1,133 个禁用/未知 tag 变异、399 个启用 tag 替换、3,360 条穷举小几何流（20,160 次解码）。几何编码器与未修改 lean-hot 编码器逐字节相同；几何 SIMD 与标量、未修改 lean-hot、未修改 lean-tiers 解码结果/状态逐字节逐项一致；独立 tag/tail 扫描与尾块公式一致。
- **性能（CPU2，25 样本 × 3 轮，I420/NV12，loadavg 3.92–5.15 共享宿主高负载）**：6 个奇尺寸语料项 × 2 布局 × 2 策略 = 24 组，加速 **2.54×–5.63×（中位 4.54×）**，且 **24/24 组三轮全部提速**。before **0.264–1.467 G MP/s** → after **1.343–3.847 G**；P95（逐轮 25 样本 P95 的三轮中位）**0.75–33.78 ms → 0.25–7.15 ms**（比值中位 0.238）。`instr/B` 4.51–19.38 → **1.26–3.14**（比值中位 0.181）；`branches/B` 0.79–2.84 → **0.23–0.29**（比值中位 0.123）；`branch misses/B` 0.0074–0.0207 → 0.0072–0.0189（比值中位 0.896）。
- **贴近偶数快路径**：odd after / 同内容裁切偶数对照 after = **0.912–1.160（中位 1.017）**，全部 ≥0.91；分组范围：`ribbon_oddh` 1.01–1.08、`ribbon_oddw` 0.95–1.12、`paper_oddw` 0.91–1.08、`silk` 0.92–1.16、`shot` 1.01–1.14（按布局/策略逐项，见 §4.1 表）。像素加权：odd after 1.79–2.13 G，weighted speedup **4.28–4.57×**；未改动偶数语料对照 5 项 ×2 布局×2 策略加权加速 **1.00–1.03×**（无回退，旧路径保持）。
- **RGB24 不受影响**：独立 1 轮 25 样本测量中 `instr/B`、`branches/B` before/after 完全相同（同代码路径），速度比 0.84–1.10 为测量噪声；加权 odd 1.01×/0.98×，P95 范围 1.48–31.77 ms → 1.65–31.83 ms。RGB24 仍约 0.36–0.66 G，不是本轮优化对象。
- **剩余差距**：891×800 `real_shot_game_character` 加速最小（2.54–3.01×，after 2.08–3.85 G；小图耗时 0.25–0.33 ms，噪声大，早期单轮 after/ctrl 0.72–0.83，三轮中位 1.01–1.14）；4 组 odd 的 after/ctrl 为 0.91–0.95（paper_oddw nv12、ribbon_oddw nv12 2_4_5、silk_dark nv12 2_4_5），仍有 ≤9% 差距。4K 绝对吞吐仍多在 1.6–2.8 G（4K 的 2_4_5 约 1.65–2.26 G；odd 整体 after 1.34–3.85 G），低于“2–4 G”的愿望档；偶数 4K 对照同样 1.6–2.6 G，剩余瓶颈是 4K 工作集/分支等既有问题，而非奇尺寸退化。6400×4000 偶数对照 1.62–1.90 G（旧路径不变）。

## 1. 实现设计

### 1.1 几何分解

420 扫描顺序保持规范不变：按 `gy = 0..ceil(H/2)-1` 的行对，`gx = 0..ceil(W/32)-1`；每个组内顺序为 `row0 block0, row0 block1, [row1 block0, row1 block1], U, V`；满 16 样本块带 tag，短尾块不带 tag 直接存原始样本；各平面/行的 left 预测在行首清零；色度平面宽 `cw=ceil(W/2)`、高 `ch=ceil(H/2)`。

设 `full_gx = W/32`（向下取整）、`groups_x = ceil(W/32)`、`pair_rows = H/2`：

| 几何类 | 例子 | 处理 |
|---|---|---|
| `W%32==0 && H偶` | 3840×2400、6400×4000、3840×2400 对照 | **保留原快速循环**，内部六块组 + 102 B 组级 guard，与原 lean-hot 代码相同 |
| `W%32==0 && H奇` | 3840×2401（ribbon_oddh） | 前 `pair_rows` 个行对走原六块组（每组 102 B guard）；最后单行走新四块单行组（68 B guard）；无短尾 |
| `W%32!=0 && H偶` | 3839×2400、3841×2400、2736×1538、3838×2400 | 前 `full_gx` 个组每行对走六块 SIMD；最后一组 `gx=full_gx` 走 tail-group（Y 尾/色度尾；若 `r=31` 则 U/V 仍满块） |
| `W%32!=0 && H奇` | 891×800、2736×1539 | 行对同上一行；末单行先 `full_gx` 个四块单行组，再单行 tail-group（Y0 与 U/V 尾） |
| 极小宽/高 | 1×1、1×2、7×5、17×2 等 | 全部落入 tail-group / 单行逻辑；`full_gx=0` 时没有内部组 |

总输出布局不变：Y 平面 `W*H`，色度平面 `cw*ch`；I420 = `Y|U|V` 平面，NV12 = `Y|UV 交错`。NV12 的满块 U/V 仍先解码到 16 B 栈缓冲再 `unpacklo/hi` 交错写回；短尾 U/V 写到栈上后按 `2*lc` 精确交错写回。I420 满块直接写平面，短尾按 `lc` 字节 `memcpy`。

### 1.2 新增代码与 guard 条件

- `decode_group_row0_simd<NV12,MASK,GUARANTEED>`：末单行四块（row0 两块 Y + U/V），最多 `4×17=68` 字节载荷；`GUARANTEED=true` 时调用方已确认剩余 ≥68 B，否则逐块 checked。
- `tail_group_guard_bytes(W,cw,gx,lower)`：对一个尾组计算最坏消耗：`17×full_blocks + tail_bytes`（每个满块最多 tag+RAW=17 B；短尾精确为其原始长度；`lower` 时 Y 行计两行）。若组开始剩余 ≥ guard，则 `decode_tail_group_simd<...,true>` 中所有满块走无逐块边界检查的内联 `decode_block_simd`，短尾 `read_tail` 仍安全；否则 `GUARANTEED=false` 走逐块 checked 路径（不足 17 B 时落到原标量解码）。
- 实际尾组最坏 guard：3839×2400（r=31）每行对 4 个满块 + 2 个 15 B Y 尾，guard 98 B；3841×2400（r=1）每行对 0 个满块 + 4 个 1 B 尾，guard 4 B；2736×1539（r=16）每行对 2 个 Y 满块 + 2 个 8 B 色度尾，guard 50 B；891×800（r=27）每行对 2 个 Y 满块 + 2×11 B Y 尾 + 2×14 B 色度尾，guard 84 B。
- **安全论证**：无论短尾出现在满块前还是后，组开始剩余 ≥ `17×full_total + tail_total` 时，到任一满块之前已消耗至多 `17×full_before + tail_before`，故剩余 ≥ `17×(当前及之后满块数) + (尚未读短尾总长)` ≥17 B；到任一短尾之前剩余 ≥ 该短尾长度。因此 `GUARANTEED=true` 的所有 16 B `_mm_loadu_si128` 与 `read_tail` 都在 `[payload,end)` 内；否则 checked 路径对每个满块先验证 `<17` 回落标量、每个 `read_tail` 仍检查 `end-p`。
- 当 `end-p` 不足以完成下一块时，checked `decode_block_simd` 与标量路径返回相同的错误码；错误返回前不越界写。

### 1.3 严格单遍 / 无回读 / 无回填

- 解码只维护一个向前的 `p` 与 `end`，每个负载字节只读一次；不存在回退指针、两遍扫描或暂存后重放。
- 输出只在每个块被解码时写入一次；Y/U/V 的 left 预测状态保存在 `__m128i` 广播寄存器（短尾同步回标量 `left` 再广播），**不从 `dst` 回读任何字节**，也不依赖 `dst` 初值。测试中把 `dst` 全部预填 `0xC7`，有效解码后逐字节等于 raw，证明输出被完整覆盖且与初值无关；前后 guard 字节检查无越界写。
- 短尾块的原始样本从输入流直接拷贝到输出，不从输出回填；头 32 B 在编码第一个负载前一次写好，编码器未改，不写回头部。
- 解码器只使用 O(1) 栈缓冲（tail 组每块 16 B `buf`、NV12 的 `ub/vb[16]`），不分配与帧/组大小成比例的缓冲区，不缓存已写输出。

### 1.4 源码与构建

- [qn_geom_decode.hpp](qn_geom_decode.hpp)：lean-hot 解码器的命名空间改为 `qngeom` 的副本，新增单行/尾组辅助函数，在 `decode_420_impl` 中按几何选择路径；新增仅测试用的 `QN_GEOM_FORCE_GENERAL` 宏（默认 0，强制偶数几何也走通用路径，用来验证通用路径本身）。
- [qn_geom_encode.hpp](qn_geom_encode.hpp)：仅命名空间/头文件保护符改名，编码算法与 lean-hot/lean-tiers 完全相同；测试逐字节对照原版。
- [geometry_dispatch.hpp](geometry_dispatch.hpp)：仅测试/基准使用，直接调用 `detail::decode_*`/`encode_*` 模板，只实例化 `{2,4}`（`0x05`）与 `{2,4,5}`（`0x0D`）两个策略以缩短编译时间；公共头文件仍支持全部 5 个策略。
- [build.sh](build.sh) 在 `bin/qoi-next-research/build-geometry/ref/` 生成未修改的 `qnhot`（lean-hot）与 `qntiers`（lean-tiers）参考命名空间副本；[geometry_test.cpp](geometry_test.cpp)、[geometry_bench.cpp](geometry_bench.cpp)、[summarize.py](summarize.py)、[run_all.sh](run_all.sh) 均见下文。

## 2. 正确性验证

### 2.1 默认构建主结果

命令：`taskset -c 2 bin/qoi-next-research/build-geometry/geometry_test --out research/qoi-next/geometry/results/test_summary.json`（见 `results/test.log`、[test_summary.json](results/test_summary.json)）。

**645,627 checks / 0 failures**；运行 2m13.6s（共享 host loadavg ~4.5–6）。覆盖数据：

| 项目 | 数量 | 说明 |
|---|---:|---|
| 主尺寸 | 25 | 1×1、1×2、2×1、3×3、7×5、15×3、16×1、17×2、23×4、31×5、32×1、33×3、40×5、47×9、48×2、56×4、63×17、64×3、891×800、2736×1539、3839×2400、3840×2401、3841×2400、6400×4000、3840×2400 |
| 图案 | 5 | `flat`（全 RUN）、`smooth`（DIFF2/4/5+RAW 跳变）、`runs`（长 RUN + 跳变）、`mixed`（按块定向制造 RUN/T2/T4/T5/RAW）、`noise`（高熵 RAW/杂项） |
| 布局 | 3 | RGB24、I420、NV12 |
| 策略 | 2 | `{2,4}`、`{2,4,5}` |
| 主码流 | 750 | 25×5×3×2 |
| 主有效解码 | 4,320 | 每流几何 SIMD/标量、lean-hot 原版 SIMD/标量、lean-tiers 原版 SIMD；像素≤1M 另加 lean-tiers 标量（570 次）；共 4,320 |
| 截断前缀 | 130,717 | 码流 ≤2048 B 的穷举全部前缀；更大流按头部、首尾 tag、首尾 tail group、末行/行对起点、首尾短尾字节与流尾取样；392,151 次解码（几何 SIMD、几何标量、lean-hot 原版各一次） |
| 禁用/未知 tag 变异 | 1,133 | mixed 图案；首 tag、尾组首个满 tag、小图最后满 tag；每个变异对比几何 SIMD/标量/lean-hot，均拒绝且状态相同 |
| 启用 tag 替换 | 399 | mixed 图案首满块 tag 换成同策略另一个启用 tag；几何 SIMD/标量/lean-hot 状态相同；若仍 OK 则输出逐字节相同 |
| 小几何穷举 | 3,360 流 / 20,160 解码 | `W=1..96 × H=1..8`（I420/NV12）+ `W=1..48 × H=1..3`（RGB24），mixed 图案，两策略；均编码器/原版/几何 SIMD+标量/头/尾/容量检查 |
| 重编码确定性 | 540 | 码流 ≤65,536 B 时二次编码逐字节相同 |
| 原版编码器对照 | 750 + 540 | 全主码流对照 lean-hot 原版字节；≤4096 B 流另对照 lean-tiers 原版字节 |

25 尺寸中 3840×2401、3839×2400、3841×2400、2736×1539、891×800 正好覆盖语料全部 6 个奇宽/奇高项尺寸；6400×4000 为最大偶数项；3840×2400 为偶数对照。

### 2.2 有效解码与结构验证

- **几何 SIMD 与几何标量**：750/750 流状态 OK、输出逐字节等于 raw、`dst` 前后 64 B guard 未被改写；每流两者互比亦一致。
- **原版对照**：750/750 流与未修改 lean-hot（SIMD 与标量）逐字节/状态一致；750/750 与未修改 lean-tiers SIMD 一致；570/570 流另有 lean-tiers 标量逐字节一致（`tier_scalar_decodes`）。
- **独立 tag/tail 扫描**：750/750 流 `full_tags == expected_full_tags == header.total_tags`、载荷恰好在流末结束、tag 数等于头部；扫描得到的 tail 块数/样本数 750/750 与独立几何公式 `expected_tails` 一致。
- **mixed 图案标签覆盖**（汇总在 [test_summary.json](results/test_summary.json) 的 `mixed_tag_totals`）：`{2,4}` 每个布局下 RUN/T2/T4/RAW 各约 1.26M（420）或 2.53M（RGB24）块，T5=0；`{2,4,5}` 下五个标签均出现且各约 1.26M（420）/2.53M（RGB24）；短尾块 10,458/布局（420）与 16,992（RGB24）。覆盖率检查 0 failures。
- **容量/参数/头边界**（每流每项 750 次）：`dst_size=need-1` 两解码模式均 `DEC_ERR_CAPACITY` 且整个 `dst` 缓冲区不写；`src=null` 与 `dst=null` 均 `DEC_ERR_ARGUMENT`；31 B 前缀 `DEC_ERR_TRUNCATED`；末尾追加 1 B `DEC_ERR_TRAILING`（几何 SIMD/标量/lean-hot 一致）；`total_tags+1` 与 reserved 字节篡改 `DEC_ERR_CORRUPT`；`W+1`/`H+1` `DEC_ERR_DIMENSION`；错误策略 `DEC_ERR_FORMAT`；编码 `cap=bound-1` `DEC_ERR_CAPACITY` 且不写；编码空指针 `DEC_ERR_ARGUMENT`。所有对应 guard 检查通过。
- **截断**：130,717 个前缀全部非 OK；几何 SIMD 状态 == 几何标量状态 == lean-hot 原版状态（130,717/130,717），且失败调用前后 guard 未被改写。未在截断中调用 lean-tiers（有效流已与它交叉；lean-hot 是几何改动的直接原版）。
- **禁用/未知 tag**：1,133 个变异全部非 OK，几何 SIMD == 标量 == lean-hot，guard 不变。**启用 tag 替换**：399 个变异三实现状态相同，且若解码成功三者输出逐字节相同。

### 2.3 变体构建

三个构建变体都跑完整套件（25 尺寸×5 图案×3 布局×2 策略 + 穷举 + 截断），均 **645,627 checks / 0 failures**：

| 变体 | 构建 | 结果 | 说明 |
|---|---|---|---|
| 默认 | `-O2 -std=c++14 -DNDEBUG` | 645,627 / 0，2m13.6s（CPU2 独占） | 偶数走旧快路径；奇数走新通用路径；`simd_available=1, force_general=0` |
| 仅标量 | 同上 + `-DQN_LEAN_NO_SIMD` | 645,627 / 0，17:08:30–17:13:46Z（与 general 并行） | `simd_available=0`；所有解码只走未改标量路径，与几何向量路径交叉逻辑不参与；验证当前源在无 SSE2 构建下仍全通过 |
| 强制通用 | 同上 + `-DQN_GEOM_FORCE_GENERAL=1` | 645,627 / 0，17:08:32–17:12:28Z（与 scalar 并行） | `force_general=1, simd_available=1`；**所有 420 偶数几何也强制走新通用路径**（不使用旧偶数分支），与 lean-hot 原版/标量/lean-tiers 逐字节一致；证明通用路径本身覆盖 `W%32==0 && H偶` 也正确 |

产物：`results/test_scalar_summary.json`、`test_scalar.log`、`test_general_summary.json`、`test_general.log`。

## 3. 性能方法

- 机器：WSL2 x86-64，Intel Core i9-9900K（16 逻辑核），GCC 16.2.1，`-O2 -std=c++14 -DNDEBUG`（SSE2 baseline）；`taskset -c 2` 且进程内 `sched_setaffinity` 绑定 CPU2；`CLOCK_MONOTONIC_RAW` 计时；`perf_event_open` 读取硬件 cycles/instructions/branch-instructions/branch-misses（`exclude_kernel=1 exclude_hv=1`）。
- 负载：**共享宿主并发，不是严格安静**。三轮 420 起始/结束 loadavg：R1 `5.13→3.92`、R2 `3.92→4.33`、R3 `4.33→5.15`（1 分钟值，均约 4–5）；逐项 loadavg 见 round JSON。绝对 MP/s 受负载影响，因此以**同轮、同码流、同 pin 的 before/after 配对**为主；P95 也受抖动影响，仅作同轮参考。
- 测量：每项每个布局/策略预编码一次（几何编码器产物先与原版编码器逐字节校验）；每个样本 `before` = 未修改 lean-hot 解码器、`after` = geometry 解码器，均 `UNPACK_SIMD`；3 次 warmup 轮转；25 个样本按 `(s+k)%2` 轮转顺序执行；每个 warmup 与计时样本都逐字节 `memcmp(raw)` 通过后才计入；不 flush 缓存。
- 汇总：每轮每实现取 25 样本中位数为 `mpps`/P50/P95（线性插值 95 分位）；报告中 `before G`/`after G`、P95、instr/B、branch/B、miss/B 为**三轮逐轮中位数的中位数**；`speedup` 先逐轮求比再取三轮中位；`after/ctrl` 用同轮/同策略的 after 中位。原始 25 样本 ns、指令、分支、miss 数组均在 round JSON；`round_compare.csv` 另含合并 75 样本的 pooled 列与逐轮列。
- 性能项集合（18 项 × 布局 × 策略）：6 个奇尺寸语料项 `real_shot_game_character` 891×800、`real_ribbon_oddh` 3840×2401、`real_ribbon_oddw` 3839×2400、`real_paper_grey_oddw` 3841×2400、`real_silk_dark`/`real_silk_light` 2736×1539；7 个**同内容裁切偶数对照**：`ctrl_shot_890x800`、`ctrl_ribbon_oddh_3840x2400`、`ctrl_ribbon_oddw_3838x2400`、`ctrl_ribbon_oddw_3808x2400`、`ctrl_paper_oddw_3840x2400`、`ctrl_silk_dark_2736x1538`、`ctrl_silk_light_2736x1538`；5 个未改动偶数语料项 `real_ribbon_orange`、`real_paper_pink`、`real_paper_pale_blue`、`real_land_lake_forest`、`real_land_sunset_hires`（6400×4000）。裁切对保持同源同内容：奇高项裁掉末行，奇宽项裁掉末列或裁到 32 的倍数（3808=119×32）；`ctrl_*` 中 `W%32==0 && H偶` 的（3840×2400、3808×2400）走旧快路径，其余（3838、2736×1538、890×800）也由通用路径覆盖，用来验证“偶数但 W%32!=0”同样受益。
- 报告主性能为 **I420+NV12 各 25 样本 ×3 轮**（`round{1,2,3}.json`）；**RGB24 单独 1 轮 ×25 样本**（`rgb24_r11.json`；RGB24 未改动，仅作不回归对照）。全部 18 项 ×3 布局 ×2 策略；420 主表 72 条 item-policy ×3 轮；RGB24 36 条 ×1 轮。

## 4. 性能结果

### 4.1 420 奇尺寸语料项（I420/NV12，25 样本 ×3 轮）

“before”“after”为 3 轮 Mpps 中位数的中位数（G MP/s）；P95 为逐轮 25 样本 P95 的三轮中位；instr/B、branches/B、misses/B 为三轮中位的比值；`ctrl G` 为同内容裁切偶数对照的 after 中位；`after/ctrl` 为两者比。完整逐轮/逐样本数据见 `round_compare.csv`、`round{1,2,3}.json`。

| 项 | 布局 | 策略 | before G | after G | 加速 | before P95 ms | after P95 ms | instr/B b→a | branches/B b→a | misses/B b→a | 对照 G | after/ctrl |
|---|---|---|---:|---:|---:|---:|---:|---|---|---|---:|---:|
| real_paper_grey_oddw | i420 | 2_4 | 0.389 | 2.086 | 5.63× | 28.31 | 5.48 | 14.93→2.60 | 2.37→0.27 | 0.013→0.012 | 1.929 | 1.08 |
| real_paper_grey_oddw | i420 | 2_4_5 | 0.380 | 1.973 | 5.19× | 30.97 | 6.39 | 15.33→2.77 | 2.41→0.27 | 0.013→0.012 | 1.929 | 1.02 |
| real_paper_grey_oddw | nv12 | 2_4 | 0.397 | 1.943 | 4.81× | 29.23 | 6.66 | 16.18→2.65 | 2.45→0.27 | 0.014→0.012 | 2.131 | 0.91 |
| real_paper_grey_oddw | nv12 | 2_4_5 | 0.349 | 1.902 | 5.44× | 33.78 | 6.04 | 16.58→2.85 | 2.49→0.27 | 0.013→0.012 | 2.066 | 0.92 |
| real_ribbon_oddh | i420 | 2_4 | 0.805 | 2.793 | 3.47× | 13.50 | 4.36 | 6.98→1.52 | 1.16→0.24 | 0.011→0.009 | 2.584 | 1.08 |
| real_ribbon_oddh | i420 | 2_4_5 | 0.685 | 2.230 | 3.28× | 17.00 | 5.67 | 8.26→1.92 | 1.31→0.25 | 0.014→0.012 | 2.153 | 1.04 |
| real_ribbon_oddh | nv12 | 2_4 | 0.778 | 2.812 | 3.46× | 15.30 | 4.53 | 8.22→1.57 | 1.25→0.24 | 0.011→0.009 | 2.637 | 1.07 |
| real_ribbon_oddh | nv12 | 2_4_5 | 0.629 | 2.264 | 3.68× | 18.89 | 5.06 | 9.50→1.97 | 1.40→0.25 | 0.015→0.012 | 2.246 | 1.01 |
| real_ribbon_oddw | i420 | 2_4 | 0.486 | 1.940 | 4.14× | 22.33 | 6.72 | 10.82→1.96 | 1.73→0.24 | 0.016→0.015 | 1.968 | 0.99 |
| real_ribbon_oddw | i420 | 2_4_5 | 0.470 | 1.773 | 3.79× | 24.82 | 5.96 | 12.08→2.35 | 1.87→0.25 | 0.018→0.017 | 1.663 | 1.07 |
| real_ribbon_oddw | nv12 | 2_4 | 0.498 | 2.249 | 4.51× | 22.50 | 5.35 | 12.04→2.01 | 1.82→0.24 | 0.016→0.015 | 2.011 | 1.12 |
| real_ribbon_oddw | nv12 | 2_4_5 | 0.381 | 1.651 | 4.30× | 27.77 | 7.15 | 13.30→2.41 | 1.96→0.25 | 0.019→0.017 | 1.746 | 0.95 |
| real_shot_game_character | i420 | 2_4 | 1.467 | 3.518 | 2.54× | 0.75 | 0.25 | 4.51→1.26 | 0.79→0.24 | 0.007→0.007 | 3.480 | 1.01 |
| real_shot_game_character | i420 | 2_4_5 | 1.378 | 3.494 | 2.54× | 0.77 | 0.33 | 5.49→1.59 | 0.90→0.25 | 0.008→0.010 | 3.062 | 1.14 |
| real_shot_game_character | nv12 | 2_4 | 1.404 | 3.847 | 3.01× | 0.88 | 0.31 | 5.74→1.35 | 0.87→0.25 | 0.007→0.007 | 3.551 | 1.08 |
| real_shot_game_character | nv12 | 2_4_5 | 1.134 | 3.064 | 2.70× | 0.98 | 0.32 | 6.73→1.68 | 0.99→0.25 | 0.008→0.010 | 2.917 | 1.05 |
| real_silk_dark | i420 | 2_4 | 0.371 | 1.774 | 4.97× | 14.21 | 2.87 | 16.44→2.56 | 2.57→0.23 | 0.018→0.018 | 1.677 | 1.06 |
| real_silk_dark | i420 | 2_4_5 | 0.343 | 1.595 | 4.66× | 16.08 | 3.48 | 18.16→3.06 | 2.76→0.24 | 0.020→0.019 | 1.375 | 1.16 |
| real_silk_dark | nv12 | 2_4 | 0.362 | 1.593 | 4.76× | 15.30 | 3.27 | 17.64→2.62 | 2.65→0.24 | 0.018→0.017 | 1.623 | 0.98 |
| real_silk_dark | nv12 | 2_4_5 | 0.264 | 1.342 | 5.08× | 18.25 | 4.33 | 19.38→3.14 | 2.84→0.25 | 0.021→0.019 | 1.464 | 0.92 |
| real_silk_light | i420 | 2_4 | 0.361 | 1.903 | 5.27× | 14.02 | 2.96 | 15.32→2.75 | 2.44→0.29 | 0.017→0.014 | 1.999 | 0.95 |
| real_silk_light | i420 | 2_4_5 | 0.341 | 1.748 | 4.99× | 14.22 | 2.97 | 15.49→2.86 | 2.45→0.29 | 0.017→0.014 | 1.824 | 0.96 |
| real_silk_light | nv12 | 2_4 | 0.368 | 1.696 | 4.62× | 14.18 | 3.28 | 16.57→2.81 | 2.52→0.29 | 0.017→0.014 | 1.711 | 0.99 |
| real_silk_light | nv12 | 2_4_5 | 0.343 | 1.568 | 4.57× | 15.01 | 3.54 | 16.73→2.96 | 2.54→0.29 | 0.017→0.015 | 1.571 | 1.00 |

汇总：24 组 odd 加速 min 2.54×、median 4.54×、max 5.63×；before 0.264–1.467 G、after 1.343–3.847 G（中位 1.94 G）；after/ctrl 0.912–1.160（中位 1.017）；P95 before 0.75–33.78 ms、after 0.25–7.15 ms（中位 15.69→4.34 ms，比值中位 0.238）；instr/B 比值 0.149–0.290（中位 0.181）；branches/B 比值 0.086–0.307（中位 0.123）；misses/B 比值 0.791–1.157（中位 0.896）。逐轮加速：R1 min/med/max 2.535/4.421/6.261、R2 2.542/4.278/5.637、R3 2.269/4.409/5.513；**24/24 组三轮均 >1.0**。

### 4.2 分组汇总（420）

像素加权 = 组内各 item 像素和 / 各 item 中位耗时之和；`weighted speedup` = after/before。`even_matched` 含 7 个裁切对照，其中 3 个走旧偶数快路径（3840×2400×2、3808×2400）而 4 个是偶数但 `W%32!=0`（3838×2400、2736×1538×2、890×800），后者也由通用路径大幅提速，因此该组 weighted 2.46–2.54×；单项见 §4.3。

| 组 | 布局 | 策略 | 项数 | before G | after G | 加权加速 | 单项加速 中位 [min,max] | instr/B b→a | P95 中位 b→a ms |
|---|---|---|---:|---:|---:|---:|---|---|---|
| even_corpus | i420 | 2_4 | 5 | 1.815 | 1.839 | 1.01× | 1.01 [0.98,1.04] | 2.40→2.41 | 6.20→6.03 |
| even_corpus | i420 | 2_4_5 | 5 | 1.796 | 1.791 | 1.00× | 1.00 [0.97,1.02] | 2.61→2.62 | 6.70→6.69 |
| even_corpus | nv12 | 2_4 | 5 | 1.866 | 1.927 | 1.03× | 1.05 [1.03,1.08] | 2.45→2.42 | 6.62→6.31 |
| even_corpus | nv12 | 2_4_5 | 5 | 1.762 | 1.822 | 1.03× | 1.01 [0.96,1.06] | 2.73→2.67 | 6.97→6.67 |
| even_matched | i420 | 2_4 | 7 | 0.822 | 2.083 | 2.53× | 2.56 [0.90,5.15] | 4.51→1.97 | 6.05→4.57 |
| even_matched | i420 | 2_4_5 | 7 | 0.755 | 1.861 | 2.46× | 2.54 [1.01,4.96] | 5.48→2.36 | 6.23→4.85 |
| even_matched | nv12 | 2_4 | 7 | 0.820 | 2.062 | 2.52× | 2.98 [1.04,5.10] | 5.74→2.03 | 5.99→4.59 |
| even_matched | nv12 | 2_4_5 | 7 | 0.738 | 1.877 | 2.54× | 2.98 [1.01,5.01] | 6.73→2.43 | 6.51→4.70 |
| odd | i420 | 2_4 | 6 | 0.474 | 2.131 | **4.50×** | 4.55 [2.54,5.63] | 12.88→2.26 | 14.12→3.66 |
| odd | i420 | 2_4_5 | 6 | 0.446 | 1.910 | **4.28×** | 4.22 [2.54,5.19] | 13.71→2.56 | 16.54→4.58 |
| odd | nv12 | 2_4 | 6 | 0.477 | 2.110 | **4.43×** | 4.57 [3.01,4.81] | 14.11→2.32 | 15.30→3.91 |
| odd | nv12 | 2_4_5 | 6 | 0.391 | 1.790 | **4.57×** | 4.44 [2.70,5.44] | 14.94→2.63 | 18.57→4.69 |

### 4.3 偶数对照：旧快路径保持 + 裁切对照

- **未改动偶数语料项（5 项 ×2 布局 ×2 策略 = 20 行）**：单项三轮中位加速 0.960–1.080（中位 1.015）；组加权 1.00–1.03×；19/20 行三轮都 >0.9；instr/B before/after 2.40–2.73→2.40–2.73（同一代码路径）。个别 ±5–8% 波动来自共享 host 负载。结论：旧 `W%32==0 && H偶` 路径没有被改动或拖慢。
- **同内容裁切、本身为旧偶数快路径的对照**：`ctrl_ribbon_oddh_3840x2400` after 2.58/2.15/2.64/2.25 G（I420/NV12 × 2_4/2_4_5），before→after 加速 0.925–1.082；`ctrl_paper_oddw_3840x2400` after 1.93–2.13 G，加速 0.904–1.056；`ctrl_ribbon_oddw_3808x2400` after 1.90–2.04 G，加速 1.009–1.060。它们与对应奇尺寸项 after 基本同档。
- **同内容裁切、偶数但 `W%32!=0` 的对照**（旧版也走慢路径，新通用路径覆盖）：`ctrl_ribbon_oddw_3838x2400` after 1.66–2.01 G，加速 **4.01–4.17×**；`ctrl_silk_dark_2736x1538` after 1.38–1.68 G，加速 **4.58–5.10×**；`ctrl_silk_light_2736x1538` after 1.57–2.00 G，加速 **4.66–5.15×**；`ctrl_shot_890x800` after 2.92–3.55 G，加速 2.54–2.98×。说明通用路径不只修奇数，也覆盖“偶数但 W%32!=0 / 末单行之外的偶数高度”等旧版慢路径。

**附加：强制通用路径在旧偶数快路径对照上的表现**（`QN_GEOM_FORCE_GENERAL=1` 构建 1 轮×25 样本，I420/NV12，5 个 `even_corpus` + 3 个旧快路径裁切对照 `ctrl_ribbon_oddh_3840x2400`、`ctrl_paper_oddw_3840x2400`、`ctrl_ribbon_oddw_3808x2400`，loadavg 3.39→3.28；产物 `general_even1.json`、`general_even_*`）：像素加权加速 0.94–1.09×，单项加速中位 0.92–1.11；instr/B 2.40–2.73→2.25–2.60，P95 变化 ±0.7 ms。即**把偶数旧快路径换成通用路径性能基本同档**（只有 `i420/2_4_5` 单轮 −6% 的负载级波动，其余 1.01–1.11），因此通用路径本身不是慢路径；默认仍保留旧偶数分支以获得零回归与最小改动面，`FORCE_GENERAL` 仅用于校验。


### 4.4 P95 / 分支 / 指令

- odd 24 组：P95 逐轮中位 before 0.75–33.78 ms（中位 15.69）→ after **0.25–7.15 ms**（中位 4.34），P95 比值 0.179–0.432（中位 0.238）。4K 奇项之前 13.5–33.8 ms 的 P95 现在 4.4–7.2 ms；2736×1539 silk 14.0–18.3 → 2.9–4.3 ms；891×800 0.75–0.98 → 0.25–0.33 ms。
- 每条指令/分支计数：odd `instr/B` before 4.51–19.38 → after **1.26–3.14**（比值中位 0.181）；`branches/B` before 0.79–2.84 → **0.23–0.29**（比值中位 0.123）；`branch misses/B` 0.0074–0.0207 → 0.0072–0.0189（比值中位 0.896，范围 0.791–1.157，基本持平——提速来自指令/分支数大幅下降，而不是 miss 率下降）。odd 组中位 instr/B 2.26–2.63，与偶数快路径对照组 2.40–2.73 同档；branches/B 与奇数路径原版高值（2.4–2.8）相比降到偶数路径的 0.23–0.29 同量级。
- 逐轮稳定性：加速 R1 2.535–6.261（中位 4.421）、R2 2.542–5.637（4.278）、R3 2.269–5.513（4.409）；**24/24 组三轮全部 >1**。个别 4K 项（如 silk_light 2_4）轮间波动 20–30%，属于负载敏感的绝对吞吐；方向与中位数一致。

### 4.5 RGB24 对照（1 轮 ×25 样本；未改动路径）

命令产物：`results/rgb24_r11.json`、`rgb24_r1_*.csv`、`rgb24_r1_SUMMARY.md`；loadavg 4.75→5.64（R1）。

| 组 | 布局 | 策略 | 项数 | before G | after G | 加权加速 | 单项加速 中位 [min,max] | instr/B b→a | P95 中位 b→a ms |
|---|---|---|---:|---:|---:|---:|---|---|---|
| even_corpus | rgb24 | 2_4 | 5 | 0.428 | 0.427 | 1.00× | 1.01 [0.97,1.01] | 7.08→7.08 | 27.51→25.12 |
| even_corpus | rgb24 | 2_4_5 | 5 | 0.379 | 0.372 | 0.98× | 0.97 [0.92,1.10] | 7.60→7.60 | 31.71→32.75 |
| even_matched | rgb24 | 2_4 | 7 | 0.487 | 0.478 | 0.98× | 0.99 [0.86,1.08] | 6.39→6.39 | 18.13→18.82 |
| even_matched | rgb24 | 2_4_5 | 7 | 0.422 | 0.425 | 1.01× | 1.02 [0.94,1.07] | 7.07→7.07 | 23.06→22.40 |
| odd | rgb24 | 2_4 | 6 | 0.507 | 0.511 | 1.01× | 1.03 [0.92,1.10] | 6.66→6.66 | 15.29→15.28 |
| odd | rgb24 | 2_4_5 | 6 | 0.441 | 0.433 | 0.98× | 0.98 [0.84,1.01] | 7.41→7.41 | 17.80→17.95 |

RGB24 的 odd 12 行：加速 0.839–1.096（中位 0.983）；**instr/B 与 branches/B 在 before/after 逐项完全相等**（同一 RGB24 实现，仅 `before` vs `after` 命名差异）；P95 before 1.48–31.77 ms → after 1.65–31.83 ms。结论：RGB24 无任何变化/无回退；它仍是 0.36–0.66 G，需要后续单独优化。`real_shot_game_character` 等小图单轮波动同样明显。

### 4.6 早期单轮 420 复测（quick420）

在正式 3 轮之前用 1 轮×25 样本（I420/NV12，loadavg 4.58→5.78）做过一次早测：24 组 odd 加速 2.66–5.95×（中位 4.83×），after 1.38–2.88 G，P95 1.08–38.16 → 0.38–9.72 ms，after/ctrl 0.716–1.281（仅 `real_shot_game_character` 2_4_5 两个布局 0.716/0.826 低于 0.9；其余 ≥0.9）。正式 3 轮中 shot 的 after/ctrl 为 1.01–1.14；891×800 单次 ~0.25–0.33 ms、样本少、负载敏感，早期值应视为抖动范围而非稳定差距。`quick420_*` 保留作对照，正式结论以 §4.1–4.4 的 3 轮为准。

## 5. 剩余差距与局限

1. **891×800 `real_shot_game_character` 加速最小**：2.54–3.01×（after 2.08–3.85 G，三轮中位 2.70–3.01×；before 已 1.13–1.47 G，慢路径基数不如其他 4K 项低）。小图绝对耗时只有 0.25–0.33 ms，容易受调度/频率干扰；早期单轮 after/ctrl 0.72–0.83，正式三轮 1.01–1.14，说明该尺寸相对对照的差距结论不稳。目标“奇尺寸不再退化 2–4×”已满足（2.5×+ 加速），但接近偶数快路径的结论在小图上应保守。
2. **4K 奇项仍略低于部分偶数对照**：4 组 after/ctrl 0.912–0.946（paper_oddw nv12 两个策略、ribbon_oddw nv12 2_4_5、silk_dark nv12 2_4_5），其余 20 组 0.95–1.16。尾组短尾（3839 每行 15 样本 Y 尾；3841 每行 1 样本；2736 色度 8 样本尾；891 色度 14 样本尾）仍走标量 `read_tail`/简单交错，且尾组每行多一次 guard/分支；这些是可见的剩余开销，可能在 ~5–9% 量级，也可能含负载噪声。可进一步特化 `W%32` 固定尾型或把短尾拷贝向量化，但当前已满足主要目标。
3. **4K 绝对吞吐仍未稳定进入“2–4 G 愿望档”**：odd after 1.34–3.85 G，4K odd 约 1.65–2.81 G（4K 的 2_4_5 约 1.65–2.26 G；odd 整体 1.34–3.85 G）；偶数 4K 对照 1.6–2.6 G。奇尺寸提速后与偶数共享同样的 4K 工作集/分支瓶颈；本轮未尝试 AVX2、Slice、降分支等结构改动。6400×4000 偶数对照 1.62–1.90 G，仍未改善（旧路径未改）。
4. **负载与安静复测**：全部性能数据在共享宿主 loadavg ~3.9–5.8、并发编译/其他 agent 任务下取得，不是严格安静独占；绝对 MP/s 不能与第四轮不同负载下的数字直接横比；P95 25 样本/轮、三轮中位，噪声较大。已尽量用同轮配对 before/after、24/24 三轮同向和 matched controls 支撑结论。仍需一次安静主机上的独立复测（含 ABBA 顺序、更多样本）。
5. **正确性口径**：原版对照为同模板谱系的 untouched lean-hot（`qnhot`）与 lean-tiers（`qntiers`），不是独立第二解码器/规范参考实现；截断状态只对照 lean-hot；未更新规范/参考实现/头文件预算。仅测试 `{2,4}`、`{2,4,5}`；公共头文件仍实例化其他策略但本套件未跑（`geometry_dispatch.hpp` 限定了两个策略以缩短编译）。
6. **单遍/无回读的证据**：通过代码结构（仅前进 `p`、只写 `dst`、left 在寄存器）与测试（`dst` 全预填 `0xC7` 后仍逐字节等于 raw；前后 guard 无越界写；截断/错误路径 guard 不变）支持；未用 `mprotect`/页面保护或 formal trace 强制证明无回读。无回填由未改编码器与「头在写第一个负载前计算 total_tags」保证；解码器不改头/不重读负载。
7. **范围外未做**：RGB24 仍慢（0.36–0.66 G）且只测 1 轮；alpha/RGBA、字典、Slice/LEFT、AVX2/NEON、GPU、AArch64 均未触及；`QN_GEOM_FORCE_GENERAL` 默认关闭（仅校验通用路径用），生产默认仍保留旧偶数快路径。
8. **只改允许目录**，共享 worktree 有其他 agent 的改动；未 git add/commit/stage。

## 6. 复跑与产物

### 6.1 复跑命令

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
# 全量：构建默认/标量/强制通用 + 默认/强制通用基准；默认套件测试；420 3轮 + RGB24 1轮
bash research/qoi-next/geometry/run_all.sh
# 或分步：
bash research/qoi-next/geometry/build.sh -O2 all
taskset -c 2 bin/qoi-next-research/build-geometry/geometry_test --out research/qoi-next/geometry/results/test_summary.json
taskset -c 2 bin/qoi-next-research/build-geometry/varScalar/geometry_test --out research/qoi-next/geometry/results/test_scalar_summary.json
taskset -c 2 bin/qoi-next-research/build-geometry/varGeneral/geometry_test --out research/qoi-next/geometry/results/test_general_summary.json
for R in 1 2 3; do taskset -c 2 bin/qoi-next-research/build-geometry/geometry_bench --cpu 2 --round $R --samples 25 --warmup 3 --layouts i420,nv12 --out research/qoi-next/geometry/results/round${R}.json > research/qoi-next/geometry/results/round${R}.log 2>&1; done
python3 research/qoi-next/geometry/summarize.py --out-dir research/qoi-next/geometry/results --prefix round research/qoi-next/geometry/results/round{1,2,3}.json
taskset -c 2 bin/qoi-next-research/build-geometry/geometry_bench --cpu 2 --round 1 --samples 25 --warmup 3 --layouts rgb24 --out research/qoi-next/geometry/results/rgb24_r11.json > research/qoi-next/geometry/results/rgb24_r11.log 2>&1
python3 research/qoi-next/geometry/summarize.py --out-dir research/qoi-next/geometry/results --prefix rgb24_r1 research/qoi-next/geometry/results/rgb24_r11.json
```

### 6.2 产物清单

- 源码/脚本：[qn_geom_decode.hpp](qn_geom_decode.hpp)、[qn_geom_encode.hpp](qn_geom_encode.hpp)、[geometry_dispatch.hpp](geometry_dispatch.hpp)、[geometry_test.cpp](geometry_test.cpp)、[geometry_bench.cpp](geometry_bench.cpp)、[build.sh](build.sh)、[run_all.sh](run_all.sh)、[summarize.py](summarize.py)、[analyze_round.py](analyze_round.py)、[analyze_extra.py](analyze_extra.py)。
- 正确性：[results/test_summary.json](results/test_summary.json)、`results/test.log`；变体 `test_scalar_summary.json`/`test_general_summary.json` 及日志。
- 420 三轮：[results/round1.json](results/round1.json)、`round2.json`、`round3.json`、`round1.log`–`round3.log`；汇总 `round_detail.csv`、`round_compare.csv`、`round_groups.csv`、`round_acceptance.csv`、`round_summary.json`、`round_SUMMARY.md`。
- RGB24 一轮：[results/rgb24_r11.json](results/rgb24_r11.json)、`rgb24_r11.log`、`rgb24_r1_*.csv`、`rgb24_r1_summary.json`、`rgb24_r1_SUMMARY.md`。
- 早期一轮 420：[results/quick420_1.json](results/quick420_1.json)、`quick420_*`。
- 强制通用路径旧偶数对照：[results/general_even1.json](results/general_even1.json)、`general_even1.log`、`general_even_*.csv`、`general_even_summary.json`、`general_even_SUMMARY.md`。
- 构建产物：`bin/qoi-next-research/build-geometry/geometry_test`、`geometry_bench`、`varScalar/geometry_test`、`varGeneral/geometry_test`、`varGeneral/geometry_bench`、`ref/qnhot_*.hpp`、`ref/qntiers_*.hpp`。
- 环境：[results/ENV.txt](results/ENV.txt)。

### 6.3 关键口径提醒

- `before/after` 比值是本次的主证据；`G` 为 `pixels / median_ns / 1000`。P95 为单轮 25 样本的线性插值 95 分位（三轮取中位）；合并 75 样本的 pooled P95/P50 也在 `round_compare.csv` 中，报告主表沿用逐轮中位的口径。
- `ctrl_*` 裁切是“同内容减一列/一行/一 32 列条带”的偶数对照，不是另一个来源的完整图片；因此 `after/ctrl` 用于衡量“同内容下偶数的快路径参照”，不是自然分布统计。
- 所有性能数字只适用于本机 WSL2 i9-9900K GCC16.2.1 `-O2` SSE2 与当时共享负载；不可直接外推到 AVX2/ARM/安静主机。

