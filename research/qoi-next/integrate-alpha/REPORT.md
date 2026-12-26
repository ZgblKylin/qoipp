# QOI Next 第六轮 integrate-alpha：alpha + 任意几何合并与 canonical 适配

共享任务 **task-28**（第六轮 `integrate-alpha`）；工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。写入仅 `research/qoi-next/integrate-alpha/` 与 `bin/qoi-next-research/build-integrate-alpha/`；未修改用户未提交修正、未改 `integrate-core/` 等分配外目录；未 git add/commit/stage。原始数据只在 ignored `bin/`。

## 0. 结论摘要

- **同一份编解码器同时支持 6 布局**：alpha=0 的 RGB24/I420/NV12 + alpha=1 的 RGBA32/YUVA420P/NV12A；420 任意宽高的 SIMD 快路径（内部组 + 末条带 tail group + 奇数末单行）已扩展到 alpha（A 块接在 U/V 之后，A 行独立 LEFT，10 块组 170 B guard，末单行 6 块 102 B guard，末条带 guard 为 Y 几何最坏值×2+色度）。
- **canonical 适配完成**：`qn_int_decode/encode.hpp` 直接 `#include "../integrate-core/qn_canonical.hpp"`；头为 `QNXC`/version 1/layout(0 RGB,1 I420/YUVA,2 NV12/NV12A)+model+alpha；flags=`0x80000000|tier_mask`，合法 mask 0x05/0x07/0x0D/0x0F/0x1F；无 policy 参数，tier_mask 唯一决定合法标签。旧 `QNXT` → `DEC_ERR_LEGACY(12)`；旧 flags 写入 `QNXC` → `FORMAT`；禁用标签/INDEX → `CORRUPT`；未改任何旧实验实现。
- **正确性：默认 O2、仅标量（O0）、强制通用路径（O0）三套各 283,134 checks / 0 failures**（1,668 流、6 布局×{2,4}/{2,4,5}、小/中/大几何矩阵；scalar/SIMD/guard 全过；alpha 旧实现 payload 1,668/1,668 相同；geometry 旧实现 payload 834/834 相同）。截断 71,316 严格前缀 / 134,548 次解码全拒；单 bit 变异 2,306 例 scalar/SIMD 状态一致；旧 flags 拒绝 156 例、禁用标签 30 例、full 等扩展档位 24 流；15 项 alpha 语料 180 流。
- **独立参考**：纯 Python `int_ref.py`（不调用 C/C++）282 条流中 **282/282 encode 逐字节一致 + 282/282 decode == raw，0 failures**。**prototype C99 {2,4}**：90/90 用例（6 布局 × 5 形状 × 3 图案）payload 逐字节相同，语义头字段 90/90 一致，prototype 解 canonical payload 90/90，canonical 解 prototype payload 90/90；未改 prototype。
- **canonical 互操作**：与 integrate-core `qncore` 对 117 条 alpha=0 流（3 布局×3 档位×13 尺寸，含 6400×4000/3840×2401）编出的整条 canonical 码流逐字节相同；双方解码互解 raw 全过；alpha=1 流 qncore 按文档返回 `UNSUPPORTED`、本实现 24/24 解回 raw；合计 **1,242 checks / 0**。
- **性能（CPU6，25 样本×3 轮，共享 host loadavg≈1.7–4.5，非安静独占）**：alpha=1 任意宽高的旧慢路径被 SIMD 化，15 项 alpha 加权 YUVA420P {2,4,5} 三轮 **1343/1039/1039 MP/s**（旧实现加权中位 780）、NV12A **1187/1111/1079**（旧 755）；6 个奇尺寸项 YUVA/NV12A 对旧 alpha 提速 **2.08–4.05×**；RGBA32 与旧实现指令数比 1.000（吞吐噪声内持平）。`{2,4,5}` 固定 photo/nv12 仍 6.9324 bpp 但本轮三轮 1357/1586/1472 MP/s（未达 ≥2G；见 §4 的 stale-header 说明）。
- **⚠ alpha=0 420 表观回退已定位为构建时 stale canonical 头，不是合并热循环缺陷**：正式 bench 的 `ours` 是在 integrate-core 修复 `qn_canonical::parse_header` 之前编译的；旧 `parse_header` 每次调用都计算 O(组数) 的 `expected_full_tags`，而本实现的 `decode_layout` 与 `detail::parse_header` 各调一次 → 1024²/4K 每帧多 ~10% instr、吞吐低 3–17%（RGBA32 路径 1.000 不变）。integrate-core 已把该计算移出 `parse_header`（现 `qn_canonical.hpp` 385 行，parse 为 O(1)）；刷新后（本文件仍 include 其路径）的微测：photo 1024² canonical 流公开 `decode_frame` 3,988,112 instr / 167,156 branches，`decode+memcmp` 4,197,041 / 191,744，对照同轮旧 geometry 正式值 4,197,316 / 191,810（≈持平）；detail direct 与旧 geometry 差 0.25%。**按 lead 要求未重编、未重跑正式 bench，故 §4 表中 `ours` 列仍带旧头开销，应看同轮旧实现对照与上述修复后微测；`alpha=0 fast path` 的正式三轮数字需刷新重建后复测。**

## 1. 文件与 API

| 文件 | 作用 |
|---|---|
| [qn_int_decode.hpp](qn_int_decode.hpp) | 合并 canonical 解码器（`qnint`），6 布局×5 档位×scalar/SIMD；`QN_INT_FORCE_GENERAL=1` 强制偶数几何走通用路径 |
| [qn_int_encode.hpp](qn_int_encode.hpp) | 合并编码器（canonical 头，一次写入不回填） |
| [integrate_alpha_test.cpp](integrate_alpha_test.cpp) | 正确性套件（矩阵/截断/错误/变异/旧实现 parity/prototype/语料/dump） |
| [integrate_alpha_bench.cpp](integrate_alpha_bench.cpp) | 同进程 ours / alpha_old / geom_old / memcpy 对照基准 |
| [integrate_core_interop_test.cpp](integrate_core_interop_test.cpp) | 与 integrate-core qncore 的 canonical 双向互解 |
| [int_ref.py](int_ref.py) | alpha 独立 Python 参考的 canonical 头适配副本 |
| [summarize.py](summarize.py) | JSON→CSV/rollup |
| [build.sh](build.sh)、[run_all.sh](run_all.sh) | 构建/全流程复跑（WSL） |
| `results/` | verification、bench round JSON、CSV、ref_check、interop log |

接口（详见源码）：`qnint::decode_frame(int layout6, src, src_size, dst, dst_size, W, H, unpack)`，layout6 便捷 id：0=RGB24,1=I420,2=NV12,3=RGBA32,4=YUVA420P,5=NV12A；另有 `decode_frame_ex(canonical layout 0/1/2, alpha 0/1, ...)`、`decode_frame_auto(src,size,dst,size,unpack)`（头驱动，支持 alpha=1）及 `decode_rgb24/rgba32/i420/nv12/yuva420p/nv12a(...)`。编码：`encode_frame(layout6, src, W, H, dst, cap, &n, int tier_mask)`（0x05/0x07/0x0D/0x0F/0x1F）；`encode_frame_policy(..., policy 0..4)` 便捷封装。头校验错误顺序与 `qncanon::parse_header` 一致（ARGUMENT/TRUNCATED/LEGACY/MAGIC/VERSION/FORMAT/DIMENSION/CORRUPT）。

## 2. 合并设计要点

- **RGB/RGBA**：沿用 alpha 的 SSE2 4 通道交织（RGBA）与 RGB24 32-bit 打包交织；行尾短尾按分量读 raw（无标签）。
- **420 偶数几何（`W%32==0 && H偶`）**：原 6 块组（alpha=0、102 B guard）/10 块组（alpha=1、170 B guard）逐字保留。
- **420 任意几何**：内部 32 列完整组复用同一 `decode_group_simd<NV12,ALPHA,MASK,GUARANTEED>`；末条带 `decode_tail_group_simd<NV12,ALPHA,...>` 处理 Y/U/V/A 短尾（raw 无标签）；奇数 H 的最后一行的 `decode_group_row0_simd<NV12,ALPHA,...>` 为 Y0,Y1,U,V,A0,A1（6 块）。`tail_group_guard_bytes(W,cw,gx,lower,alpha)` = `(alpha?2:1) * (lower?2:1)*(17*full_y+tail_y) + (17*full_c+tail_c)`；组/末行 guard 分别为 102/170 与 68/102 B。
- **无回退/无回填**：解码只前进 `p`，left 在寄存器，不从 dst 回读；输出全预填 0x5A/0xC7 后逐字节等于 raw，dst 前后 64 B guard 未改写；编码头在首个 payload 前写完（`qncanon::build_header`），无帧头回填。
- **canonical 头**：`qncanon::build_header` 写 32 B（QNXC、version1、layout/model/alpha、W/H、flags、total_tags、reserved=0）；解码解析 flags 唯一得到 tier_mask；模板 `<MASK>` 与头 mask 不符 → FORMAT；未知/INDEX tag → CORRUPT；`total_tags` 在消费完 payload 后校验（先 TRAILING 再 CORRUPT）。

## 3. 正确性验证（命令与产物）

```bash
bash research/qoi-next/integrate-alpha/build.sh -O2 test       # 默认 O2；另有 bench/interop 目标
taskset -c 6 bin/qoi-next-research/build-integrate-alpha/o2/integrate_alpha_test \
  --root . --items research/qoi-next/alpha/items_alpha.tsv \
  --out research/qoi-next/integrate-alpha/results/verification.json \
  --dump-ref bin/qoi-next-research/build-integrate-alpha/ref_dump
python3 research/qoi-next/integrate-alpha/int_ref.py \
  --manifest bin/qoi-next-research/build-integrate-alpha/ref_dump/ref_manifest.tsv \
  --out research/qoi-next/integrate-alpha/results/ref_check.json
taskset -c 6 bin/qoi-next-research/build-integrate-alpha/integrate_core_interop_test
```

| 构建 | checks | failures |
|---|---:|---:|
| 默认 SIMD（O2） | 283,134 | 0 |
| 仅标量 `-DQN_LEAN_NO_SIMD`（O0） | 283,134 | 0 |
| 强制通用 `-DQN_INT_FORCE_GENERAL=1`（O0） | 283,134 | 0 |

分节（默认构建，`results/verification.json`）：matrix_small 33,120（24 尺寸×6×2×3 图案，含 scalar/SIMD、guard、重编码确定、旧实现 payload/解码）；matrix_medium 16,416（12 个奇宽/奇高/尾组尺寸）；matrix_large 7,008（891×800、1200×800、2736×1539、3839×2400、3840×2401、3841×2400、3840×2400、6400×4000）；truncation_small 67,986；truncation_medium 120,678；truncation_large 24,928（重点奇数/尾组/末行/大图边界取样）；errors_mutations 5,602（非法 flags/layout/model/alpha/reserved/尺寸/total_tags/trailing/容量/禁用/INDEX/变异）；corpus 7,396。

覆盖与数字：1,668 条流全部 enc/scalar/SIMD/guard OK（enc_ok=1668, scalar_ok=1668, simd_ok=1668）；alpha 旧编解码对照 1,668 例（payload 1,668/1,668 相同，旧 alpha decode 2,964 次有效）；geometry 旧实现 834 例（payload 834/834，旧 decode 1,482 次）；prototype {2,4} 90 例（fields 90、payload 90、两个方向互解各 90、legacy 拒绝 90）；旧 flags 拒绝 156、禁用标签 30、扩展/full 档流 24；变异 2,306；截断前缀 71,316 / 解码 134,548；语料 15 项 / 6,839,496 px / 180 流。

其它验证：`decode_frame_ex(layout,alpha)` 与 `decode_frame_auto` 在全部流上 == raw；YUVA420P 与 NV12A 同 YUV+A 样本：payload 相同，规范头仅 byte5 layout（1 vs 2）不同（测试按 canonical 语义断言）；旧 QNXT 流（alpha/geometry prototype）一律 `LEGACY(12)`；QNXC 内旧 flags（0x0004/0x0404–0x0406/0x0805/0x0C05/0x5C04/0x7C04/0xDC04/0xFC04/0x1FC04 等）→ FORMAT。

**独立 Python 参考**（[results/ref_check.json](results/ref_check.json)）：282 条流（矩阵 192 + 语料 90）encode 逐字节 = 282/282，decode = raw 282/282，failures 0。**integrate-core 互解**（`results/interop_core.log`）：1,242 checks / 0，117 条 alpha=0 流整条 canonical 码流双向一致，alpha=1 6 流×2 档位共 24 例 qncore 返回 UNSUPPORTED、本实现可解。

## 4. 性能（CPU6，25 样本×3 轮；共享 host）

构建：`-O2 -std=c++14 -DNDEBUG` GCC 16.2.1 SSE2（未用 AVX2）；`perf_event_open` 4 硬件事件，`CLOCK_MONOTONIC_RAW`；每 warmup/计时样本解码后逐字节 memcmp，验证失败即退出（verify_failures=0）。哈希：`bench_<suite>_r<round>.json`；汇总 `bench_summary.csv`/`bench_groups.csv`/`bench_round_compare.csv`/`bench_detail.csv`/`bench_summary.json`。负载：R1 约 4.0–4.5，R2 约 2.4–2.6，R3 约 1.7–2.0（每项 loadavg 已记 JSON）。**非严格安静独占**。

操作：`ours`=合并 canonical；`alpha_old`=未改 round-5 alpha 解码器（旧 QNXT 头）；`geom_old`=未改 round-5 geometry 解码器（仅 alpha=0）；`memcpy_ctl`=raw 复制。`instr/B` 按 raw 帧字节；`logical_gbps`=(读码流+写 raw)/中位耗时（memcpy 为 2×raw）；属逻辑访存带宽、非硬件 DRAM 计数。

### 4.1 固定生成/真实图（main，{2,4,5}）

| 输入 | bpp | ours 三轮 MP/s | alpha_old 三轮 | geom_old 三轮 | ours P95 ms（中位） | ours instr/B | ours 逻辑 GB/s |
|---|---:|---|---|---|---:|---:|---:|
| photo/nv12 | 6.9324 | 1356.7 / 1585.9 / 1472.3 | 1352.1 / 1621.4 / 1562.9 | 1461.2 / 1707.8 / 1636.6 | 1.12 | 2.932 | 3.48 |
| photo/i420 | 6.9324 | 1462.9 / 1307.3 / 1567.6 | 1480.4 / 1417.8 / 1545.2 | 1501.6 / 1412.2 / 1530.1 | 1.15 | 2.878 | 3.46 |
| ui/nv12 | 2.2191 | 2039.6 / 2400.0 / 3070.5 | 2322.9 / 2668.1 / 3209.6 | 2226.8 / 2614.3 / 3029.7 | 0.73 | 1.552 | 4.27 |
| win_img28/nv12 3840×2400 | 5.2580 | 1175.3 / 1312.8 / 1085.4 | 1174.7 / 1336.5 / 1068.8 | 1245.6 / 1334.5 / 1118.2 | 10.74 | 3.082 | 2.54 |
| win_img0/nv12 3840×2400 | 3.8684 | 1227.2 / 996.1 / 1199.1 | 1222.8 / 1056.6 / 1227.2 | 1230.1 / 1062.9 / 1242.2 | 9.37 | 3.361 | 2.38 |
| syn_chart_vector/nv12 1200×800 | 3.4181 | 2752.3 / 2238.8 / 1784.1 | 1135.2 / 1014.5 / 668.3 | 2867.4 / 2067.2 / 2013.4 | 0.66 | 2.038 | 4.31 |

生成 photo/nv12 {2,4,5} 稳定判据（6–7 bpp 且三轮中位均 ≥2,000 MP/s）：bpp=6.9324 达标；本轮 ours 三轮均 <2G（最高 1586），**未同时达标**；同轮旧 geometry（已证明与修复头后的 ours 等价）也在 1461–1708 MP/s，低于其第五轮 quiet 报告的 >2G，说明本轮 host 并发/旧头开销影响绝对吞吐；该结论只适用于本轮负载，不外推。{2,4} 行见 CSV（photo/nv12 ours 1,185.8/1,540.0/1,365.0，geom 1,429.9/2,036.5/1,560.9）。

### 4.2 alpha=1 与任意几何收益（15 alpha 项 + 6 奇尺寸项）

- 15 项 alpha（RGBA32 与旧实现指令数比 1.000、逐项吞吐 0.93–1.04×持平；**旧 alpha 在非 32 倍数宽度的 YUVA420P/NV12A 上走 scalar generic**，本实现走新通用 SIMD）：加权 YUVA420P {2,4,5} 三轮 **1343/1039/1039 MP/s**（旧实现加权中位 780）、{2,4} 1399/1075/1133（旧 815）；NV12A {2,4,5} **1187/1111/1079**（旧 755）、{2,4} 1217/1108/1085（旧 738）。典型：`real_icon_icecream`（1080 宽）YUVA 旧 579→ours 1208/960/961（~2×）、`real_ui_card_paused`（414 宽）YUVA 旧 565→1439/846/1375（~2.5×）、`real_icon_splash`（2480 宽）YUVA 旧 924→1313/1078/1029（~1.4×）、`real_icon_tinytile`（284 宽）NV12A 旧 449→1171/998/1539（~2.6×）。宽为 32 倍数（96/256/512/1024/1536）的 alpha 项：ours 略低 9–14%（同 stale qncanon 头开销；刷新后预期与旧实现持平，见 §0 微测）。
- alpha=0 的 15 项 I420/NV12 对照（仅 {2,4,5}）：宽非 32 倍数项对旧 alpha 同样 1.46–2.82×（旧走 scalar），宽为 32 倍数项 0.83–0.93×（同上头开销）。
- 6 个奇尺寸真实项（对 `alpha_old`；旧 alpha 在奇数几何全部 scalar generic）：{2,4,5} YUVA420P 提速 **2.08–4.05×**（`real_silk_dark` 4.02×、NV12A silk_dark 4.05×、paper 3.61–3.72×、ribbon_oddh 2.47–2.52×、silk_light、shot 2.08–2.36×）；NV12A 同范围；alpha=0 的 I420/NV12 相对旧 geometry：**0.89–1.02×**（同 stale 头开销，修复后微测持平）。奇尺寸吞吐区间：alpha=0 约 1.16–1.40 G；YUVA 约 0.70–1.45 G；P95 原始 ns 见 JSON/CSV。

### 4.3 关键口径与问题

- **上述正式 bench 的 `ours` 列受旧 `qn_canonical.hpp`（`parse_header` O(组数) 计算 `expected_full_tags`）污染**：所有 420 项高 ~8–11% instr/B、吞吐低 ~3–17%，RGBA32 不变。integrate-core 已修复（HEAD 385 行、parse O(1)）；本目录源码通过相对 include 自动采用新头。修复后微测（新头编译 `micro_public2`）在 photo 1024²：public.runtime 3,988,112 instr/167,156 br；public+memcmp 4,197,041/191,744；detail 3,987,913 instr/167,110 br；旧 geometry bench 4,197,316/191,810（≈+0.006%）。**按 lead 指示未重编、未重跑三轮正式 bench**，故表内 `ours` 绝对值偏保守；与旧实现的对照在修复后预期达到 ~1.00×，而不是表中 0.83–0.97×。
- **bench 负载非安静**：同一输入轮间可差 20–50%，P95 为 25 样本线性插值；小图（96–512 px）噪声更大；不得将 MP/s 外推到安静主机/其他 CPU/AVX2。
- **memcpy 控制**只作逻辑带宽量级参考（约 20–70 GB/s 随负载波动），计数为 `rep movsb` 类实现，不用于架构带宽结论。
- **alpha 奇数几何 A 为构造**：odd suite 的 YUVA420P/NV12A 用 `A=Y`（全分辨率），只用于几何+alpha 性能；alpha suite 的 YUVA/NV12A 为语料扁平化 YUV + 原始 A（非真实 YUVA 采集），RGBA32 为真实 rgba32.raw。
- **未做**：AVX2/SSSE3 的 alpha=1 路径（仍 SSE2）；字典/共享标签/Slice 的 canonical 化（预留位必须 0）；`solve` 新字典策略；GPU/ARM 性能；real alpha 视频；canonical 草案未冻结。`integrate-core` 的 `qncore` 对 alpha=1 仍返回 UNSUPPORTED（按其文档，本实现对 alpha=0 双向互解）。

## 5. 复跑与产物

```bash
# 构建：默认 O2 test/bench/interop；标量/强制通用变体
bash research/qoi-next/integrate-alpha/run_all.sh   # 完整流程（重编译较重）
# 单独：
QNIA_BUILD_DIR=$PWD/bin/qoi-next-research/build-integrate-alpha/o2 bash research/qoi-next/integrate-alpha/build.sh -O2 test
taskset -c 6 bin/qoi-next-research/build-integrate-alpha/o2b/integrate_alpha_bench \
  --suite main|alpha|odd --round 1..3 --samples 25 --warmup 3 --cpu 6 --root . \
  --items research/qoi-next/alpha/items_alpha.tsv --data-dir bin/qoi-next-research/data \
  --out research/qoi-next/integrate-alpha/results/bench_main_r1.json
python3 research/qoi-next/integrate-alpha/summarize.py
```

主要产物：`results/verification.json`（默认 O2，283,134/0）、`verification_scalar.json`、`verification_general.json`、`ref_check.json`、`interop_core.log`、`bench_{main,alpha,odd}_r{1,2,3}.json/.log`、`bench_detail.csv`（1,842 行）、`bench_round_compare.csv`（546）、`bench_summary.csv`（182）、`bench_groups.csv`（86）、`bench_summary.json`；`results/verification*.log` 为完整输出。测试/基准源码与脚本同目录；原二进制在 `bin/qoi-next-research/build-integrate-alpha/{o2,o2b,varScalar,varGeneral}`（ignored）。

**已知未闭环**：按 lead 的立即收尾要求，未对 refreshed `qn_canonical.hpp` 重编译正式 test/bench（只编译了 `micro_public2` 验证）；因此 `verification*.json`/bench JSON 对应的是仅 header 成本不同的旧 canonical 头（语义相同）。若需提交正式修复后数字，重建 `build.sh -O2 test/bench` 并在 CPU6 重跑 3 轮即可，预期正确性计数不变、420 instr/B 降至旧 geometry 水平。
