# QOI Next 第五轮：RGBA32 / YUVA420P alpha 支持与 15 项透明语料验证

对应共享任务 **task-24**（第五轮 alpha 工作流）。工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。写入仅 `research/qoi-next/alpha/` 与 `bin/qoi-next-research/build-alpha/`；未修改 `prototype/`、`lean-hot/`、`corpus-bench/` 或 `data/round3/`；未执行 git add/commit/stage。`data/round3` 只读；YUVA420P/NV12A 帧在内存/构建目录中由 `i420.raw`/`nv12.raw` 的 YUV 平面与 `rgba32.raw` 的 A 平面拼接，不修改语料。

## 0. 结论摘要

- **alpha 覆盖已补齐**：从 lean-hot 复制扩展出 [qn_alpha_decode.hpp](qn_alpha_decode.hpp) / [qn_alpha_encode.hpp](qn_alpha_encode.hpp)（namespace `qnalpha`），支持 alpha=1 的 **RGBA32**、**YUVA420P**（Y | U | V | A，A 全分辨率）与 **NV12A**（Y | UV | A，额外覆盖半平面 alpha）；alpha=0 的 RGB24/I420/NV12 保留为对照。支持 `{2,4}` 与 `{2,4,5}`（测试还覆盖 `{2,3,4}`、`{2,3,4,5}`、`full`）。alpha 块顺序、组尾位置、A 行独立 LEFT 状态、短尾与总标签数均按 `prototype/README.md` 实现。
- **正确性：两套构建均 93,954 checks / 0 failures**。默认 SIMD 构建与仅标量构建（`-O2 -DQN_LEAN_NO_SIMD`）都通过完整套件：6 layouts × 5 policies × 24 尺寸（1×1…280×175，含奇宽奇高与短尾）× 3 图案；12,774 条严格前缀截断全部拒绝；1,314 条单 bit 变异的标量/SIMD 状态与输出一致；容量/尾字节/保留位/错误 alpha/禁用 tag 等错误路径；alpha=0 编码与 lean-hot 逐字节相同（1,170 例）。详见 §2。
- **prototype 互操作（{2,4}）：522/522 例 payload 逐字节相同**（432 个矩阵例 + 90 个语料例，覆盖 15 个 alpha 项的 RGBA32/YUVA420P/NV12A 以及 alpha=0 三布局）。prototype flags 为 `0x0004`，lean-alpha 为 `0x5C04`/`0x5C0D`（实验 flags 不同）；**只把 flags 改成 prototype 的 0x04 后整条码流逐字节相同 522/522**，prototype 能解码本实现流、本实现能解码 prototype 流（补丁 flags），未补丁的 prototype 流被本实现按 `FORMAT` 拒绝 522/522。`{2,4,5}` 无 prototype 标签，另用**独立纯 Python 参考**（`alpha_ref.py`，不调用任何 C/C++ 代码）核验 222 条流：132 条矩阵 dump（6 布局 × 2 策略 × 11 尺寸）+ 90 条语料流（15 项 × RGBA32/YUVA420P/NV12A × `{2,4}`/`{2,4,5}`），**encode 逐字节一致 222/222、decode 与 raw 一致 222/222、0 failures**。
- **码率：RGBA32 块 alpha 在 15 项透明语料上仍明显大于 QOI（13/15 项更差）。** pixel-weighted RGBA32 `{2,4}`→`{2,4,5}` 为 **5.308→5.213 bpp**；QOI RGBA32 基线 3.267 bpp，比值 1.63→**1.60×**（逐项中位比 4.50×；真实系统资产组 2.91×，合成组 1.11×）。块只在连续 alpha 上胜出：`syn_alpha_radial` 0.57×、`syn_alpha_ramp` 0.73×；平坦/稀疏透明图标上 QOI 远小（`real_icon_ribbon` 1.02 vs 6.02、`syn_sprite_flat` 0.65 vs 10.00、`syn_flat_semitransparent` 0.13 vs 4.00）。
- **alpha 通道成本：** 同 RGB 样本去掉 A 的 alpha=0 对照（`rgba_rgbonly`）为 4.069 bpp，RGBA32 `{2,4,5}` 为 5.213 bpp → **+1.145 bpp**（`{2,4}` 为 +1.148；`{2,4,5}` 相对 +28.1%）；YUVA420P 相对同 YUV 的 alpha=0 `i420`（2.357 bpp）为 3.502 bpp → 同样 **+1.145 bpp**（`{2,4}` +1.148；`{2,4,5}` 相对 **+48.6%**）。逐项 alpha 增量 0.500–4.559 bpp；A 约占 alpha=1 码流 22%（RGBA32）/33%（YUVA420P）。`{2,4,5}` 在 alpha 流上只省 1.785%（RGBA32，80,988 B / T5=13,498）/0.898%（YUVA/NV12A，27,138 B / T5=4,523），全部满足 `saved == 6×T5`。
- **YUVA420P 对 QOY：** QOY 只有 I420 且语料 `i420.raw` 是扁平化（alpha 合成到背景）后的 YUV，**没有 alpha 通道**，只能作下界参照：QOY I420 加权 0.956 bpp；本实现 alpha=0 `i420` 为 2.357 bpp（2.47× QOY）；YUVA420P alpha=1 为 3.502 bpp（**3.66× QOY**，逐项中位 4.90×）。在 3.502 对 0.956 bpp 的差距中，约 1.40 bpp（55%）来自块 YUV 本身（i420 2.357 对 QOY 0.956），约 1.15 bpp（45%）来自 A 平面。
- **解码速度（CPU3，25 样本 × 3 轮，最终三轮 loadavg 5.13–5.25 起、5.12–5.23 止，有其它第五轮工作流并发；15,750 个计时样本逐字节 memcmp 全部通过）：** pixel-weighted YUVA420P `{2,4}`/`{2,4,5}` 为 **1.53/1.20、1.45/1.49、1.39/1.10 G MP/s**，同 YUV 的 alpha=0 I420 为 1.71–2.20 G，**alpha 带来约 30% 解码代价（加权比 0.70/0.70/0.72；逐项中位 0.64，12/15 项三轮均更慢）**；NV12A/NV12 加权比 0.56/1.01/0.69（噪声较大，9/15 项三轮均更慢）。RGBA32 绝对值 **1.15–1.37 G MP/s**（1.34/1.36/1.15 G `{2,4}`，1.37/1.33/1.22 G `{2,4,5}`）。RGBA32 相对 RGB24 对照反而快 1.50–1.79×，原因是 RGBA 用了 SSE2 4 通道交织、RGB24 用 32-bit 打包交织（见 §4.3）——**这个比值不能解读为 alpha 免费**；同数据路径的 YUVA/I420 才是干净的 alpha 代价测量。P95：真实大图 `real_icon_splash` RGBA32 约 2.0–3.2 ms、YUVA 约 2.5–3.7 ms；小图 96×96 约 4–6 µs；全表见 [results/summary.md](results/summary.md) 与 [results/throughput.csv](results/throughput.csv)。
- **是否可用：** 编解码、互操作与错误路径均可用；但 RGBA32 块模式**不适合作为透明 UI/图标类内容的唯一/默认路径**（对 QOI 逐项中位 4.50×，仅连续 alpha 的 ramp/radial 胜出，与旧 rgb-route 的「透明图不是单一结论」一致）。若 QOI Next 仍是纯块格式，alpha 支持只能作为显式内容适用项；若保留 QOI 兼容像素模式/帧级模式，透明图标与文字应在像素模式，连续 alpha 与 YUV 视频可选块模式。YUVA420P 是功能完整的实验基线，但加权 3.50 bpp、约 3.66× QOY（alpha-free 参照）且 alpha 使解码慢约 30%，当前只能算可用候选而非有竞争力的定稿。

## 1. 实现范围与码流语义

### 1.1 布局与块顺序

| layout | model/sampling/alpha | 原始帧内存布局 | 每扫描组的块顺序（16 样本/块） |
|---|---|---|---|
| RGB24 | 0/0/0 | R,G,B 交错 | R,G,B |
| RGBA32 | 0/0/1 | R,G,B,A 交错（straight alpha） | R,G,B,A |
| I420 | 1/2/0 | Y + U + V | Y 上左, Y 上右, Y 下左, Y 下右, U, V |
| NV12 | 1/2/0 | Y + UV 交错 | 同 I420 的块顺序 |
| YUVA420P | 1/2/1 | Y + U + V + A（A 与 Y 同尺寸全分辨率） | Y 上左, Y 上右, Y 下左, Y 下右, U, V, A 上左, A 上右, A 下左, A 下右 |
| NV12A | 1/2/1 | Y + UV 交错 + A | 同 YUVA420P 的块顺序 |

- 组几何：RGB 16×1；420 为 32×2。完整块 16 样本；短尾（<16 样本）直接写有效长度原值、无标签、不计入 `total_tags`，但仍更新该行左值。
- A 是独立分量：RGB 组 A 跟随该行的 R/G/B 左值行；420 中 A 上左/上右共享 A 上行左值、A 下左/下右共享 A 下行左值，每个组行重置。A 完整块的 LEFT 预测与 R/G/B/Y/U/V 相同，没有 2D 预测。
- 4:2:0 alpha 完整组最坏 10 块 × 17 B = **170 B**；组级边界检查在剩余 ≥170 B 时跳过 10 块的逐块边界检查，否则退化为逐块检查的 scalar/边界路径（与 lean-hot 的 102 B 非 alpha 组检查同构，alpha=0 路径保持 102 B）。
- 码流子集仍是 single Slice、无字典、LEFT、16 样本、32 B 头、RUN/RAW 保留。

### 1.2 头、flags、标签

- 32 B 头：`QNXT`、version=1、byte5 model、byte6 sampling、**byte7 alpha（alpha=1 布局为 1）**、width/height LE、byte16–19 flags、byte20 slice_rows=0、byte24–27 total_tags、其余 0。
- flags 与 lean-hot 相同：`0x0C04 | (mask << 12)`；`{2,4}` mask=0x05 → **0x5C04**，`{2,4,5}` mask=0x0D → **0x5C0D**。`total_tags = expected_full_tags(layout,W,H)`，包括所有 alpha 完整块；编码器在写首个 payload 前一次写入，不回填。
- 标签：RUN `0x00`、DIFF2 `0x01`、DIFF4 `0x02`、RAW `0x03`、DIFF3 `0x06`、DIFF5 `0x07`、DIFF6 `0x08`。`{2,4,5}` 只用 2/4/5-bit 档（+RUN/RAW）；DIFF3/6 仅在测试其它策略时启用。
- 与 prototype 的差别被隔离在 flags：**prototype `{2,4}`（dict=none, diff2=1）flags=0x0004，整条码流其余字段与 payload 和本实现逐字节相同**；prototype 不支持 DIFF5（0x07 非法），所以 `{2,4,5}` 用独立 Python 参考和本实现内 {2,4}→{2,4,5} 关系验证（§2）。
- 解码器拒绝：非 lean flags（含未补丁 prototype 流，`FORMAT`）、alpha byte 与布局不符（`FORMAT`）、保留位非 0（`CORRUPT`）、禁用标签（如 `{2,4}` 下 DIFF5，`CORRUPT`）、非法标签（`CORRUPT`）、尾随字节（`TRAILING`）、尺寸不符（`DIMENSION`）、容量不足（`CAPACITY`/编码 `CAPACITY`）。

### 1.3 文件

| 文件 | 作用 |
|---|---|
| [qn_alpha_decode.hpp](qn_alpha_decode.hpp) | 解码器：6 layouts × 5 policies；标量 + SSE2 内联热路径；含 RGBA32 SSE2 交织、RGB24 32-bit 打包交织、alpha 组级 170 B 守卫 |
| [qn_alpha_encode.hpp](qn_alpha_encode.hpp) | 编码器：RUN→DIFF2→DIFF3→DIFF4→DIFF5→DIFF6→RAW；一次写头、只追加；alpha 块顺序与短尾 |
| [alpha_scan.hpp](alpha_scan.hpp) | 独立几何 + 标签扫描器（不 include 编解码头），用于 tag 统计与 {2,4}→{2,4,5} 块关系对照 |
| [alpha_codec_test.cpp](alpha_codec_test.cpp) | 正确性/错误/截断/变异/prototype 互操作/语料对照/参考 dump 测试驱动 |
| [alpha_bench.cpp](alpha_bench.cpp) | 14 流 × 15 项 × 25 样本 × 3 轮 CPU3 计时；流 dump |
| [alpha_ref.py](alpha_ref.py) | 独立纯 Python 参考编码器 + 解码器（不复用 C/C++ 代码） |
| [prepare_items.py](prepare_items.py) | 从 round3 manifest/baseline 生成 [items_alpha.tsv](items_alpha.tsv)（含 alpha 统计、QOI/QOY 基线） |
| [summarize_alpha.py](summarize_alpha.py) | 生成 CSV/JSON/summary.md |
| [build.sh](build.sh)、[run_all.sh](run_all.sh) | 构建/一键复跑 |

## 2. 正确性、prototype 互操作与独立参考

### 2.1 `alpha_codec_test` 计数（SIMD 与标量构建相同）

```text
matrix:     checks=60,888  failures=0  alpha0_lean_cases=1,080  relation_cases=1,296  proto_cases=432
truncation: checks=25,548  failures=0  strict prefixes=12,774（每条前缀 scalar+SIMD 各解码一次）
errors:     checks=2,447   failures=0  single-bit mutation cases=1,314
corpus:     checks=5,071   failures=0  items=15  pixels=6,839,496
TOTAL:      checks=93,954  failures=0
prototype parity: cases=522 header_eq=522 payload_eq=522 patched_full_eq=522 cross_decode=522 flags_rejected=522
policy relation:  cases=1,386 raw_to_diff5=54,552 raw_to_diff6=7,752 bytes_saved=358,320
alpha0 lean parity cases=1,170
```

- 构建：默认 `-O2 -std=c++14 -DNDEBUG`（SSE2）；仅标量 `-O2 -DQN_LEAN_NO_SIMD`（`QNL_HAVE_SSE2=0`，`UNPACK_SIMD` 走标量分支）。两次运行均 93,954/0；日志：`results/verification.log`、`results/verification_scalar.log`，JSON：[results/verification.json](results/verification.json)、[results/verification_scalar.json](results/verification_scalar.json)。
- 覆盖的尺寸（24）：1×1, 1×2, 2×1, 2×2, 3×2, 3×3, 7×5, 15×1, 16×1, 17×1, 17×3, 31×2, 31×3, 32×2, 33×2, 33×3, 37×19, 47×3, 48×3, 63×5, 64×64, 65×65, 95×7, 280×175；每个 3 个图案（混合各档位/RUN/RAW、全零、0x00/0x80 条纹）。
- 每例检查：`encode_bound` 内哨兵、cap=bound−1 拒绝、头字段（magic/版本/model/sampling/alpha/宽高/flags/total_tags/保留位）、独立扫描的 tag 数与 `expected_full_tags` 一致、SIMD 与 scalar 解码输出均等于 raw、重编码逐字节确定；alpha=0 时编码与 lean-hot 逐字节相同且双方解码一致。
- 截断：RGBA32/YUVA420P/NV12A × `{2,4}`/`{2,4,5}` × 7 尺寸（1×1, 3×2, 17×3, 32×2, 33×3, 47×7, 65×5）：每条流 `cut=0..size−1` 共 12,774 条严格前缀，scalar 与 SIMD 均返回非 OK（0 接受）。
- 错误/容量/损坏：null 指针、W/H=0、非法 layout/policy、cap 0 与 bound−1、`dst_size−1`、0/31 字节流、尾随字节、magic/version、alpha byte、宽度、flags、slice_rows 保留位、头保留位、`total_tags±1`；把首个完整块改为 INDEX `0x40` 或非法 `0x09` → `CORRUPT`；`{2,4,5}` 流改回 `{2,4}` flags 后遇 DIFF5 → `CORRUPT`。
- 变异：17×5 的 3 个 alpha 布局 × `{2,4}`/`{2,4,5}`，对每个字节翻转 1 bit（1,314 例）：scalar 与 SIMD 的返回状态逐一相同；仍合法时输出逐字节相同（无 parity 失败）。
- 语料：15 个 alpha 项 × 6 layouts × `{2,4}`/`{2,4,5}` 全量编码/双路径解码；YUVA420P 与 NV12A 用相同 YUV+A 样本编码时，2 个策略的码流逐字节相同（30 项检查），仅解码目标平面布局不同；`rgba32`/`i420`/`nv12` 原始大小与 manifest 一致。

### 2.2 prototype {2,4} 逐字节对照

`prototype/qoi_next_proto.c` 未改（sha256 `9dcd57d4…`），以 `gcc -O2 -std=c99` 编译为 C 对象独立链接；测试用 `qn_options{dict=QN_DICT_NONE,diff2=1}`、`QN_FMT_RGBA32`/`QN_FMT_YUVA420`/`0xB4`（NV12A）编码。

| 检查项（522 例：6 layouts × 24 尺寸 × 3 图案 = 432 + 15 语料项 × 6 layouts = 90） | 通过 |
|---|---:|
| 头字段除 flags 外逐字节相同（含 alpha、宽高、total_tags、保留位） | 522/522 |
| flags：prototype=0x0004，本实现=0x5C04（`{2,4}`） | 522/522 |
| **payload（偏移 32 起）逐字节相同** | **522/522** |
| **仅补丁 flags 为 0x04 后整条码流逐字节相同** | **522/522** |
| prototype 解码补丁后的本实现流 = raw | 522/522 |
| 本实现解码补丁 flags 后的 prototype 流 = raw | 522/522 |
| 本实现拒绝未补丁 prototype 流（flags → FORMAT，记录 flag 差异） | 522/522 |

因此 `{2,4}` 的 alpha 块顺序、A 行左值、RUN/DIFF2/DIFF4/RAW 决策和 payload 打包与 prototype 完全一致；差异只在实验 flags 字。

### 2.3 `{2,4,5}` 与独立 Python 参考

- **关系检查**（1,386 例 = 1,296 矩阵 + 90 语料）：{2,4}→{2,4,5}、{2,3,4}→{2,3,4,5}、{2,3,4,5}→full 逐块对照，只有「低策略 RAW → 高新启用档位 DIFF5/DIFF6」允许不同，其余块 tag 与 payload 完全相同；`raw_to_diff5=54,552`、`raw_to_diff6=7,752`、共省 `358,320 B`，且每例满足 `bytes_saved == 6×T5 + 4×T6`；DIFF5 残差范围 [-16,15]、DIFF6 [-32,31] 均检查。
- **独立 Python 参考**：`alpha_ref.py` 重新实现头/几何/块顺序/位打包/选档；对 dump 的每条流同时执行独立 encode（与 C++ 流逐字节比较）与独立 decode（与 raw 逐字节比较）。[results/ref_check_test.json](results/ref_check_test.json)：**132/132** encode 字节相等、**132/132** decode raw 相等；[results/ref_check_corpus.json](results/ref_check_corpus.json)：**90/90** encode 字节相等、**90/90** decode raw 相等；合计 **222/222 + 222/222，0 failures**。语料 dump 的 90 条流覆盖 15 项 × 3 alpha 布局 × 2 策略；矩阵 dump 覆盖 11 尺寸（含 1×1、7×5、33×3、47×7） × 6 布局 × 2 策略。
- 说明：prototype 只有 `{2,4}` 语义；`{2,4,5}` 的互操作证据来自「与 prototype 逐字节一致的 {2,4} + 逐块 RAW→DIFF5 关系 + 独立 Python 编解码全等」，不是第二份 C 实现。

## 3. 语料、alpha 码率成本与 QOI/QOY 基线

语料：`data/round3` 15 个 alpha 项 = 8 个 `real_system_asset` + 7 个 `synthetic`，合计 6,839,496 px；alpha 像素加权 64.76% 全透明（A=0）、15.61% 全不透明（A=255）、19.62% 部分透明；逐项很分散（`real_icon_splash` 94.7% 透明，`real_ui_card_paused` 99.6% 不透明，`syn_alpha_ramp` 99.99% 连续部分透明）。

### 3.1 逐项 bpp 与 alpha 成本（32 B 头计入；`2_4`/`2_4_5` 均含）

| item | 尺寸 | A=0% | A=255% | 部分% | QOI RGBA | RGBA32 `{2,4}` | RGBA32 `{2,4,5}` | alpha 增量（vs RGB-only） | YUVA `{2,4,5}` | I420 `{2,4,5}` | alpha 增量（vs I420） | QOY I420（flattened，无 alpha） | RGBA/QOI | YUVA/QOY |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_answer | 96×96 | 77.2 | 17.1 | 5.7 | 2.599 | 7.087 | 7.087 | +4.559 | 11.925 | 7.366 | +4.559 | 2.580 | 2.73 | 4.62 |
| real_icon_ignore | 96×96 | 78.6 | 13.6 | 7.7 | 2.520 | 6.917 | 6.875 | +4.347 | 11.649 | 7.302 | +4.347 | 2.477 | 2.73 | 4.70 |
| real_icon_ribbon | 256×256 | 72.9 | 24.7 | 2.4 | 1.022 | 6.025 | 6.021 | +2.694 | 7.834 | 5.140 | +2.694 | 1.101 | 5.89 | 7.12 |
| real_icon_family | 256×256 | 75.2 | 22.0 | 2.8 | 1.091 | 9.466 | 9.420 | +3.041 | 8.918 | 5.877 | +3.041 | 1.243 | 8.64 | 7.17 |
| real_icon_tinytile | 284×284 | 61.7 | 15.7 | 22.5 | 3.907 | 8.373 | 8.351 | +1.907 | 6.011 | 4.105 | +1.907 | 1.227 | 2.14 | 4.90 |
| real_icon_splash | 2480×1200 | 94.7 | 3.6 | 1.7 | 0.486 | 2.519 | 2.516 | +0.586 | 1.653 | 1.067 | +0.586 | 0.130 | 5.18 | 12.75 |
| real_icon_icecream | 1080×1080 | 52.4 | 46.5 | 1.1 | 2.605 | 5.898 | 5.731 | +0.795 | 3.469 | 2.674 | +0.795 | 1.236 | 2.20 | 2.81 |
| real_ui_card_paused | 414×260 | 0.0 | 99.6 | 0.4 | 9.725 | 15.366 | 14.648 | +0.832 | 8.020 | 7.188 | +0.832 | 3.989 | 1.51 | 2.01 |
| syn_text_strip_aa | 1536×384 | 81.5 | 4.7 | 13.8 | 1.410 | 6.672 | 6.342 | +1.812 | 4.578 | 2.766 | +1.812 | 1.191 | 4.50 | 3.84 |
| syn_alpha_ramp | 1024×512 | 0.0 | 0.0 | 100.0 | 13.604 | 9.994 | 9.963 | +2.550 | 6.143 | 3.593 | +2.550 | 2.851 | 0.73 | 2.15 |
| syn_alpha_radial | 768×768 | 8.6 | 0.0 | 91.4 | 13.274 | 7.580 | 7.558 | +2.094 | 5.135 | 3.041 | +2.094 | 2.228 | 0.57 | 2.31 |
| syn_sprite_flat | 512×512 | 46.8 | 37.9 | 15.3 | 0.647 | 10.412 | 10.002 | +1.644 | 7.036 | 5.392 | +1.644 | 1.150 | 15.46 | 6.12 |
| syn_icon_antialiased | 512×512 | 45.5 | 52.7 | 1.8 | 1.260 | 6.438 | 6.317 | +1.089 | 4.581 | 3.492 | +1.089 | 0.649 | 5.01 | 7.06 |
| syn_flat_transparent | 256×256 | 100.0 | 0.0 | 0.0 | 0.132 | 2.004 | 2.004 | +0.500 | 2.254 | 1.754 | +0.500 | 0.004 | 15.18 | 577.9 |
| syn_flat_semitransparent | 256×256 | 0.0 | 0.0 | 100.0 | 0.132 | 4.004 | 4.004 | +1.000 | 2.754 | 1.754 | +1.000 | 0.004 | 30.24 | 706.1 |

注：`QOY I420` 来自 corpus baseline 的 `i420`（由扁平化 RGB24 转换，**无 alpha**），仅供参照；`RGBA/QOI`、`YUVA/QOY` 为同项 bpp 比。`alpha 增量（vs RGB-only）` 用 `rgba32.raw` 去掉 A 后作为 alpha=0 RGB24 编码，RGB 样本完全相同，是纯 alpha 通道成本；`alpha 增量（vs I420）` 的 `i420.raw` 与构造的 YUVA420P 的 Y/U/V 完全相同，也是纯 A 平面成本。

### 3.2 分组加权（pixel-weighted）

| 分组 | 策略 | RGBA32 bpp | RGB-only 对照 bpp | alpha +bpp（+%） | YUVA bpp | I420 对照 bpp | alpha +bpp（+%） | QOI RGBA bpp | RGBA/QOI | QOY I420 bpp | YUVA/QOY |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| all_alpha (15) | 2_4 | 5.308 | 4.160 | +1.148 (+27.6%) | 3.534 | 2.386 | +1.148 (+48.1%) | 3.267 | 1.625 | 0.956 | 3.696 |
| all_alpha (15) | 2_4_5 | 5.213 | 4.069 | +1.145 (+28.1%) | 3.502 | 2.357 | +1.145 (+48.6%) | 3.267 | 1.596 | 0.956 | 3.663 |
| real_system_asset (8) | 2_4_5 | 3.920 | 3.167 | +0.753 (+23.8%) | 2.596 | 1.843 | +0.753 (+40.9%) | 1.347 | 2.911 | 0.571 | 4.550 |
| synthetic (7) | 2_4_5 | 7.669 | 5.780 | +1.888 (+32.7%) | 5.223 | 3.335 | +1.888 (+56.6%) | 6.913 | 1.109 | 1.688 | 3.094 |

说明：`RGBA/QOI` 与 `YUVA/QOY` 的加权值被 2.98M px 的 `real_icon_splash` 主导（该单项 RGBA/QOI=5.18、YUVA/QOY=12.75）；逐项中位比 RGBA/QOI=4.50×、YUVA/QOY=4.90×。不能只看加权值。

### 3.3 alpha 成本与 `{2,4,5}` 收益的机制

- **A 通道成本与内容强相关**：`syn_flat_transparent`（A 全 0）每 16 样本 A 块都是 RUN（1 B 标签），每 16 px 恰好 1 B → **+0.500 bpp**；`syn_flat_semitransparent`（A 恒 128）每行首个块以 left=0 出发为 RAW（17 B），其余 15 块 RUN（15 B）→ 32 B/256 px = **+1.000 bpp**。行首左值 0 与常量 128 的差导致每行一次 RAW，是明显的可优化点（如对 A 行首引入上行预测/初始 left 策略，未在本轮实现）。
- **RGBA32**：A 是第 4 个 16 样本通道；alpha 增量 0.500–4.559 bpp。透明/稀疏内容 A 多为 RUN/RAW 平坦块，增量小（splash +0.586、icecream +0.795、ui_card +0.832）；部分透明的抗锯齿/图标 alpha 边缘变化大，增量大（answer/ignore +4.35–4.56、family +3.04、ribbon +2.69、text_strip +1.81）。
- **YUVA420P/NV12A**：A 与 Y 同几何，所以绝对增量（bpp）与 RGBA32 的 A 通道完全相同（+0.500–4.559）；但基准 I420 本身只有 2.357 bpp，相对增幅更大（+48.6%）。A 占 YUVA 码流 32.8%。
- **{2,4,5}**：只把原 `{2,4}` 下的 RAW 块换成 5-bit DIFF5（17→11 B，恰省 6 B/块），从不增大。全语料 RGBA32 省 **80,988 B**（4,538,140→4,457,152，−1.785%；T5 13,498 块），YUVA/NV12A 省 **27,138 B**（3,021,316→2,994,178，−0.898%；T5 4,523 块）。收益最大的项：`real_ui_card_paused` RGBA −0.718 bpp（−4.68%）、`syn_sprite_flat` −0.411（−3.94%）、`syn_text_strip_aa` −0.330（−4.95%）、`real_icon_icecream` −0.167（−2.83%）；`real_icon_answer`、`syn_flat_*` 无 T5、无收益。YUVA 侧最大为 `real_ui_card_paused` −0.467 bpp（−5.51%）、`syn_sprite_flat` −0.130、`syn_text_strip_aa` −0.035；`syn_alpha_radial` 无 T5。

### 3.4 与 QOI/QOY 基线及旧 rgb-route 参考

- **QOI RGBA32（corpus baseline，同一 rgba32.raw）**：总 2,792,912 B = 3.267 bpp；RGBA32 `{2,4,5}` 总 4,457,152 B = 5.213 bpp。逐项：块仅在 `syn_alpha_radial`（7.558 vs 13.274，0.57×）和 `syn_alpha_ramp`（9.963 vs 13.604，0.73×）更小；其余 13 项 QOI 更小，最差 `syn_flat_semitransparent` 30.2×、`syn_sprite_flat` 15.5×、`syn_flat_transparent` 15.2×、`real_icon_family` 8.64×；真实资产组加权 2.91×，合成组 1.11×（被 ramp/radial 拉低）。
- **QOY I420（flattened，无 alpha）**：总 817,402 B = 0.956 bpp；alpha=0 的 `i420` 在本题 15 项为 2.357 bpp（2.47× QOY），YUVA420P alpha=1 为 3.502 bpp（3.66× QOY）。注意这是「同一批扁平化 YUV + 无 alpha QOY」的下界参照，不是同格式 alpha 对照；QOY 没有 alpha 版本，不能声称同条件 QOY alpha 结果。
- **旧 rgb-route 参考（合成夹具，非本语料）**：`syn/sprite_256` QOI 1.219 bpp vs 块模型 2.354；`syn/icon_aa_128` 0.850 vs 5.467；`syn/text_strip_512` 1.839 vs 2.048；`syn/alpha_ramp_256` 33.128 vs 6.876；`alpha_4ch` 22.303 vs 12.053。**1.219 是旧 rgb-route QOI 的 sprite bpp，不是块 alpha 的结果**；本语料的 `syn_sprite_flat` 块 alpha 为 10.00 bpp、QOI 0.647 bpp，方向一致（稀疏/平色透明 → QOI 远胜；连续 alpha → 块胜），但夹具、码流头和实现都不同，数值不可直接对比。

## 4. 解码吞吐、P95 与 alpha=0 对照

### 4.1 轮次与环境

| round | generated_utc | loadavg 开始 | loadavg 结束 | 计时样本 | verify failures |
|---:|---|---|---|---:|---:|
| 1 | 2026-12-25T17:04:05Z | 5.25 4.87 3.49 | 5.23 4.87 3.49 | 5,250 | 0 |
| 2 | 2026-12-25T17:04:10Z | 5.23 4.87 3.49 | 5.13 4.86 3.50 | 5,250 | 0 |
| 3 | 2026-12-25T17:04:15Z | 5.13 4.86 3.50 | 5.12 4.86 3.51 | 5,250 | 0 |

- WSL2 x86-64，i9-9900K，GCC 16.2.1 `-O2` SSE2；`taskset -c 3` + 程序内 `sched_setaffinity` 到 CPU3（JSON `cpu_pinned=3`）；`CLOCK_MONOTONIC_RAW`；每流每项 3 warmup + 25 样本；每个样本解码后与 raw 逐字节 memcmp（15,750/15,750 通过；每流每项另做一次 scalar 解码校验 210/210 通过）。P95 为 25 个耗时的线性插值 95 分位。
- **并发负载**：正式三轮期间同机还有 dict-tiers / isa-opt 等第五轮工作流的测试与编译（loadavg 5.12–5.25），不是安静独占。绝对 MP/s 只作同轮同机相对比较；小图（96×96、256×256）的轮间噪声尤其大（例如同一 96×96 项 R1/R2/R3 可差 2×），逐项中位与同轮对照比更可信。
- 14 条流 = alpha=1 的 RGBA32/YUVA420P/NV12A × `{2,4}`/`{2,4,5}`（6 条）+ alpha=0 的 RGB24、`rgba_rgbonly`（rgba32 去 A 的 RGB24）、I420、NV12 × `{2,4}`/`{2,4,5}`（8 条）；YUVA420P = `i420.raw` + A，NV12A = `nv12.raw` + A，`rgba_rgbonly` = `rgba32.raw` 的 RGB 三通道。

### 4.2 加权/逐项中位吞吐与 P95（`results/summary.md` §3）

| stream | R1 加权 | R2 加权 | R3 加权 | R1 项中位 | R2 项中位 | R3 项中位 | 项中位 P95 ms R1/R2/R3 | 三轮均≥2G 项数 |
|---|---:|---:|---:|---:|---:|---:|---|---:|
| rgba32/2_4 | 1343 | 1362 | 1152 | 1769 | 1734 | 1386 | 0.1 / 0.1 / 0.2 | 0 |
| rgba32/2_4_5 | 1373 | 1333 | 1221 | 1776 | 1738 | 1461 | 0.2 / 0.1 / 0.2 | 5 |
| yuva420p/2_4 | 1527 | 1452 | 1386 | 2143 | 2248 | 2135 | 0.1 / 0.1 / 0.1 | 9 |
| yuva420p/2_4_5 | 1195 | 1490 | 1103 | 2131 | 3077 | 1749 | 0.1 / 0.2 / 0.2 | 5 |
| nv12a/2_4 | 1119 | 1107 | 1041 | 1986 | 3158 | 2152 | 0.2 / 0.1 / 0.1 | 6 |
| nv12a/2_4_5 | 925 | 1296 | 913 | 1905 | 2016 | 2328 | 0.3 / 0.2 / 0.1 | 7 |
| rgb24/2_4 | 846 | 845 | 658 | 743 | 1130 | 696 | 0.2 / 0.2 / 0.2 | 0 |
| rgb24/2_4_5 | 808 | 897 | 695 | 956 | 1020 | 872 | 0.3 / 0.3 / 0.4 | 0 |
| rgba_rgbonly/2_4 | 809 | 953 | 744 | 920 | 1043 | 778 | 0.3 / 0.2 / 0.2 | 0 |
| rgba_rgbonly/2_4_5 | 843 | 891 | 681 | 846 | 954 | 704 | 0.2 / 0.3 / 0.3 | 0 |
| i420/2_4 | 2110 | 2198 | 1770 | 5120 | 3277 | 3878 | 0.1 / 0.1 / 0.1 | 12 |
| i420/2_4_5 | 1711 | 2115 | 1533 | 3581 | 5080 | 3178 | 0.1 / 0.1 / 0.1 | 9 |
| nv12/2_4 | 1937 | 1991 | 1392 | 3308 | 2973 | 3500 | 0.1 / 0.0 / 0.1 | 9 |
| nv12/2_4_5 | 1639 | 1286 | 1316 | 3020 | 5120 | 3413 | 0.1 / 0.1 / 0.1 | 9 |

（单位 MP/s；加权 = Σpixels / Σ中位耗时；项中位 P95 为 15 项中位 P95 的中位数。）

代表性逐项（MP/s，R1/R2/R3；P95 为三轮中位，ms）：

| item | RGBA32 `{2,4,5}` | YUVA420P `{2,4,5}` | I420 `{2,4,5}` | RGBA32 P95 | YUVA P95 |
|---|---|---|---|---:|---:|
| real_icon_splash (2480×1200) | 1745/1620/1410 | 1162/1702/1271 | 2275/2584/1779 | 2.396 | 3.234 |
| real_icon_icecream (1080×1080) | 1255/1185/1045 | 771/797/581 | 773/1068/711 | 1.319 | 2.620 |
| real_ui_card_paused (414×260) | 938/1065/652 | 575/572/587 | 422/712/455 | 0.174 | 0.264 |
| syn_text_strip_aa (1536×384) | 1473/1637/1276 | 3945/4116/4002 | 4353/6482/5188 | 0.782 | 0.257 |
| syn_alpha_ramp (1024×512) | 774/789/860 | 1568/1538/1104 | 1878/2922/1861 | 0.916 | 0.653 |
| syn_alpha_radial (768×768) | 821/797/1054 | 1046/1654/960 | 2135/1891/2686 | 1.078 | 0.679 |
| syn_sprite_flat (512×512) | 1926/1886/1111 | 2548/3277/1749 | 5350/2972/3216 | 0.206 | 0.139 |
| syn_flat_transparent (256×256) | 2708/2719/2719 | 2939/4551/4551 | 4928/6827/6827 | 0.042 | 0.015 |

### 4.3 alpha 成本、对照与实现不对称

| 对照（`{2,4,5}`；加权比 alpha/control，R1/R2/R3；项中位比 R1） | all_alpha | real_system_asset | synthetic |
|---|---|---|---|
| YUVA420P / I420（同 YUV，+A 平面；干净的 alpha 代价） | 0.698 / 0.704 / 0.720；项中位 0.643 | 0.723 / 0.698 / 0.779；0.843 | 0.615 / 0.726 / 0.532；0.497 |
| NV12A / NV12（同 UV 交织，+A 平面） | 0.564 / 1.008 / 0.694；项中位 0.590 | 0.597 / 1.098 / 0.728；0.641 | 0.451 / 0.702 / 0.550；0.551 |
| RGBA32 / rgba_rgbonly（同 RGB 样本去 A；**受交织实现不对称影响**） | 1.628 / 1.497 / 1.792；项中位 1.915 | 1.857 / 1.586 / 1.713；1.989 | 1.314 / 1.367 / 1.926；1.896 |
| RGBA32 / rgb24（flattened 对照） | 1.699 / 1.487 / 1.755；1.909 | 1.745 / 1.594 / 1.764；1.850 | 1.635 / 1.330 / 1.740；1.973 |

- **YUVA/I420**：12/15 项三轮均更慢、0 项更快；alpha 增加 4 个 A 块/组（6→10 块，块数 +67%，但 A 多为 RUN/RAW），实测加权吞吐为 I420 的 **0.70–0.72×**（约慢 28–30%），项中位比 0.643。这是最可信的 alpha 解码成本。
- **NV12A/NV12**：9/15 项三轮均更慢、0 项更快；R2 加权比 1.008 是异常（同轮 nv12 加权仅 1.29 G，受并发抖动），相邻轮 0.56/0.69 与项中位 0.59 更可信。NV12A 仍有额外交织/取样开销，alpha 代价与 YUVA 同量级。
- **RGBA32 / RGB-only 的 1.50–1.79× 是假象，不是 alpha 免费**：RGBA32 的 4 通道写出使用 SSE2 解包（4 次 16 B load + 8 次 unpack + 4 次 store），而 RGB24 对照使用 32-bit 打包标量交织（每 4 px 12 次 32-bit 写）；两者不是同一实现努力。RGBA32 的绝对吞吐（加权 1.15–1.37 G）是真实的；但按块数 4/3、输出字节 4/3 估算，若交织成本相同，RGBA32 应比 RGB24 慢约 20–30%，而不是快 1.5–1.8×。本报告不把 RGBA/RGB 比值当作 alpha 代价；把它列为实现细节与后续优化目标（给 RGB24 补 SSE2/SSSE3 交织或统一 RGBA/RGB 交织）。
- **`{2,4,5}` 对解码速度**：项中位速度比（2_4_5/2_4）RGBA32 1.072、YUVA 0.921、NV12A 0.949；加权比 RGBA 1.02/0.98/1.06、YUVA 0.78/1.03/0.80、NV12A 0.83/1.17/0.88，方向不一致，负载噪声（同一 2_4 流轮间可差 ±20–30%）下不能得出「2_4_5 必然更慢」的结论；码率收益确定（§3.3），速度没有一致显著回退。
- **P95**：`real_icon_splash`（2.98M px）RGBA32 `{2,4,5}` P95 2.03–3.20 ms、YUVA `{2,4,5}` 3.10–3.66 ms（`{2,4}` 为 2.50–2.97 ms）；`real_icon_icecream` RGBA `{2,4,5}` 1.26–1.82 ms、YUVA `{2,4,5}` 2.16–3.51 ms（`{2,4}` 1.61–2.25 ms）；`real_ui_card_paused` 0.12–0.28 ms；小图 0.004–0.06 ms，受计时粒度与调度噪声主导。逐项 min/max/median/P95 与 25 个原始 ns 在 [results/throughput.csv](results/throughput.csv)、[round1.json](results/round1.json)、[round2.json](results/round2.json)、[round3.json](results/round3.json)；P95 只作量级参考。
- **6–7 bpp + 三轮均 ≥2G 判据**：该判据是第三轮为 1024² photo/YUV 定义的固定目标，**不适用于 alpha 语料**。描述性计数：RGBA32 有 4 项落在 6–7 bpp 带，`{2,4,5}` 有 5 项三轮均 ≥2G（均为小图；其中 96×96 的 `real_icon_ignore` 恰同时满足，纯属小工作集与噪声，不能当 alpha 验收）；YUVA 有 2 项在带内、9/5 项三轮≥2G；完整表见 [results/summary.md](results/summary.md) §6 与 [results/streams.csv](results/streams.csv) 的 `ge2g_rounds`/`bpp_in_6_7`。

## 5. 可用性判断与后续建议

1. **RGBA32 alpha 可用，但不建议块模式独占透明 UI/图标。** 相对 QOI，13/15 项更差、逐项中位 4.50×；只有连续半透明（`syn_alpha_radial` 0.57×、`syn_alpha_ramp` 0.73×）块胜。若产品范围包含透明图标/文字/截图，沿用 rgb-route 建议：QOI 兼容像素模式或帧级选择；若 QOI Next 仅保留块，必须把「RGBA alpha 仅对连续 alpha 内容适用」写进格式/选择策略。
2. **YUVA420P alpha 功能完成，可作实验基线与后续 YUV alpha 工作起点；当前数据不支持把它当效率卖点。** 3.502 bpp 加权、alpha 使 bpp +48.6%、解码慢约 30%；对 QOY（无 alpha、flattened）3.66× 加权，且 YUV 块本身已 2.47× QOY。`{2,4,5}` 在 YUVA 上仅省 0.9%，收益有限；可保留 `{2,4}` 或 `{2,4,5}`，两者码流关系已验证。
3. **A 平面行首成本与 A 预测值得下一轮试验**：A 使用 LEFT、行首 left=0；常量 128 半透明 A 每行首块 RAW 17 B → 1.0 bpp（全 0 A 仅 0.5 bpp）。A 的下行/渐变（`syn_alpha_ramp`、`syn_alpha_radial`）在 LEFT 下残差为 0/小幅，但每行重置仍花一次 RAW/RUN；可评估「A 行首参考上行」、把现有 `pred420` 扩展到 A 下行、或专门的 alpha 2D 预测（prototype 中 pred420 只作用于 Y 下行）。本轮未改原型预测器，以免扩大验证面。
4. **下一步验证缺口**：需要真实桌面/App UI 截图、真实图标/文字 PNG 与视频 alpha 素材（当前 8 个真实资产 + 7 个合成，覆盖有限）；QOI/QOY 的编码/解码速度未在本轮重测（只引用 corpus baseline bpp）；`{2,4,5}` 的 alpha 速度需安静主机复测；其它 alpha 布局（RGBA/BGRA/ARGB 排列、4:4:4/4:2:2 alpha、packed alpha）未支持/未测；alpha 不支持 2D 预测、Slice、字典、变换（仍为 lean 子集）。

## 6. 局限与未解决项

- **YUVA420P/NV12A 是构造帧**：YUV 取自 corpus 的 `i420.raw`/`nv12.raw`（由扁平化 RGB24 转换），A 取自 `rgba32.raw` 的直通 alpha；这是「扁平化 YUV + 原 alpha」的有效合成，不是真实 YUVA 采集，也不是 rgba32 的 RGB 通道直接转 YUV（所以 YUVA 的 RGB 颜色是扁平化后的）。它使 `YUVA vs I420` 的 alpha 成本控制最干净，但不能代表真实 alpha 视频分布。
- **负载/硬件**：正式三轮 loadavg 5.12–5.25（其它第五轮工作流并发；不是安静独占）；仅 i9-9900K WSL2、GCC 16.2.1 `-O2` SSE2；未测 AVX2/SSSE3/ARM/GPU；未锁频/隔离；小图吞吐噪声大，逐项结果只作同轮参考。P95 仅 25 样本线性插值，受宿主抖动影响。
- **基线口径**：QOI/QOY bpp 引用 corpus baseline（参考编码器；QOI 含自身 14 B 头/8 B 尾，QOY 为 I420 参考编码器），与候选 32 B 头不完全同口径，只作数值参照；**QOY 无 alpha**，YUVA/QOY 不是同格式等价比较。旧 rgb-route 的数字来自不同夹具与旧块模型，只作方向性参照。
- **速度对照不对称**：RGBA32 使用 SSE2 4 通道交织，RGB24 对照用 32-bit 打包标量交织；RGBA vs RGB-only 的 1.5–1.8× 不能解读为 alpha 成本；已用 YUVA/I420、NV12A/NV12 作干净对照。RGB24 交织在本次 alpha 头文件中做了 32-bit 打包优化（码流/输出不变，alpha=0 编码仍与 lean-hot 逐字节相同），因此 alpha=0 的 RGB24 解码速度不代表 lean-hot 原版速度。
- **互操作边界**：prototype 只支持 `{2,4}`；`{2,4,5}` 由独立 Python 参考（222 条流全等）与与 prototype 一致的 `{2,4}` + 逐块 RAW→DIFF5 关系证明；没有第二份 C 参考或规范级互操作。prototype flags 与 lean-alpha flags 不同；YUVA420P 与 NV12A 共用 header（model1/sampling2/alpha1），同一码流可被两者按各自平面布局解出（prototype 的 format 校验也仅检查 model/sampling/alpha）；这是设计属性，调用方须按预期布局传递正确目标平面。
- **未覆盖**：alpha=0 的 4:4:4/4:2:2、packed alpha、10/12-bit、HDR、多个 alpha 排列、Slice、字典、RGB 变换、raw_skip、long_match、tag_group、2D alpha 预测均不在本轮实现/验证范围；没有真实 UI 截图/视频帧/相机 alpha；没有 in-place、线程并发解码、编码速度与多轮安静复测。
- **测试规模**：矩阵 24 尺寸 × 3 图案是采样而非穷举；截断 12,774 条是对 7 个尺寸×3 alpha 布局×2 策略的全前缀，不是所有矩阵流；变异为每字节 1 bit（1,314 例），非全位组合；未运行 ASan/UBSan（本实现用显式边界检查+前缀截断/变异覆盖）；`{2,4,5}` 关系只在矩阵+15 语料上检查。

## 7. 复现与产物

```bash
# 在 WSL 仓库根：
bash research/qoi-next/alpha/run_all.sh
# 分步：
bash research/qoi-next/alpha/build.sh -O2 all
taskset -c 3 bin/qoi-next-research/build-alpha/alpha_codec_test \
  --root "$PWD" --items research/qoi-next/alpha/items_alpha.tsv \
  --out research/qoi-next/alpha/results/verification.json \
  --dump-ref bin/qoi-next-research/build-alpha/ref_dump
QNA_BUILD_DIR=$PWD/bin/qoi-next-research/build-alpha/varScalar \
  bash research/qoi-next/alpha/build.sh "-O2 -DQN_LEAN_NO_SIMD" test
taskset -c 3 bin/qoi-next-research/build-alpha/varScalar/alpha_codec_test \
  --root "$PWD" --items research/qoi-next/alpha/items_alpha.tsv \
  --out research/qoi-next/alpha/results/verification_scalar.json
# 三轮（round1 额外 dump 语料流供 Python 参考）：
taskset -c 3 bin/qoi-next-research/build-alpha/alpha_bench \
  --root "$PWD" --items research/qoi-next/alpha/items_alpha.tsv \
  --cpu 3 --round 1 --samples 25 --warmup 3 \
  --dump-dir bin/qoi-next-research/build-alpha/ref_corpus \
  --out research/qoi-next/alpha/results/round1.json
# round2/3 去掉 --dump-dir，其余相同。
python3 research/qoi-next/alpha/alpha_ref.py --manifest bin/qoi-next-research/build-alpha/ref_dump/ref_manifest.tsv --out research/qoi-next/alpha/results/ref_check_test.json
python3 research/qoi-next/alpha/alpha_ref.py --manifest bin/qoi-next-research/build-alpha/ref_corpus/ref_manifest.tsv --out research/qoi-next/alpha/results/ref_check_corpus.json
python3 research/qoi-next/alpha/summarize_alpha.py
```

主要产物：

| 路径 | 内容 |
|---|---|
| [results/verification.json](results/verification.json) / `results/verification.log` | SIMD 构建 93,954 checks / 0 failures；proto 522/522；关系 1,386 例；语料 15 项 |
| [results/verification_scalar.json](results/verification_scalar.json) / `results/verification_scalar.log` | 仅标量构建 93,954 / 0 |
| [results/ref_check_test.json](results/ref_check_test.json) / [ref_check_corpus.json](results/ref_check_corpus.json) | 独立 Python 参考 132 + 90 条流全等；0 failures |
| [results/round1.json](results/round1.json)、[round2.json](results/round2.json)、[round3.json](results/round3.json) 与 `.log` | 每轮 14 流 × 15 项 × 25 样本原始 ns、tags、loadavg、核对 |
| [results/streams.csv](results/streams.csv) | 210 行：逐项逐流 bytes/bpp/tag 计数/QOI-QOY 参照/各轮 MP/s/P95 |
| [results/throughput.csv](results/throughput.csv) | 630 行：逐轮逐项 median/P95/min/max/MP/s/loadavg |
| [results/alpha_cost.csv](results/alpha_cost.csv) | 15 行：逐项 alpha 增量、QOI/QOY 与比值 |
| [results/policy_gain.csv](results/policy_gain.csv) | 105 行：逐项逐布局 {2,4}→{2,4,5} bytes/T5/速度比 |
| [results/group_summary.csv](results/group_summary.csv)、[summary.json](results/summary.json)、[summary.md](results/summary.md) | 分组加权、alpha 成本、判定计数、自动生成表 |
| [results/ENV.txt](results/ENV.txt) | 环境、负载、源码/二进制 SHA-256 |
| `bin/qoi-next-research/build-alpha/` | `alpha_codec_test`、`alpha_bench`、`varScalar/alpha_codec_test`、`qoi_next_proto.o`、`ref_dump/`（132 例）、`ref_corpus/`（90 条流 + 45 个构造 raw，19 MB）、编译日志 |

源码 SHA-256（完整见 ENV）：`qn_alpha_decode.hpp 7713f3ee…`、`qn_alpha_encode.hpp 43d45ad0…`、`alpha_scan.hpp a9ebf027…`、`alpha_codec_test.cpp a86d0b1a…`、`alpha_bench.cpp f01acbfb…`、`alpha_ref.py 6c248237…`；prototype `qoi_next_proto.c 9dcd57d4…` 未改；lean-hot 参照 `qn_lean_decode.hpp 7306989d…`、`qn_lean_encode.hpp 12c4b58b…` 未改。
