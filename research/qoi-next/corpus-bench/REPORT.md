# QOI Next 第四轮：37 项扩展语料同范围复测（corpus-bench）

对应共享任务 `task-20`、时间线 `tree-e2c8932445f9bd14`。写入范围仅 `research/qoi-next/corpus-bench/`、`bin/qoi-next-research/build-corpus-bench/` 与 ignored 的 `bin/qoi-next-research/data/round3/`；未修改 `lean-tiers/` 或其他工作流目录，未执行 git add/commit/stage。完整逐项表见 [results/summary.md](results/summary.md) 与同目录 CSV/JSON；本报告给出核心结论、判据判定、异常与局限。

## 0. 结论摘要

- **覆盖范围**：37 项语料中 22 个不透明项完整覆盖 RGB24、I420、NV12 × `{2,4}`、`{2,4,5}`，共 **132 条码流**。15 个 alpha 项未覆盖：当前 lean 编解码固定 `alpha=0`，不能编码 RGBA32；只在附录给出把语料中已扁平化到 RGB(32,36,43) 的 RGB24/I420/NV12 文件当普通输入测得的诊断数据（90 条流，单轮 25 样本），并全部标注 `diagnostic_flattened_alpha`，**不是 alpha 无损结果**。
- **正确性**：**4,136 checks / 0 failures**（132 条流各 31 项，加 44 项 NV12↔I420 码流相等）；与 corpus `tiers.csv` 的 `2_4`/`2_4_5` E2b 模型及 `baseline.csv` 尾块逐项一致 **1,584 项 / 0 不一致**（模型字段 1,320 + 尾块 264）。三轮共 **9,900** 个计时样本均在计时后逐字节 `memcmp` 通过；6 个奇宽/奇高项与 6400×4000 最大项均通过容量、尾块与往返核对。
- **码率**：`{2,4,5}` 在 **63/66** 条流减少字节，**0 条增加**；仅 `real_flat_blue` 的 3 个布局无 T5、无收益。全不透明项像素加权 bpp：RGB24 **9.0768→8.7025（−4.12%）**，I420/NV12 **3.6940→3.5596（−3.64%）**。真实壁纸 RGB24 −4.15%、I420 −3.65%；4 个合成不透明项 RGB24 −2.35%、I420 −2.81%；单张游戏角色截图 −4.86%/−5.07%。单流最大收益 `real_silk_dark/rgb24` −9.55%（13.028→11.784 bpp），最大 I420 收益 `real_land_mountains/i420` −7.41%。合计节省 **12,367,464 B**，对应 **2,061,244** 个 T5 块，每块恰省 6 B（全部 66 条流均满足 `bytes_saved == 6×T5`）。
- **与 QOI/QOY 基线差距**：`{2,4,5}` 下真实壁纸 I420 加权为 QOY 的 **1.32×**（3.593 对 2.722 bpp；逐项中位 3.277 对 2.660），RGB24 为 QOI 的 **1.81×**（8.843 对 4.890）；4 个合成 UI/代码/图表 I420 为 QOY 的 **3.35×**（2.594 对 0.774），RGB24 为 QOI 的 **5.67×**（4.875 对 0.859）。块路线相对 QOI/QOY 仍明显偏大。
- **判据（6–7 bpp 且三轮中位均 ≥2,000 MP/s）**：`{2,4,5}` 与 `{2,4}` **均无流达标**。`{2,4,5}` 只有 2 条流落在 6–7 bpp 带内，均为 RGB24（`real_glow_purple` 6.796、`real_paper_pale_blue` 6.736），吞吐仅 0.49–0.53 G MP/s；22/22 I420 与 22/22 NV12 全部低于 6 bpp（压缩率好于目标带，不是码率回退）；66 条流中**没有任何一轮**达到 2 G。`{2,4}` 有 4 条在带内（`real_land_lake_forest` I420/NV12 6.0556，约 1.66–1.74 G；两张 RGB24 约 0.50–0.55 G），同样不达标；它的 2 条三轮均 ≥2 G 的流均低于 6 bpp（`syn_ui_code_editor_dark/nv12` 1.8755 bpp、`syn_chart_vector/i420` 3.6869 bpp）。若放宽成「bpp ≤ 7 且三轮均 ≥2 G」，`{2,4}` 为 2/66、`{2,4,5}` 为 0/66。
- **吞吐回退**：同轮同实现下，`{2,4,5}` 相对 `{2,4}` 有 **57/66** 条流三轮均更慢、**1/66** 三轮均更快（`real_silk_light/nv12`，1.008–1.118×，其 bpp 仅 −0.14%）、**8/66** 混合；66 条流的中位速度比 **0.905**；最差 `syn_chart_vector/i420` 0.669、`real_ribbon_oddh/i420` 0.757、`real_shot_game_character/i420` 0.785。全不透明项像素加权 MP/s 比：RGB24 0.951–0.959、I420 0.848–0.866、NV12 0.913–0.922。三轮 loadavg 为 2.99–3.25（CPU3，共享宿主并发编译/基准），绝对 MP/s 低于 lean-tiers 安静 photo 1024² 的 2.5–2.7 G，与 lean-tiers 并发负载下 `win_img28` 420 的 1.40–1.49 G 同量级；4K 真实壁纸 I420/NV12 逐项中位多数为 1.4–1.7 G。
- **低负载补充复测**：在宿主短暂空闲时追加 `quiet_retest.sh` 三轮（loadavg 轮 1 启动 0.69、随后回升至 2.18–2.23，仍非完全独占安静）。结论未变：`{2,4,5}` 仍无任何流任一轮 ≥2 G、0 达标；`{2,4}` 仅 1 条流三轮 ≥2 G（`syn_ui_dashboard_dark/nv12`，2.346 bpp、2012.58/2029.60/2147.33 MP/s，低于 6 bpp）、0 达标；`{2,4,5}` 相对 `{2,4}` 的逐项中位速度比中位 0.9016，64/66 三轮均慢、2 混合、0 三轮均快。4K 真实壁纸 `{2,4,5}` 逐项中位仍约 1.4–1.5 G（I420）与 1.45–1.55 G（NV12），没有达到 2 G 的迹象。详见 §6.5。
- **异常**：6 个奇宽/奇高不透明项不满足 420 快路径条件 `W%32==0 && H偶`，整帧走通用路径，吞吐下降约 2–4 倍（例如 `real_ribbon_oddh/i420` 的 `{2,4}` 中位 1,053 MP/s，对同族偶数项 `real_ribbon_orange` 1,653；`real_paper_grey_oddw` 531；两个 `real_silk_*` 464–519）；这些项的 4K P95 达到约 14–30 ms。`real_ribbon_oddh` 没有短尾块，仅因奇高同样走慢路径。RGB24 解码逐项中位约 0.47–0.60 G MP/s；全不透明加权按原始输入字节计为 1.46–1.53 GB/s，与 I420/NV12 的 1.54–1.62 GB/s 同量级（RGB24 每像素 3 B，MP/s 只有 YUV 的约 1/3）。
- **素材缺口**：没有真实桌面/App UI 截图、没有本地视频帧、没有真人像/实拍；4 张 UI/代码/图表均为确定性合成图，唯一用户截图是白底二次元游戏角色，8 个真实系统资产全为 alpha 项而未覆盖无损 alpha。不能把本报告的合成 UI 或扁平化附录外推为真实屏幕/alpha 结论。

## 1. 任务、范围与测量对象

任务要求对 37 项扩展语料的全部不透明项，在同一实现、同一编译参数下比较 `{2,4}` 与 `{2,4,5}`：三种布局 RGB24、I420、NV12 的码流 bpp、解码 MP/s 与 P95；核对容量、尾块与正确性；按内容类别汇总，记录哪些素材/布局达到或未达到「6–7 bpp 且 ≥2 G MP/s」判据，以及 `{2,4,5}` 相对 `{2,4}` 的收益与回退。

本报告仅使用 lean-tiers 的 `{2,4}` 与 `{2,4,5}` 两种策略，不包含 `{2,3,4}`、`{2,3,4,5}`、完整档位、共享标签 N=6、strict 字典、hotpath 内联后的 lean-hot 实现或任何 CUDA 路径；这些工作流的结论不能由本报告替代。码流是实验码流，不是冻结格式。

写入的文件：`research/qoi-next/corpus-bench/`（`corpus_bench.cpp`、`prepare_items.py`、`verify_corpus.py`、`summarize_bench.py`、`run_all.sh`、`vendor/` 两份复制头文件、`results/`、本报告与 `progress.md`）；`bin/qoi-next-research/build-corpus-bench/`（可执行、`items.tsv`、`meta.txt` 与日志）；`bin/qoi-next-research/data/round3/`（Windows 重建的 126 个 raw、manifest、dataset 等 ignored 数据）。

## 2. 语料重建与核对

在 Windows 仓库根运行 `python -B research/qoi-next/corpus/build_corpus.py`（Python 3.10.11、Pillow 11.0.0、numpy 1.26.3），全部 37 项重建约 20 秒。核对结果：

- `manifest.json` SHA-256 为 `b562c0e517924d4a995de1765c54becbf3417657cdaf9a4f09d35671e09f1cff`，`dataset.tsv` SHA-256 为 `22169bd3a9e6845329d3d86ce92899a558a1cb6b3c054f026a80333a405e187f`，与 [corpus/REPORT.md](../corpus/REPORT.md) 的锁定值一致。
- 37 项＝17 张真实系统壁纸 + 1 张用户截图（非 UI）+ 8 个真实系统透明 PNG 资产 + 11 个确定性合成项；其中 **22 项不透明、15 项带 alpha**。总像素 160,719,944；126 个 raw 文件，共 **991,692,560 B**；`dataset.tsv` 89 个数据行（37×rgb24/i420 + 15×rgba32）。
- `verify_corpus.py` 对 126 个 raw 逐个核对存在性、字节数与 SHA-256，**12 项检查 / 0 失败**（见 `results/corpus_rebuild_check.json`）。`research/qoi-next/corpus/__pycache__` 是首次 Windows 运行的副产物，已删除；未改 corpus 目录其他内容。
- 不透明 22 项＝17 real_wallpaper + 1 real_screenshot + 4 synthetic（合成浅/深色仪表盘、深色代码编辑器、矢量图表）；15 个 alpha 项＝8 real_system_asset + 7 synthetic alpha，全部被 lean 编解码拒绝在无损范围外。
- 6 个奇宽/奇高不透明项：`real_shot_game_character` 891×800、`real_ribbon_oddh` 3840×2401、`real_ribbon_oddw` 3839×2400、`real_paper_grey_oddw` 3841×2400、`real_silk_dark` 与 `real_silk_light` 2736×1539。最大项 `real_land_sunset_hires` 为 6400×4000。
- alpha 项的 RGB24/I420/NV12 是外部预处理时把直通 alpha 合成到 RGB(32,36,43) 后的扁平化数据；其 RGBA32 主数据未进入本报告主结果。I420 与 NV12 来自同一 Y/U/V 样本：Y 相同，UV 仅交错方式不同。

## 3. 实现与测量口径

### 3.1 实现（未修改 lean-tiers）

把 `research/qoi-next/lean-tiers/qn_lean_decode.hpp` 与 `qn_lean_encode.hpp` 原样复制到 `research/qoi-next/corpus-bench/vendor/` 作为只读 include；复制件的 SHA-256 分别为 `b90884c536850281d56301eb923de5aeed379ef5db141d4bc3765df65140b6ed` 与 `12c4b58be98f3ef2ae725b9bc0f1080221f92a619424431d483622845cb7241e`，与 lean-tiers 原文件相同。未改 lean-tiers 任何文件。

两种策略共享同一套模板实现，固定子集：`alpha=0`、LEFT 预测、无字典、单 Slice、16 样本块、32 B 头、保留 RUN 与 RAW、I420/NV12 按 32×2 扫描组、RGB24 按行内 16 像素组分别编码 R/G/B 通道块；短尾块（长度 <16 样本）直接存原值、不带标签。`total_tags` 在写第一个载荷字节前由几何预计算并写入头部，编码严格顺序追加。

| 策略 | 启用标签 | mask | flags（偏移 16） | 解码静态表 |
|---|---|---:|---:|---:|
| `{2,4}` | RUN、DIFF2、DIFF4、RAW | 0x05 | 23556 | 1,024 B |
| `{2,4,5}` | RUN、DIFF2、DIFF4、DIFF5、RAW | 0x0D | 56324 | 3,072 B |

标签值：RUN=0x00、DIFF2=0x01、DIFF4=0x02、RAW=0x03、DIFF5=0x07；b 位档位每个样本存低 b 位补码，16 样本按 `i*b` LSB-first 打包；完整块决策为 RUN → 最小可行已启用档位 → RAW，短尾原值。表来自 lean-tiers 的码流定义，本工具通过独立 tag 扫描器逐块核对。

### 3.2 工具与计时约定

- `corpus_bench.cpp --mode check`：对全部 22 个不透明项 × rgb24/i420/nv12 × 2 策略做完整正确性、容量与错误路径检查，输出 `results/verification.json`。
- `corpus_bench.cpp --mode bench`：每轮对每项加载三份 raw，预编码两策略码流并做标量/SIMD 往返验证；然后对 6 个算子（3 布局 × 2 策略）计时。**每次调用解码一次整帧**，`CLOCK_MONOTONIC_RAW` 只包住 `decode_frame`；计时后立即 `memcmp` 校验输出等于原 raw，失败则退出非零。预热为所有算子轮流 3 遍，随后 25 个样本按 `(sample + op_index) % 6` 轮转顺序，缓冲按项复用、不做 cache flush。
- 程序用 `taskset -c 3` 启动并在进程内 `sched_setaffinity` 绑到 CPU3；每轮与每项记录 `/proc/loadavg`。三轮分别为 `--round 1/2/3 --samples 25 --warmup 3 --cpu 3`，输出 `results/bench_round{1,2,3}.json`，内含每个算子的 25 个原始耗时（ns）。
- 构建：`g++ 16.2.1`，`-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter`，SSE2 基线（无 `-march`/`-mavx2`），默认 `QNL_SIMD_LAYOUT=2`；环境 WSL2 Linux 6.18.58.1，Intel Core i9-9900K @ 3.60 GHz，16 逻辑核。
- 指标：`bpp = 8 × stream_bytes / (W×H)`，**含 32 B 头**；`MP/s = W×H / median_ns / 1e6`；P95 为 25 个单次耗时的线性插值 95 分位（单位 µs）。分组加权 bpp＝Σstream_bytes×8/Σpixels；加权 MP/s＝Σpixels/Σmedian_ns；同时报告逐项中位（每组 n 项）以减轻大图像素主导。

| 轮 | samples | warmup | pinned CPU | loadavg 开始 | loadavg 结束 |
|---:|---:|---:|---:|---|---|
| 1 | 25 | 3 | 3 | 2.99 1.85 0.92 2/716 1890354 | 2.93 2.03 1.05 4/727 1890583 |
| 2 | 25 | 3 | 3 | 2.93 2.03 1.05 4/727 1890585 | 3.14 2.37 1.25 2/718 1890851 |
| 3 | 25 | 3 | 3 | 3.14 2.37 1.25 2/718 1890853 | 3.25 2.58 1.42 2/720 1891141 |

正式三轮处于共享宿主的并发负载下（其它工作流同时在编译/基准）。它不是安静独占条件；因此绝对 MP/s 只适合作同轮同机相对比较，不应与 lean-tiers 安静 photo 1024² 数值直接混用。

## 4. 正确性、容量与尾块核对

### 4.1 汇总

| 核对项 | 数量 | 失败 |
|---|---:|---:|
| `--mode check` 每流结构/功能检查（132×31） | 4,092 | 0 |
| NV12 码流 == I420 码流（22 项×2 策略） | 44 | 0 |
| **check 总计** | **4,136** | **0** |
| 与 corpus `tiers.csv` 模型字段（payload bytes、RUN/T2..T6/RAW、T7=0、bpp_32h） | 1,320 | 0 |
| 与 corpus `baseline.csv` 尾块（tail_blocks、tail_samples；NV12 共用 I420 行） | 264 | 0 |
| C++ 中位/MP·s⁻¹ 与 Python 重算（132×3 轮×2 值） | 792 | 0 |
| 正式三轮计时样本（3×22×6×25）逐样本 memcmp | 9,900 | 0 |
| 正式三轮预热解码验证（3×22×6×3） | 1,188 | 0 |
| 正式三轮预编码标量+SIMD 往返（3×22×6×2） | 792 | 0 |
| alpha 扁平化诊断（15×3×2×25 样本、270 预热、180 往返） | 2,250 样本 | 0 |

每条码流的 31 项检查：raw 大小＝几何；编码状态 OK 且 `32 ≤ n ≤ encode_bound`；编码后 `[n, bound)` 的 0xA5 哨兵未被改写；头魔数 `QNXT`、version 1、model/sampling 与布局一致、alpha 字节 0、W/H 与输入一致、flags＝`stream_flags(mask)`、reserved 20–23 与 28–31 为 0、`total_tags == expected_full_tags`；重编码逐字节确定且相同；编码 `cap=bound−1` 与 `cap=out_size−1` 均返回 `DEC_ERR_CAPACITY`；独立 tag 扫描恰好走到载荷末尾；`full_blocks == expected_full_tags`；`tail_blocks/tail_samples` 与几何独立计算一致；各标签计数之和等于 full 块数；`{2,4}` 流中 T3/T5/T6=0、`{2,4,5}` 流中 T3/T6=0；标量解码与 SIMD 解码状态 OK 且逐字节等于 raw；`dst_size=raw_size−1` 返回 `DEC_ERR_CAPACITY`；31 B 前缀返回 `DEC_ERR_TRUNCATED`；流截短 1 B 被拒绝；末尾追加 1 B 被拒绝；篡改 `total_tags+1` 被拒绝；用另一策略解码返回 `DEC_ERR_FORMAT`；`W+1` 被拒绝。

### 4.2 标签计数与 E2b 模型逐项相等

对 132 条流逐项比较 `tiers.csv` 的 `2_4` 与 `2_4_5` 模型行（RGB24 用 `rgb24` 行，I420/NV12 用 `i420` 行）：实际 `payload_bytes == model.bytes`；实际 RUN、T2、T3、T4、T5、T6、RAW 计数逐项等于模型；模型 T7 为 0；`(model.bytes+32)×8/pixels` 与 `bpp` 一致；尾块与 `baseline.csv` 的 `tails`、`tail_samples` 一致。全部 **1,584 项 0 不一致**，其中模型字段 1,320、尾块 264。NV12 与 I420 对同一原始逻辑样本产生逐字节相同的码流（44/44 检查通过），因此两者 bpp 也逐项相同；它们分别验证平面与半平面读写路径。

### 4.3 尾块与奇尺寸覆盖

以下为 6 个奇宽/奇高不透明项的实际尾块（tail blocks / tail samples）；两策略与三布局的尾块数相同（标签/tier 不影响尾块），且全部与几何及 baseline 一致。括号内为触发慢路径的原因：

| item | 尺寸 | RGB24 尾块/样本 | I420 与 NV12 尾块/样本 | 备注 |
|---|---|---:|---:|---|
| real_shot_game_character | 891×800 | 2400 / 26400 | 1600 / 20000 | 奇宽 891；RGB24 每行 R/G/B 各 11 样本尾；色度 cw=446 尾 14 |
| real_ribbon_oddh | 3840×2401 | 0 / 0 | 0 / 0 | 奇高；无短尾块，但 H 奇使 420 走通用路径 |
| real_ribbon_oddw | 3839×2400 | 7200 / 108000 | 2400 / 36000 | 奇宽 3839；Y 每行 15 样本尾；色度 cw=1920 无尾 |
| real_paper_grey_oddw | 3841×2400 | 7200 / 7200 | 4800 / 4800 | 奇宽 3841；每行尾 1 样本（共 3 通道/行） |
| real_silk_dark | 2736×1539 | 0 / 0 | 1540 / 12320 | W%32=16、H 奇；色度 cw=1368 尾 8；无 Y 短尾也走慢路径 |
| real_silk_light | 2736×1539 | 0 / 0 | 1540 / 12320 | 同上 |

尾块实现把长度 <16 的块按有效长度存原值并更新 left；没有标签、不写字典。所有尾块项、奇数高度项以及 6400×4000 最大项均通过标量/SIMD 往返与容量检查。6400×4000 的 `{2,4,5}` 码流大小为 RGB24 26,576,024 B、I420/NV12 10,436,512 B（含 32 B 头），`{2,4}` 分别为 27,553,316 B 与 10,691,260 B；full 标签数 4,800,000（RGB24）与 2,400,000（420），均在 `encode_bound` 内。`real_flat_blue`（几乎全 RUN）通过了容量与标签核对；alpha 扁平化诊断的 90 条流也通过标签扫描与往返验证（未对 alpha 诊断做完整容量/错误路径检查）。

## 5. 码流大小（bpp）

### 5.1 按内容分组与 QOI/QOY 基线对照

表中 bpp 均含 32 B 头；QOI（RGB24）与 QOY（I420）是 corpus baseline 的参考编码器总字节折算，含各自格式头尾，口径与候选不同，只作数值参照。NV12 与 I420 的逻辑样本相同且逐字节同流，共用同一 bpp 与 QOY 参照。

| 分组 | n | 布局 | 2_4 加权 bpp | 2_4_5 加权 bpp | Δ% | QOI/QOY 加权 bpp | 2_4_5 逐项中位 | 参照逐项中位 | 加权/参照 |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|
| all_opaque | 22 | rgb24 | 9.0768 | 8.7025 | −4.12% | 4.7547 | 7.887 | 4.180 | 1.83× |
| all_opaque | 22 | i420 / nv12 | 3.6940 | 3.5596 | −3.64% | 2.6550 | 3.265 | 2.395 | 1.34× |
| real_wallpaper | 17 | rgb24 | 9.2260 | 8.8429 | −4.15% | 4.8897 | 8.506 | 4.975 | 1.81× |
| real_wallpaper | 17 | i420 / nv12 | 3.7290 | 3.5929 | −3.65% | 2.7224 | 3.277 | 2.660 | 1.32× |
| real_wallpaper_excl_flat | 16 | rgb24 | 9.3456 | 8.9564 | −4.16% | 4.9648 | 8.586 | 5.063 | 1.80× |
| real_wallpaper_excl_flat | 16 | i420 / nv12 | 3.7739 | 3.6357 | −3.66% | 2.7654 | 3.282 | 2.707 | 1.31× |
| real_screenshot（仅 1 项） | 1 | rgb24 | 5.9041 | 5.6170 | −4.86% | 3.2508 | 5.617 | 3.251 | 1.73× |
| real_screenshot（仅 1 项） | 1 | i420 / nv12 | 3.3919 | 3.2199 | −5.07% | 1.4540 | 3.220 | 1.454 | 2.21× |
| synthetic（4 项） | 4 | rgb24 | 4.9918 | 4.8747 | −2.35% | 0.8593 | 4.903 | 0.779 | 5.67× |
| synthetic（4 项） | 4 | i420 / nv12 | 2.6695 | 2.5944 | −2.81% | 0.7742 | 2.582 | 0.770 | 3.35× |

读法：加权 bpp 被 4K 壁纸像素主导，只作总量视角；逐项中位与下一节逐项表是主要证据。`real_wallpaper_excl_flat` 去掉 1920×1200 的纯平蓝色极端项，便于看常见壁纸。即使排除该项，真实壁纸 I420 仍约为 QOY 的 1.31 倍；合成 UI/代码/图表块路线约为 QOY 的 3.35 倍、RGB24 约为 QOI 的 5.67 倍——块内预测/多档位并没有改变屏幕类内容上 QOI/QOY 明显更小的事实。

### 5.2 逐项 bpp（全部 22 个不透明项）

| item | category | 尺寸 | RGB24 2_4→2_4_5（Δ%） | I420/NV12 2_4→2_4_5（Δ%） | QOI rgb24 | QOY i420 |
|---|---|---|---:|---:|---:|---:|
| real_land_lake_forest | natural_landscape | 3840×2400 | 14.875→14.048 (−5.56%) | 6.056→5.724 (−5.48%) | 9.160 | 4.689 |
| real_land_sunrise | natural_landscape | 3840×2400 | 11.515→11.162 (−3.06%) | 4.465→4.336 (−2.90%) | 6.656 | 3.694 |
| real_land_mountains | natural_landscape | 3840×2400 | 11.965→10.908 (−8.83%) | 4.499→4.166 (−7.41%) | 6.183 | 3.644 |
| real_land_sunset_hires | natural_landscape | 6400×4000 | 8.610→8.305 (−3.55%) | 3.341→3.261 (−2.38%) | 3.718 | 2.365 |
| real_shot_game_character | game_screenshot | 891×800 | 5.904→5.617 (−4.86%) | 3.392→3.220 (−5.07%) | 3.251 | 1.454 |
| real_glow_purple | dark_abstract_glow | 3840×2400 | 6.833→6.796 (−0.54%) | 2.809→2.798 (−0.40%) | 3.152 | 1.937 |
| real_glow_green | dark_abstract_glow | 3840×2400 | 7.760→7.715 (−0.57%) | 3.253→3.241 (−0.39%) | 4.180 | 2.424 |
| real_ribbon_orange | dark_abstract_ribbon | 3840×2400 | 10.552→9.751 (−7.59%) | 4.596→4.305 (−6.33%) | 6.376 | 2.883 |
| real_ribbon_oddh | dark_abstract_ribbon | 3840×2401 | 7.709→7.263 (−5.78%) | 3.527→3.287 (−6.79%) | 5.152 | 2.008 |
| real_ribbon_oddw | dark_abstract_ribbon | 3839×2400 | 9.331→8.788 (−5.83%) | 4.087→3.847 (−5.88%) | 5.824 | 2.660 |
| real_paper_pink | light_abstract_paper | 3840×2400 | 8.652→8.506 (−1.69%) | 3.328→3.277 (−1.55%) | 4.313 | 2.754 |
| real_paper_grey_oddw | light_abstract_paper | 3841×2400 | 8.897→8.667 (−2.59%) | 3.321→3.268 (−1.60%) | 4.975 | 3.084 |
| real_paper_pale_blue | light_abstract_paper | 3840×2400 | 6.813→6.736 (−1.13%) | 2.686→2.662 (−0.91%) | 2.235 | 1.676 |
| real_bloom_dark_1200 | windows_bloom | 1920×1200 | 10.008→9.654 (−3.53%) | 4.476→4.282 (−4.32%) | 5.947 | 2.873 |
| real_bloom_bright_uhd | windows_bloom | 3840×2160 | 8.162→8.058 (−1.27%) | 3.266→3.217 (−1.48%) | 4.180 | 2.595 |
| real_flat_blue | flat_color | 1920×1200 | 1.650→1.650 (0.00%) | 0.883→0.883 (0.00%) | 0.129 | 0.000 |
| real_silk_dark | silk_texture | 2736×1539 | 13.028→11.784 (−9.55%) | 5.300→4.957 (−6.48%) | 7.850 | 3.930 |
| real_silk_light | silk_texture | 2736×1539 | 7.507→7.496 (−0.15%) | 3.058→3.053 (−0.14%) | 2.803 | 2.048 |
| syn_ui_dashboard_light | ui_dashboard_light | 1600×900 | 5.386→5.152 (−4.34%) | 2.879→2.846 (−1.15%) | 0.751 | 0.813 |
| syn_ui_dashboard_dark | ui_dashboard_dark | 1600×900 | 4.702→4.653 (−1.04%) | 2.346→2.319 (−1.18%) | 0.694 | 0.675 |
| syn_ui_code_editor_dark | ui_code_editor | 1280×800 | 4.262→4.227 (−0.81%) | 1.875→1.856 (−1.02%) | 0.806 | 0.726 |
| syn_chart_vector | vector_chart | 1200×800 | 5.615→5.482 (−2.37%) | 3.687→3.418 (−7.29%) | 1.326 | 0.916 |

逐项数值取自 `results/streams.csv` 与 `comparison_2_4_5_vs_2_4.csv`；Δ% 为逐项相对变化，按 CSV 四舍五入到两位小数。

### 5.3 码率观察

- `{2,4,5}` 只比 `{2,4}` 多启用 DIFF5（5-bit 档）这一档，所以任何块都不会比 `{2,4}` 更差：原本需要 5-bit 的块在 `{2,4}` 中被写成 17 B RAW，在 `{2,4,5}` 中写成 11 B T5（标签 1 B + 载荷 10 B），恰省 6 B；需要 6-bit 或更多残差的块在两策略中都为 RAW。实测 66 条流全部满足 `bytes_saved == 6×T5` 且 `raw_reduction == T5`。
- 收益最大的项集中于高残差纹理/缎带/丝绸的 RGB24（`real_silk_dark` −9.55%、`real_land_mountains` −8.83%、`real_ribbon_orange` −7.59%）以及部分 420（`real_land_mountains` −7.41%、`real_ribbon_oddh` −6.79%、`real_silk_dark` −6.48%、`syn_chart_vector` −7.29%）。
- 收益最小或没有收益：`real_silk_light` I420 −0.14%、RGB24 −0.15%；`real_glow_green` I420 −0.39%；`real_glow_purple` I420 −0.40%；`real_flat_blue` 三布局均为 0（T5=0，几乎全是 RUN）。
- T5 块占 full 块比例（`{2,4,5}`）：真实壁纸 RGB24 4.26%（1,183,768 块）、I420/NV12 3.03%（420,509 块）；合成不透明 RGB24 1.30%、I420/NV12 1.67%；游戏角色截图 RGB24 3.23%、I420/NV12 3.89%。总 T5＝2,061,244 块（RGB24 1,199,902；I420 430,671；NV12 430,671），总节省 12,367,464 B（RGB24 7,199,412 B；I420/NV12 各 2,584,026 B）。
- 与 LZ4/其它参照无关：本报告没有重新测 QOI/QOY 编码速度，只引用 corpus baseline 的字节数；QOI/QOY 与候选头口径差异见 corpus REPORT。不把 bpp 差直接解释为编码质量差。

## 6. 解码吞吐、P95 与判据

### 6.1 按分组/类别的汇总（I420 · `{2,4,5}`）

下表为 I420 `{2,4,5}` 的分组/类别汇总（NV12 与 RGB24 的完整表在 `results/group_summary.csv` 与 `results/summary.md §B`）。加权 MP/s 按像素加权，会被大图与慢路径项拉低；逐项中位 MP/s 展示典型项水平。全部三轮的 loadavg 见 §3。

| scope | n | 加权 bpp | 中位 bpp | QOY 加权 bpp | 加权 MP/s R1/R2/R3 | 逐项中位 MP/s R1/R2/R3 | 带内项 | 三轮≥2G 项 | 达标项 |
|---|---:|---:|---:|---:|---|---|---:|---:|---:|
| all_opaque | 22 | 3.560 | 3.265 | 2.655 | 1061/1023/1038 | 1505/1439/1467 | 0/22 | 0/22 | 0/22 |
| real_wallpaper | 17 | 3.593 | 3.277 | 2.722 | 1048/1012/1024 | 1501/1471/1452 | 0/17 | 0/17 | 0/17 |
| real_wallpaper_excl_flat | 16 | 3.636 | 3.282 | 2.765 | 1043/1005/1018 | 1505/1445/1427 | 0/16 | 0/16 | 0/16 |
| real_screenshot | 1 | 3.220 | 3.220 | 1.454 | 1396/1355/1351 | 1396/1355/1351 | 0/1 | 0/1 | 0/1 |
| synthetic | 4 | 2.594 | 2.582 | 0.774 | 1647/1468/1622 | 1664/1414/1656 | 0/4 | 0/4 | 0/4 |
| natural_landscape | 4 | 4.030 | 4.251 | 3.219 | 1537/1460/1466 | 1517/1445/1427 | 0/4 | 0/4 | 0/4 |
| game_screenshot | 1 | 3.220 | 3.220 | 1.454 | 1396/1355/1351 | 1396/1355/1351 | 0/1 | 0/1 | 0/1 |
| dark_abstract_glow | 2 | 3.019 | 3.019 | 2.181 | 1635/1637/1596 | 1639/1637/1596 | 0/2 | 0/2 | 0/2 |
| dark_abstract_ribbon | 3 | 3.813 | 3.847 | 2.517 | 812/774/768 | 827/794/773 | 0/3 | 0/3 | 0/3 |
| light_abstract_paper | 3 | 3.069 | 3.268 | 2.505 | 830/859/836 | 1466/1493/1465 | 0/3 | 0/3 | 0/3 |
| windows_bloom | 2 | 3.449 | 3.750 | 2.656 | 1613/1522/1600 | 1579/1531/1609 | 0/2 | 0/2 | 0/2 |
| flat_color | 1 | 0.883 | 0.883 | 0.000 | 1456/1747/1630 | 1456/1747/1630 | 0/1 | 0/1 | 0/1 |
| silk_texture | 2 | 4.005 | 4.005 | 2.989 | 419/373/426 | 421/373/427 | 0/2 | 0/2 | 0/2 |
| ui_dashboard_light | 1 | 2.846 | 2.846 | 0.813 | 1641/1459/1651 | 1641/1459/1651 | 0/1 | 0/1 | 0/1 |
| ui_dashboard_dark | 1 | 2.319 | 2.319 | 0.675 | 1743/1691/1680 | 1743/1691/1680 | 0/1 | 0/1 | 0/1 |
| ui_code_editor | 1 | 1.856 | 1.856 | 0.726 | 1687/1324/1661 | 1687/1324/1661 | 0/1 | 0/1 | 0/1 |
| vector_chart | 1 | 3.418 | 3.418 | 0.916 | 1494/1369/1469 | 1494/1369/1469 | 0/1 | 0/1 | 0/1 |

I420 与 NV12 的 bpp 相同，吞吐互有高低但同量级：全不透明 `{2,4,5}` NV12 加权 1082/1025/1051 MP/s、逐项中位 1552/1536/1513 MP/s（I420 为 1061/1023/1038 与 1505/1439/1467）；真实壁纸 NV12 加权 1069/1013/1038、逐项中位 1548/1533/1489。RGB24 `{2,4,5}` 全不透明加权 508/485/493 MP/s、逐项中位 507/501/495 MP/s，约为 YUV 的 1/3（每像素 3 B）；按输入字节计 RGB24 为 1.525/1.456/1.480 GB/s，I420 为 1.592/1.535/1.557、NV12 为 1.623/1.537/1.576 GB/s，均约 1.5–1.6 GB/s，符合内存/吞吐受限的同量级。

### 6.2 I420 · `{2,4,5}` 逐项吞吐与 P95

每格为 25 样本中位折算 MP/s，括号内为该轮 25 样本 P95 耗时（µs）；bpp 含 32 B 头。完整 RGB24 与 NV12 的同格式逐项表见 `results/summary.md §C` 与 `results/throughput.csv`。

| item | bpp | R1 MP/s (P95 µs) | R2 MP/s (P95 µs) | R3 MP/s (P95 µs) | ≥2G 轮数 | 判定 |
|---|---:|---|---|---|---:|---|
| real_land_lake_forest | 5.723819 | 1524.94 (8173.30) | 1397.46 (9286.14) | 1380.90 (9098.86) | 0/3 | both_fail |
| real_land_sunrise | 4.335561 | 1675.18 (6799.62) | 1539.52 (8926.56) | 1693.87 (6726.46) | 0/3 | both_fail |
| real_land_mountains | 4.166184 | 1500.83 (7355.06) | 1418.13 (8454.94) | 1403.17 (7865.56) | 0/3 | both_fail |
| real_land_sunset_hires | 3.261410 | 1508.68 (19394.86) | 1471.32 (23887.60) | 1451.71 (25586.72) | 0/3 | both_fail |
| real_shot_game_character | 3.219865 | 1395.73 (565.44) | 1355.13 (1002.94) | 1351.28 (948.22) | 0/3 | both_fail |
| real_glow_purple | 2.797941 | 1555.99 (8841.60) | 1625.60 (8733.38) | 1580.27 (8994.62) | 0/3 | both_fail |
| real_glow_green | 3.240658 | 1722.17 (8207.06) | 1648.39 (8384.00) | 1611.84 (8446.62) | 0/3 | both_fail |
| real_ribbon_orange | 4.305069 | 1359.75 (9881.56) | 1413.52 (9814.88) | 1294.55 (9621.52) | 0/3 | both_fail |
| real_ribbon_oddh | 3.287262 | 826.69 (13682.64) | 794.02 (16444.22) | 773.07 (18391.86) | 0/3 | both_fail |
| real_ribbon_oddw | 3.847061 | 570.84 (21382.10) | 523.43 (21665.90) | 543.40 (22850.36) | 0/3 | both_fail |
| real_paper_pink | 3.276580 | 1466.30 (8137.10) | 1606.33 (8832.40) | 1662.31 (8363.50) | 0/3 | both_fail |
| real_paper_grey_oddw | 3.267856 | 435.18 (29879.28) | 454.33 (24462.46) | 433.87 (25454.76) | 0/3 | both_fail |
| real_paper_pale_blue | 2.661788 | 1577.49 (8609.24) | 1493.24 (8702.22) | 1464.65 (8513.16) | 0/3 | both_fail |
| real_bloom_dark_1200 | 4.282312 | 1515.19 (2352.92) | 1548.60 (2634.22) | 1625.51 (2391.80) | 0/3 | both_fail |
| real_bloom_bright_uhd | 3.217438 | 1642.94 (7469.32) | 1514.16 (6695.38) | 1592.50 (7182.16) | 0/3 | both_fail |
| real_flat_blue | 0.883444 | 1455.83 (2173.40) | 1746.51 (1880.66) | 1630.11 (2356.16) | 0/3 | both_fail |
| real_silk_dark | 4.956570 | 393.79 (15579.98) | 377.80 (13897.50) | 401.69 (14425.18) | 0/3 | both_fail |
| real_silk_light | 3.053173 | 448.77 (12314.32) | 368.58 (15333.72) | 452.75 (12295.74) | 0/3 | both_fail |
| syn_ui_dashboard_light | 2.846044 | 1641.40 (1447.42) | 1459.11 (1371.94) | 1651.19 (1344.26) | 0/3 | both_fail |
| syn_ui_dashboard_dark | 2.318511 | 1743.13 (1426.60) | 1690.93 (1266.02) | 1680.48 (1041.08) | 0/3 | both_fail |
| syn_ui_code_editor_dark | 1.856328 | 1687.26 (1065.40) | 1324.37 (1092.94) | 1661.26 (1056.76) | 0/3 | both_fail |
| syn_chart_vector | 3.418067 | 1493.93 (1101.12) | 1369.47 (1329.86) | 1469.01 (1302.00) | 0/3 | both_fail |

P95 的主要观察：全不透明 I420 `{2,4,5}` 的逐项中位 P95 为 8.16/8.72/8.41 ms，NV12 为 7.23/8.35/7.77 ms，RGB24 为 21.24/21.85/21.08 ms；真实壁纸 I420 逐项中位 P95 为 8.61/8.93/8.99 ms。4K 快路径项的 P95 多在约 6–10 ms（6400×4000 `real_land_sunset_hires` 达 19–26 ms，因其内存工作集最大）；奇尺寸慢路径项 4K P95 约 14–30 ms（`real_paper_grey_oddw` 24.5–29.9 ms）。P95 受共享宿主抖动影响，单个 25 样本分位只作同轮参考；全部逐项每轮 P95/最小值/最大值与 25 个原始 ns 见 `results/throughput.csv` 与 `results/bench_round{1,2,3}.json`。

### 6.3 判据：哪些素材/布局达标，哪些未达

判据沿用 PLAN 的严格口径：**6.0 ≤ bpp ≤ 7.0（含 32 B 头）且第 1、2、3 轮各自的中位解码吞吐都 ≥2,000 MP/s**（每轮 25 样本、CPU3）。按三轮逐轮判定，而不是只看三轮中的最好值。

| policy | layout | streams | 在 6–7 bpp | 三轮均≥2G | 任一轮≥2G | 同时满足 |
|---|---|---:|---:|---:|---:|---:|
| 2_4 | rgb24 | 22 | 2 | 0 | 0 | 0 |
| 2_4 | i420 | 22 | 1 | 1 | 3 | 0 |
| 2_4 | nv12 | 22 | 1 | 1 | 4 | 0 |
| **2_4 合计** | | **66** | **4** | **2** | **7** | **0** |
| 2_4_5 | rgb24 | 22 | 2 | 0 | 0 | 0 |
| 2_4_5 | i420 | 22 | 0 | 0 | 0 | 0 |
| 2_4_5 | nv12 | 22 | 0 | 0 | 0 | 0 |
| **2_4_5 合计** | | **66** | **2** | **0** | **0** | **0** |

（`任一轮≥2G` 列来自 `results/summary.json criterion.by_policy.*.any_round_ge2g`；逐项列表在 `criterion.csv`。）

**带内流（6–7 bpp）逐条：**

- `{2,4,5}`：`real_glow_purple/rgb24` 6.796 bpp，R1/R2/R3 = 526.82/491.69/490.22 MP/s（P95 22.60/23.39/24.17 ms）；`real_paper_pale_blue/rgb24` 6.736 bpp，534.95/494.99/499.94 MP/s（P95 22.04/21.44/22.94 ms）。两条均为 RGB24，距离 2 G 差约 4 倍。
- `{2,4}`：`real_land_lake_forest/i420` 6.0556 bpp，1683.5/1744.03/1699.37 MP/s（P95 6.52/8.16/6.19 ms）；`real_land_lake_forest/nv12` 6.0556 bpp，1691.07/1699.43/1664.35 MP/s（P95 8.31/8.38/7.73 ms）；`real_glow_purple/rgb24` 6.8334 bpp，518.93/497.88/503.06 MP/s；`real_paper_pale_blue/rgb24` 6.8128 bpp，553.24/528.81/551.23 MP/s。没有一条同时达到 2 G。

**三轮均 ≥2 G 的流：** 仅 `{2,4}` 的 `syn_ui_code_editor_dark/nv12`（1.8755 bpp，2155.79/2070.78/2105.26 MP/s）与 `syn_chart_vector/i420`（3.6869 bpp，2134.76/2121.08/2196.29 MP/s），两者都在 6 bpp 以下，因此不满足严格的 6–7 bpp 带。`{2,4,5}` 没有任何流在任何一轮 ≥2 G（66×3＝198 个流-轮全在 2 G 以下；最高单轮为 `syn_ui_code_editor_dark/nv12` 的 1,833.81 MP/s）。

**如何解读**：6–7 bpp 是第三轮为固定 1024² `photo/nv12` 设定的目标带；本语料绝大多数真实壁纸 I420/NV12 的 bpp 已在 0.88–5.72 之间，低于 6 bpp 表示比目标带更省，而不是压缩失败。按固定目标带字面判定，`{2,4,5}` 的 YUV 流都不在带内，只有两条 RGB24 在带内但速度远不达标。另一方面，2 G 吞吐在本语料上对所有策略都很难达到：`{2,4}` 也只有 2 条合成小图三轮达标，且都低于 6 bpp。若任务关心的是「≤7 bpp 且 ≥2 G」，则 `{2,4}` 有 2/66、`{2,4,5}` 为 0/66；这个放宽口径不能替代原判据，仅供候选取舍参考。

### 6.4 与 lean-tiers 参考吞吐的对照

lean-tiers 的既有参考（同机同 GCC、SSE2、CPU2）：安静 photo 1024² 的 `{2,4,5}` 解码为 NV12 2524.3/2525.5/2653.3 MP/s、I420 2732.1/2359.0/2436.3 MP/s（`{2,4}` NV12 2671.5/2683.8/2818.8、I420 2991.7/2621.4/2501.4）；并发 loadavg 2.7–3.3 下 `{2,4,5}` NV12 1792.4/2035.7/2577.6（2/3 轮≥2G）、真实 `win_img28` 420 的 `{2,4}` 约 1727.5/1677.2 MP/s、`{2,4,5}` 约 1488.8/1403.3 MP/s（三轮中位）。本语料正式轮 loadavg 2.99–3.25，4K 真实壁纸 `{2,4,5}` 的 I420/NV12 逐项中位约 1.5–1.6 G，`{2,4}` 约 1.65–1.7 G，与 lean-tiers 并发真实 4K 数字一致；低于安静 photo 1024² 的数字是工作集（约 14 MB raw + 码流，超出 L3）与共享并发负载共同造成的，不应把 photo 1024² 的「安静达标」外推到本语料 4K 项。

### 6.5 低负载补充复测（`quiet_retest.sh`，同一工作负载、CPU3、25 样本×3 轮）

正式三轮结束后宿主短暂空闲，追加了 3 轮相同工作负载的补充复测（结果在 `results/quiet_round{1,2,3}.json`、`quiet_throughput.csv`、`quiet_group_summary.csv`、`quiet_comparison_2_4_5_vs_2_4.csv`）。loadavg 轮 1 启动 0.69、结束时 2.18；轮 2 2.18→2.09；轮 3 2.09→2.23。它只是低负载启动的补充记录，不是完整安静独占复测；三轮每样本均经 memcmp，failures=0。

| quiet round | samples | warmup | loadavg 开始 | loadavg 结束 |
|---:|---:|---:|---|---|
| 1 | 25 | 3 | 0.69 1.62 1.53 | 2.18 1.91 1.65 |
| 2 | 25 | 3 | 2.18 1.91 1.65 | 2.09 1.95 1.68 |
| 3 | 25 | 3 | 2.09 1.95 1.68 | 2.23 2.01 1.72 |

| policy | layout | streams | 在 6–7 bpp | 三轮均≥2G | 任一轮≥2G | 同时满足 |
|---|---|---:|---:|---:|---:|---:|
| 2_4 | rgb24 | 22 | 2 | 0 | 0 | 0 |
| 2_4 | i420 | 22 | 1 | 0 | 逐项见 CSV | 0 |
| 2_4 | nv12 | 22 | 1 | 1 | 逐项见 CSV | 0 |
| **2_4 合计** | | **66** | **4** | **1** | **8** | **0** |
| 2_4_5 | rgb24 | 22 | 2 | 0 | 0 | 0 |
| 2_4_5 | i420 | 22 | 0 | 0 | 0 | 0 |
| 2_4_5 | nv12 | 22 | 0 | 0 | 0 | 0 |
| **2_4_5 合计** | | **66** | **2** | **0** | **0** | **0** |

- `{2,4,5}` 带内两条仍是 RGB24（`real_glow_purple/rgb24` 6.796 bpp，459.18/495.04/502.30 MP/s；`real_paper_pale_blue/rgb24` 6.736 bpp，510.90/496.11/502.57 MP/s），仍远低于 2 G；三轮中没有任何一轮 ≥2 G，逐项中位最高为 NV12 的 1,779.43 MP/s（`real_flat_blue`）。
- `{2,4}` 唯一三轮均 ≥2 G 的流是 `syn_ui_dashboard_dark/nv12`（2.346 bpp，2012.58/2029.60/2147.33 MP/s），仍低于 6 bpp；带内 4 条仍全部低于 2 G。没有一条流同时满足严格判据。
- `{2,4,5}`/`{2,4}` 补充速度比：66 条流三轮均慢 64 条、混合 2 条、三轮均快 0 条；逐项中位速度比的中位数 0.9016；按布局中位比 RGB24 0.9206、I420 0.8661、NV12 0.8987。全不透明加权 MP/s：`{2,4,5}` RGB24 490.59/498.13/496.62、I420 1044.30/1065.97/1061.71、NV12 1054.50/1064.73/1064.69；`{2,4}` RGB24 523.97/534.66/529.33、I420 1207.22/1230.32/1220.46、NV12 1186.43/1182.86/1163.14。真实壁纸 `{2,4,5}` I420 逐项中位 1402.65/1496.61/1529.75 MP/s、NV12 1450.29/1532.83/1543.98 MP/s；合成 I420 逐项中位 1529.88/1619.50/1708.74 MP/s。
- 结论：即使负载从 2.99–3.25 降到启动 0.69、随后 2.1–2.2，`{2,4,5}` 仍未接近 2 G；这支持「4K 工作集 + 未合并 hotpath 的 RUN/RAW 冷路径 + 额外档位分支」是吞吐不足的主因，而不是单次负载波动。由于补充复测并非真正安静独占且轮间负载仍变化，绝对数仍只作补充证据。

## 7. `{2,4,5}` 相对 `{2,4}`：收益与回退

### 7.1 按分组汇总

Δbpp% 为像素加权变化（负为更小）；加权速度比为三轮各自 Σpixels/Σmedian_ns 的 `{2,4,5}`/`{2,4}` 比，<1 为更慢；最后两列为三轮均更慢/均更快的项数。

| 分组 | 布局 | 加权 Δbpp% | 加权速度比 R1/R2/R3 | 逐项更慢（3/3） | 逐项更快（3/3） | 节省字节 |
|---|---|---:|---|---:|---:|---:|
| all_opaque | rgb24 | −4.124% | 0.959/0.951/0.950 | 17/22 | 0/22 | 7,199,412 |
| all_opaque | i420 | −3.637% | 0.857/0.866/0.848 | 22/22 | 0/22 | 2,584,026 |
| all_opaque | nv12 | −3.637% | 0.917/0.913/0.922 | 18/22 | 1/22 | 2,584,026 |
| real_wallpaper | rgb24 | −4.153% | 0.959/0.952/0.951 | 12/17 | 0/17 | 7,102,608 |
| real_wallpaper | i420 | −3.650% | 0.859/0.868/0.848 | 17/17 | 0/17 | 2,523,054 |
| real_wallpaper | nv12 | −3.650% | 0.919/0.916/0.924 | 13/17 | 1/17 | 2,523,054 |
| real_screenshot | rgb24 | −4.863% | 0.941/0.927/0.930 | 1/1 | 0/1 | 25,584 |
| real_screenshot | i420 | −5.072% | 0.785/0.766/0.878 | 1/1 | 0/1 | 15,330 |
| real_screenshot | nv12 | −5.072% | 0.832/0.828/0.821 | 1/1 | 0/1 | 15,330 |
| synthetic | rgb24 | −2.347% | 0.936/0.924/0.921 | 4/4 | 0/4 | 71,220 |
| synthetic | i420 | −2.812% | 0.809/0.795/0.805 | 4/4 | 0/4 | 45,642 |
| synthetic | nv12 | −2.812% | 0.829/0.800/0.849 | 4/4 | 0/4 | 45,642 |

注：像素加权速度比与逐项中位速度比不同。66 条流逐项中位速度比的中位数为 0.905；按布局的中位比为 RGB24 0.943、I420 0.869、NV12 0.896。`real_wallpaper_excl_flat` 的数值与 `real_wallpaper` 基本一致（I420 速度比 0.860/0.868/0.848，Δbpp −3.663%），见 `group_comparison_2_4_5_vs_2_4.csv`。

### 7.2 收益与回退的逐项要点

- **码率收益（`{2,4,5}` 从不增大字节）**：63/66 条流有收益，3/66 无收益（`real_flat_blue` 的 rgb24/i420/nv12，T5=0）。最大收益：`real_silk_dark/rgb24` −9.55%（−1.2445 bpp，省 655,038 B）；`real_land_mountains/rgb24` −8.83%；`real_ribbon_orange/rgb24` −7.59%；`real_land_mountains/i420` −7.41%；`syn_chart_vector/i420` −7.29%；`real_ribbon_oddh/i420` −6.79%；`real_silk_dark/i420` −6.48%；`real_ribbon_orange/i420` −6.33%。
- **码率收益最小**：`real_silk_light/i420` −0.14%、rgb24 −0.15%；`real_glow_green/i420` −0.39%；`real_glow_purple/i420` −0.40%；`real_flat_blue` 全部 0。
- **速度回退最大**（按逐项中位速度比）：`syn_chart_vector/i420` 0.669（R1/R2/R3 0.700/0.646/0.669，三轮均慢；其 bpp 收益 −7.29% 最大之一）；`real_ribbon_oddh/i420` 0.757；`syn_chart_vector/nv12` 0.764；`real_shot_game_character/i420` 0.785；`real_ribbon_orange/i420` 0.798；`real_land_lake_forest/i420` 0.813；`syn_ui_code_editor_dark/i420` 0.813；`real_ribbon_oddw/i420` 0.820。RGB24 的逐项中位速度比分布较窄（中位约 0.943，最低为 0.898 `real_ribbon_oddh`），因为 RGB24 本身已是较低的 0.5 G MP/s 量级且主要受带宽/解交织支配。
- **没有速度回退的例外**：`real_silk_light/nv12` 三轮均更快（1.118/1.008/1.066，中位 1.066），但其 bpp 仅从 3.0576 到 3.0532（−0.14%，省 2,316 B）；同项 I420 三轮均慢（0.865/0.952/0.851）。其余 8 条混合流（如 `real_land_lake_forest/rgb24` 0.879/1.028/0.983、`real_glow_purple/rgb24` 1.015/0.988/0.975）说明共享宿主上的单轮差异包含噪声；按三轮方向判定更稳妥。
- **机制**：`{2,4,5}` 仅增加 DIFF5 解码分支与 3,072 B LUT（`{2,4}` 为 1,024 B）。该 lean 实现未合入 hotpath 的 RUN/RAW 等非 DIFF 标签内联，RUN/RAW 仍走 noinline 冷路径；因此 UI/代码/图表/真实图这类 RUN 占比较高或含大量冷路径的内容上，多档位分支的代价相对于省下的字节更明显（如合成 synthetic 组 I420 加权慢约 19–20%，而 bpp 仅改善 2.81%）。这一归因与 lean-tiers 报告的「多档位增加指令；RUN/RAW 冷路径未合并」一致，但本报告未测 instr/B 与 branch-miss，只能作方向性说明。

## 8. 与 corpus baseline 的 QOI/QOY 对照与边界

- QOI（RGB24）与 QOY（I420）的 bpp 来自 `research/qoi-next/corpus/results/baseline.csv`：QOI 用未修改参考编码器对全部像素编码的总字节（含其 22 B 头尾）折算；QOY 用 `qoy_ref_encode_blocks` 的 I420 参考块编码总字节折算；两者都是参考编码器，不是优化实现速度。候选 bpp 包含 32 B 头。两者头口径不同，表中数值只作码率参照，不用于声称同格式等价。
- 数值对照已在 §5.1 与 §5.2 给出。概括：真实壁纸 I420/NV12 `{2,4,5}` 加权 3.593 bpp、逐项中位 3.277，仍高于 QOY 的 2.722/2.660（1.32×）；RGB24 8.843/8.506 高于 QOI 4.890/4.975（1.81×）；合成 4 项 I420 2.594 对 QOY 0.774（3.35×）；游戏角色截图 RGB24 5.617 对 QOI 3.251（1.73×，仅一张）；合成 RGB24 4.875 对 QOI 0.859（5.67×）。
- 与 corpus 的 E2 基线（16 样本 {2,4} 字节模型）比较：本实现的 `{2,4}` 就是该基线，实际流字节与 `tiers.csv` 的 `2_4` 行逐项相等（前加 32 B 头）；`{2,4,5}` 也逐项等于 `2_4_5` 模型行。因此本报告没有单独的「基线 bpp 自行重算」差异；E2 基线的 bpp 与 QOI/QOY 的差异已在 corpus REPORT 详细列出。

## 9. 局限与未覆盖

- **alpha 未覆盖**：15 个带 alpha 项（8 个真实系统图标/插画/卡片 + 7 个合成透明文字/alpha 斜坡/径向光晕/平色 sprite/抗锯齿图标/全透明/半透明；RGBA32 为主数据）全部不在无损 alpha 范围内。附录只测已扁平化的 RGB24/I420/NV12 文件：15 项×3 布局×2 策略＝90 条流、单轮 25 样本（2,250 样本逐样本核对）、loadavg 3.03；它不是 alpha 码流，不能用来评价透明通道压缩、alpha 预测或边缘质量。
- **素材缺口**：没有真实桌面/App UI 截图、没有本地视频帧、没有真人像/实拍；4 张「合成 UI/代码/图表」是确定性生成的 PNG，只证明机制；唯一用户截图是 891×800 白底二次元游戏角色，不是 UI 布局；8 个真实系统资产是 alpha 项；17 张真实壁纸是系统渲染/插画风壁纸，非相机照片。
- **实现范围**：只覆盖 lean-tiers 的 `{2,4}`、`{2,4,5}`、`alpha=0`、LEFT、无字典、单 Slice、16 样本块、32 B 头、RGB24/I420/NV12；未测共享标签 N=6、其它档位集合、strict 单遍字典、其它预测器、多 Slice、局部 Tag、10-bit/HDR、4:4:4/4:2:2、相机原生 YUV、YUVA。本报告不代表 lean-hot 合并 hotpath 后的实现或另一个候选的性能。
- **共享宿主并发条件**：正式三轮 loadavg 2.99–3.25（开始→结束），CPU3 绑核但物理机同时运行其它工作流的编译与基准；补充复测启动 loadavg 0.69，但随后回升至 2.1–2.2（见 §6.5），仍非安静独占；未做锁频/隔离。绝对 MP/s 只适合同轮同机相对比较；不能与安静 photo 1024² 直接混用；P95 基于 25 样本分位，受抖动影响。未测指令数/分支缺失等硬件计数器；`instr/B` 等仅引用 lean-tiers 的既有数据。
- **奇尺寸慢路径是当前实现的属性**：420 快路径要求 `W%32==0 && H偶`；否则整帧走通用循环。格式本身不会禁止奇宽/奇高，故不能把本语料的奇尺寸低吞吐当作码流设计的必然代价，只说明当前 lean 实现需要补快路径或尾块特化后再评估。
- **加权口径**：分组加权 bpp 与加权 MP/s 被 4K 壁纸像素和奇尺寸慢项主导；本报告同时给出逐项中位、按类别表与逐项 CSV。所有「全不透明」加权值不能当作真实屏幕分布或平均用户图库的估计。
- **无独立解码器/规范互操作验收**：正确性是与同一模板实现的独立 tag 扫描、几何计算、E2b 模型及 corpus baseline 交叉核对，不是第二份独立解码器验证。

## 10. 复现与产物清单

### 10.1 复现命令

```powershell
# 1) Windows：重建扩展语料（Pillow + numpy；本机 Python 3.10.11 / Pillow 11.0.0 / numpy 1.26.3）
python -B research/qoi-next/corpus/build_corpus.py
```

```bash
# 2) WSL/Linux 仓库根：核对语料 → 编译 → check → 3 轮 bench → alpha 扁平化诊断 → 汇总
bash research/qoi-next/corpus-bench/run_all.sh
# 仅重跑 alpha 诊断并重新汇总（使用已有三轮正式数据）：
bash research/qoi-next/corpus-bench/run_all.sh --alpha-only
# 可选：宿主空闲时的低负载补充复测（3 轮×25 样本，写 quiet_round*.json 并重新汇总）：
bash research/qoi-next/corpus-bench/quiet_retest.sh
```

`run_all.sh` 只写 `research/qoi-next/corpus-bench/results/` 与 `bin/qoi-next-research/build-corpus-bench/`；`verify_corpus.py`/`prepare_items.py` 读 corpus 的 `manifest.json`、`dataset.tsv`、`inventory.csv`；`summarize_bench.py` 另读 corpus 的 `baseline.csv` 与 `tiers.csv`（只读）。

### 10.2 脚本、数据与结果

| 路径 | 内容 |
|---|---|
| `research/qoi-next/corpus-bench/corpus_bench.cpp` | check + bench 工具；独立 tag 扫描、几何尾块、容量/错误路径、计时与逐样本 memcmp |
| `research/qoi-next/corpus-bench/vendor/qn_lean_{decode,encode}.hpp` | 未修改的 lean-tiers 实现复制（SHA-256 见 §3.1） |
| `research/qoi-next/corpus-bench/prepare_items.py` | 由 corpus inventory 生成 `items.tsv`（37 项，22+15） |
| `research/qoi-next/corpus-bench/verify_corpus.py` | manifest/dataset 锁定哈希、37 项、126 raw、全部 raw SHA-256 核对 |
| `research/qoi-next/corpus-bench/summarize_bench.py` | 生成 `streams/throughput/comparison/group_summary/...csv`、`summary.json`、`summary.md`；E2b/尾块/重算核对 |
| `research/qoi-next/corpus-bench/run_all.sh` | WSL 一键复现（含 `--alpha-only`） |
| `results/corpus_rebuild_check.json` | 语料重建核对（12 checks / 0 failures） |
| `results/verification.json` | 4,136 checks / 0 failures，逐条失败消息为空 |
| `results/bench_round{1,2,3}.json` | 三轮完整样本（ns）、bpp、标签计数、loadavg、构建信息 |
| `results/bench_alpha_diag_round1.json` | alpha 扁平化诊断单轮（非 alpha 编码结果） |
| `results/quiet_round{1,2,3}.json`、`quiet_throughput.csv`、`quiet_group_summary.csv`、`quiet_comparison_2_4_5_vs_2_4.csv` | 低负载补充复测三轮（启动 loadavg 0.69、随后 2.1–2.2；见 §6.5） |
| `research/qoi-next/corpus-bench/quiet_retest.sh` | 低负载补充复测脚本（写 quiet_* 结果并重新汇总） |
| `results/streams.csv` | 132 条不透明流的布局/策略/字节/bpp/标签/尾块/模型/基线参照 |
| `results/throughput.csv` | 132 条流 × 3 轮的中位 MP/s、P95、min/max、判据 |
| `results/comparison_2_4_5_vs_2_4.csv` | 66 个项×布局的 bpp 收益、节省字节、T5、逐轮速度比、判据 |
| `results/group_summary.csv`、`group_comparison_2_4_5_vs_2_4.csv` | 17 个 scope（5 个分组视图 + 12 个类别）× 布局 × 策略的加权/中位 bpp、MP/s、P95、带宽与判据计数 |
| `results/criterion.csv` | 132 条流的带/速度/判据/verdict |
| `results/alpha_diag_throughput.csv`、`alpha_diag_group_summary.csv` | alpha 扁平化诊断附录（明确标注 diagnostic_flattened_alpha） |
| `results/summary.json`、`summary.md` | 机器可读汇总与完整自动生成逐项表（§A–F） |
| `bin/qoi-next-research/build-corpus-bench/` | 可执行、`items.tsv`、`meta.txt`、各轮日志、编译日志 |
| `bin/qoi-next-research/data/round3/` | Windows 重建的 126 raw + manifest + dataset（ignored） |

环境记录：WSL2 `Linux 6.18.58.1-microsoft-standard-WSL2 x86_64`；`g++ 16.2.1`；Python 3.14.10（WSL）；CPU `Intel(R) Core(TM) i9-9900K CPU @ 3.60GHz`；nproc 16。构建参数与二进制散列见 `results/bench_round1.json` 的 `build_flags`、`compiler` 字段及 `bin/qoi-next-research/build-corpus-bench/` 日志。

